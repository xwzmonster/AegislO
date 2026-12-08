# AegisIO 架构

[PROJECT_STATE.md](PROJECT_STATE.md) 维护当前实现和验收记录。

## 1. 数据路径

```mermaid
flowchart LR
    Client["TCP 客户端"] --> Acceptor
    Acceptor --> TcpServer
    TcpServer --> Conn["TcpConnection 所属 EventLoop"]
    Conn --> Parser["RESP2"]
    Parser --> KV["共享 KV 分片"]
    KV --> Conn
    Conn --> Client
    Conn --> Metrics["每 Loop 指标"]
```

## 2. fd 与线程归属

`UniqueFd` 独占 fd。`Channel` 借用 fd，`EPollPoller` 保存 fd 和就绪掩码，`EventLoop` 的注册表借用 Channel 指针。Acceptor 独占监听 fd，TcpConnection 独占已接受的 socket 并持有 Channel 和输入输出 Buffer。TcpServer 在各 Loop 的连接表内用 `unique_ptr` 持有连接。业务回调只在所属 Loop 执行，回调返回时结束对连接和缓冲的借用。启用多个工作 Loop 时，应用捕获的共享对象需要支持并发。

I/O 和定时器派发期间拒绝结构性注册变更。close 先把连接标记为 Closing，本批剩余事件跳过业务。批末移除 epoll 注册后才从连接表删除，先销毁 Channel，再关闭 fd。同批出现的旧事件始终指向仍存活的登记，旧 fd 在这一批内也无法复用。注销失败保留对象并请求退出，保证注册表不会借用已销毁对象。TcpServer 在控制 Loop 线程、回调之外启动与停止。

## 3. EventLoop、eventfd 和定时器

每轮根据下一个定时器、Lag 探针及任务队列计算 epoll 等待时间。I/O 批次分发后执行批末结构性任务，每轮再执行至多 256 个跨线程任务和 64 个到期定时器，定时器分发后同样处理批末任务。

`post` 将任务放入互斥锁保护的 FIFO，eventfd 负责唤醒。唤醒计数可合并，任务由队列保存。执行回调时已释放队列锁。quit 在同一锁下关闭投递入口，已接收任务在正常退出前执行。启动工作 Loop 前准备监听和注册，停止时先撤集中监听，再请求各工作 Loop 退出并 join，随后由控制线程清理监听与连接。Loop 内定时器按 `steady_clock` 绝对时间排序，回调用 ID 取消，当前回调在调用前从索引移除，因此可以取消同批后续定时器、登记新定时器。停止连接时取消连接相关的定时器。

集中 Acceptor 模式以 RR 把新 fd 投递给目标工作 Loop。配置 SO_REUSEPORT 时，每个工作 Loop 拥有各自的 Acceptor，监听同一个实际端口，由内核分配新连接。连接完成接入后固定归属。每个 Loop 对自身连接表和 I/O 缓冲独占写入。

## 4. LT 收发、半关闭和背压

每次读事件最多读取 16 KiB，缓冲满时探读 1 字节区分 EOF 和超限。EINTR 重试，EAGAIN/EWOULDBLOCK 交回内核等待，连接错误与硬超限进入批末关闭。写操作用 MSG_NOSIGNAL，短写只推进实际发送字节，待发数据通过 EPOLLOUT 续写。输出清空后取消写兴趣。Acceptor 对暂时性错误有界重试，EMFILE/ENFILE 等致命错误停止监听并报错。

客户端半关闭时处理已接收的完整请求，若尾部是残帧则排队协议错误。服务端进入 Draining 后限时排空，默认 5 秒。应用调用 `shutdown_write()` 后仍可读，`close_after_flush()` 同时结束输入。底层读 EOF 后也会在输出排空时关闭连接。

到达高水位立即撤掉读兴趣，ObserveKV 在当前回复排队完后暂停消费缓冲内的命令。输出降至低水位后主动处理已有输入，并恢复读兴趣。批内最多执行 64 条命令，仍有输入时用下一轮定时任务继续，避免完整请求滞留。批末清理前仍存活的连接可取消其解析续跑或排空定时器。

## 5. RESP2 和共享 KV

`RespParser` 记录当前字段状态、解析位置和参数区间，允许每次追加后继续处理同一未消费前缀。只有完整帧才执行业务，随后消费帧并重置状态。字段长度、帧总长度和参数数在读取或解析时检查。bulk 数据携带 NUL/CRLF 时按长度处理。非法输入发送一个协议错误并尝试排空。

KV 按 key 哈希选择分片。单键查改和 INCR 在所属分片锁内完成，GET 值由不可变字符串的共享指针保活，释放锁后编码回复。DEL/EXISTS 把涉及的分片排序后一次按序加锁，可以保持命令原子性。重复 key 的 EXISTS 按出现次数计数，DEL 只计算实际删除数。每分片维护过期索引，访问时惰性删除，控制 Loop 每 100 ms 扫描每分片至多 64 个到期项。SET 替换旧过期记录，INCR 更新数值时保留 TTL。

## 6. 上限和指标

连接预算计入待注册与已注册 socket，由跨 Loop 原子计数限额，注册失败、投递被拒绝和关闭都归还名额。超限新连接直接关闭。每个 TCP 输入和输出 Buffer 有各自的可读字节硬上限，服务上的 PMR 内存资源另外对字符串堆分配做全局限额。计入申请字节、保留容量，以及扩容时同时存在的旧块与新块。空缓冲释放超过 4 KiB 的容量，连接析构释放所有剩余容量。超限终止当前连接。系统 socket 队列、连接对象与内联数据、任务队列、临时对象和 KV 数据有各自的内存来源，进程 RSS 独立测量。

每个 Loop 原子发布连接累计与当前数量、socket 实际读写字节、读暂停与恢复次数。每 100 ms 记录一次 Loop Lag，RESP2 处理延迟从完整帧可处理到回复排队完成或失败。请求总量取处理直方图样本数，包括已执行的错误命令，不含无效协议帧。全局分位数先合并各 Loop 的桶，再取 p50/p95/p99 的桶上界。实时快照的字段可能采自略有差异的时刻，停机 join 后的快照用于精确核对。

## 7. 历史验收

G2-04 于 2026-10-20 按单线程合同通过实现、回归与个人理解验收。旧 Echo 按批次保留连接所有权，批后注销和销毁。F-05 把同一生命周期约束迁入 TcpServer/TcpConnection，并继续使用原 Echo 回归。

## 8. 后续多 Loop 调度

配置 SO_REUSEPORT 时由内核分流。应用层 RR/P2C 属于集中 Acceptor 模式。后续动态调度考虑 Loop Lag、活跃连接数和任务队列深度，选择新连接归属时验证快照时效和各指标的权重。

## 9. EdgePulse 后续合同

使用带长度帧的 TCP 上报/订阅协议，最大帧长受限。消息包含设备标识、序列号和状态。latest-state 订阅可以把同设备尚未发送的旧状态替换为新状态，并报告合并计数；可靠事件模式不能静默合并或丢弃，采用拒绝/断开或另行设计可靠队列。限制每订阅端和全局缓冲、设备数量及状态占用，验证慢消费者下正常消费者仍能接收。

## 10. 协程与 io_uring：后续才抽象

Reactor 的 epoll 报告“可尝试 I/O”；io_uring 数据操作提交后，通过完成事件获知结果。因而 io_uring 不应被硬塞成返回 ready Channel 的同一 Poller。[Linux io_uring 手册](https://man7.org/linux/man-pages/man7/io_uring.7.html)

v2.0 在已稳定的 epoll 基线之上设计少量异步操作合同，例如 accept、read_some、write_all、sleep；规定参数所有权、部分完成、错误、取消、deadline 和回调线程。Callback 和 Coroutine 适配相同操作语义，不维护两套业务逻辑。

v3.0 用 liburing 逐步实现原生 accept/recv/send；每条 SQE 对应明确操作对象，数据缓冲保持有效直到操作终结。取消请求本身的完成不必等同于目标 I/O 已经可以释放：处理原操作、取消与超时的竞态，并在所需完成全部收敛后回收。Coroutine 恢复一次、关闭幂等、fd 复用安全都要有测试。

学习顺序：独立单操作实验 → Echo → 取消/超时 → ObserveKV 行为对齐 → 性能对比。记录本机内核、liburing 版本和实际支持能力，不按版本号猜测环境允许某个操作。
