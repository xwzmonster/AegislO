# AegisIO 技术设计基线

状态：长期设计基线，包含已实现与待实现部分；实际进度以 STATUS 为准。先实现单 EventLoop，再演进多线程和完成式后端。接口可以随学习修订，但行为合同和决策记录必须同步。

## 1. 初版数据路径

```mermaid
flowchart TD
    Client["TCP 客户端"] --> Acceptor["Acceptor 接收连接"]
    Acceptor --> Conn["TcpConnection 与 Buffer"]
    Loop["EventLoop"] --> Poller["EPollPoller"]
    Loop --> Channel["Channel 分发事件"]
    Channel --> Conn
    Conn --> Parser["RESP 增量解析"]
    Parser --> KV["命令处理与 KV"]
    KV --> Conn
    Conn --> Client
    Loop --> Obs["指标与定时探针"]
```

图表达模块协作关系，不是现有代码截图。Socket 收发发生在连接所属 Loop 中；Parser 只处理字节，不拥有 Socket。

## 2. 模块职责与所有权

| 模块 | 职责 | 所有权/线程约定 |
| --- | --- | --- |
| UniqueFd / Socket | 关闭 fd，表达唯一资源所有权 | 禁止复制；移动后旧对象无所有权 |
| Buffer | 管理可读/可写区、追加、消费与容量限制 | 所属连接线程操作；取出的 view 不跨修改保存 |
| EPollPoller | epoll fd、注册/修改/移除，返回活跃项 | 被 EventLoop 拥有；不拥有业务连接 |
| Channel | fd 的事件兴趣与回调分发 | 不负责关闭 fd；依附连接、Acceptor 等拥有者 |
| EventLoop | poll、派发、任务、定时器、停止 | 一个 Loop 同一时刻只在所属线程运行 |
| Acceptor | 非阻塞 accept，交付新 fd | 拥有监听 fd 和对应 Channel |
| TcpConnection | 状态机、输入/输出缓冲、收发/关闭 | 拥有连接 fd 与 Channel；固定归属一个 Loop |
| TcpServer | 管理连接集合、配置和新连接分配 | 初版在单 Loop 维护集合 |
| TimerQueue | 到期与取消；初版可集成在 Loop | 单调时钟；在所属 Loop 管理 |
| LoopMetrics | 本 Loop 计数与直方图 | 在所属 Loop 更新，跨线程只读安全快照 |
| RespParser | 增量协议状态与输入限制 | 每连接一个实例/状态；不访问网络 |
| KvStore | 命令语义和内存数据 | 初版只有单 Loop 访问 |

不能同时让 UniqueFd 与其他对象各自认为自己应关闭同一 fd。fd 数字可能复用，不能用“数值还相同”认定还是同一条连接。

## 3. EventLoop 单轮流程

1. 根据最近定时器到期时间计算等待时长；已有可运行任务时避免无限阻塞。
2. 调用 epoll_wait，处理 EINTR，得到活跃事件列表。
3. 依次分发事件，保持拥有者存活，跳过本轮已失效的项目。
4. 执行有界数量/时间的待执行任务；取出任务后再调用，不能持队列锁执行用户回调。
5. 执行到期定时器，记录时间与 Loop Lag；定时器取消后不得再误调用。
6. 处理安全的延迟清理，更新快照；若仍有待执行工作，下轮不能长时间睡眠。

初版可用 epoll_wait 的 timeout 驱动简单 TimerQueue，不要求同时引入 timerfd。eventfd 用于别的线程投递任务后的唤醒；它只负责通知，任务数据仍放在受保护队列里。

## 4. 非阻塞 I/O 合同

读取成功后追加输入；部分读取不是错误。`EAGAIN/EWOULDBLOCK` 表示现在读不到，`EINTR` 按操作语义重试，`read/recv == 0` 表示对方写半部结束，其他错误进入关闭处理。初版 LT 可以限制单轮字节预算，后续仍会收到就绪通知。

发送只推进实际成功写出的字节。剩余数据保存在输出缓冲并开启 EPOLLOUT；全部发完关闭 EPOLLOUT，避免空转。发送时统一处理 SIGPIPE（例如 Socket send 路径使用 MSG_NOSIGNAL），不能让一条断开的客户端终止整个进程。

epoll 默认 LT；ET 要求特别注意非阻塞读写和排空至 EAGAIN，预算耗尽时必须自己安排继续处理，不能只等下一个边沿。[Linux epoll 手册](https://man7.org/linux/man-pages/man7/epoll.7.html)

## 5. 连接状态与关闭

```mermaid
stateDiagram-v2
    [*] --> Connected
    Connected --> Draining: "EOF 或有序关闭"
    Draining --> Closed: "输出清空或期限到达"
    Connected --> Closed: "致命错误或硬上限"
    Closed --> [*]
```

初版明确支持“客户端发送完整请求后 shutdown 写半部，仍读取回复”：EOF 后处理已接收的完整请求，停止接收新请求，尽量发完已有回复再关闭。EOF 前未完成的协议帧按协议错误处理。Draining 必须有超时，避免客户端不读导致永远挂起。

正常关闭只走一个收敛路径：标记状态 → 停止新业务操作 → 移除 poller 注册 → 清理/终止待执行操作 → 在安全时点释放连接与 fd。重复 close 请求幂等。可用弱引用阻止异步任务访问已失效连接，但弱引用不能替代对事件列表和拥有者销毁时机的设计。

推荐初期方案：TcpServer 持有连接的 shared_ptr；Channel 回调执行期间保住连接；删除连接延迟到当前事件分发批次结束。处理“其他回调关闭另一连接，但它的 Channel 仍在本轮事件列表中”的情况：保持该批次依赖对象存活并检查失效状态。不能仅给当前回调加 shared_ptr 就宣称解决了所有悬空指针问题。

跨线程 send 的参数需要拥有数据，不能捕获调用者栈上的 string_view 后排队。跨线程关闭投递回所属 Loop；停止阶段明确拒绝新任务并回报结果。

## 6. 协议解析与 Pipeline 公平性

Parser 保存阶段、长度、已读参数和扫描位置。长度数字做溢出与上限检查，在申请内存前判断是否合法。CRLF 可以拆在两次 recv 中；bulk 内容里的空字节或 CRLF 属于数据，不能误当终止符。

每个完整请求进入同连接的顺序处理路径；只消费已接受的字节。一次读入多个请求时循环解析，但受到本轮命令/字节/时间预算与输出水位约束。停止处理后应排队继续，防止“输入缓冲已有完整命令，却一直等新的读事件”。

高水位暂停必须同时影响 Socket 读取和缓冲中的命令执行，否则 Pipeline 仍会继续制造回复。恢复时先检查连接状态并主动处理剩余输入。为避免中间序列化分配破坏硬上限，回复编码应支持预估/增量预算检查。

## 7. 存储与多线程演进

初版所有命令在一个 Loop 执行，KvStore 使用普通容器，不引入伪并发。

v1.0 首先为多 Loop 选取一个能解释的共享存储基线：共享 KvStore + 一把 mutex，每条命令的关键操作在一次锁持有内完成，离开锁再序列化/发送回复。GET 的值需在保护下复制或获得有明确不可变生命周期的所有权；锁内不能保存将失效的引用到锁外。INCR 的读取、检查溢出、更新是同一原子命令。

这会有锁竞争，要诚实测量。不能给每个 Loop 建独立 unordered_map 就称“共享 Redis”。后续 Hash Sharding 用 key 路由到存储所有者；跨分片多 key 命令需定义锁序或协调，保留既有多 key DEL 语义；原基线“收紧支持范围”的备选项保留为历史设计选项，按2026-10-15用户约束，未经用户明确确认不得采用。维持同连接回复顺序、跨连接共享可见性和已承诺的命令原子性。

## 8. 多 Loop 和调度

EventLoopThread 负责线程启动/退出和 Loop 可用通知；EventLoopThreadPool 管理工作线程。Acceptor 初期按 Round Robin 将新连接分配给 Loop。连接存活期间固定归属，调度优化首先只影响新连接，不实现在线迁移。

P2C 从两个候选中选较轻者；加权评分需要对连接数、待执行任务、输出字节、Loop Lag 归一化，并处理过期快照。配置和对比应基于数据，不把不同单位的原值直接相加。

SO_REUSEPORT 模式下每个 Loop 拥有监听 Socket，由内核参与新连接分配；它与集中 Acceptor 的应用 RR/P2C 是不同接入策略。对比时分别报告，不假定可以叠加获得两个优点。

## 9. EdgePulse 后续合同

使用带长度帧的 TCP 上报/订阅协议，最大帧长受限。消息包含设备标识、序列号和状态。latest-state 订阅可以把同设备尚未发送的旧状态替换为新状态，并报告合并计数；可靠事件模式不能静默合并或丢弃，采用拒绝/断开或另行设计可靠队列。限制每订阅端和全局缓冲、设备数量及状态占用，验证慢消费者下正常消费者仍能接收。

## 10. 协程与 io_uring：后续才抽象

Reactor 的 epoll 报告“可尝试 I/O”；io_uring 数据操作提交后，通过完成事件获知结果。因而 io_uring 不应被硬塞成返回 ready Channel 的同一 Poller。[Linux io_uring 手册](https://man7.org/linux/man-pages/man7/io_uring.7.html)

v2.0 在已稳定的 epoll 基线之上设计少量异步操作合同，例如 accept、read_some、write_all、sleep；规定参数所有权、部分完成、错误、取消、deadline 和回调线程。Callback 和 Coroutine 适配相同操作语义，不维护两套业务逻辑。

v3.0 用 liburing 逐步实现原生 accept/recv/send；每条 SQE 对应明确操作对象，数据缓冲保持有效直到操作终结。取消请求本身的完成不必等同于目标 I/O 已经可以释放：处理原操作、取消与超时的竞态，并在所需完成全部收敛后回收。Coroutine 恢复一次、关闭幂等、fd 复用安全都要有测试。

学习顺序：独立单操作实验 → Echo → 取消/超时 → ObserveKV 行为对齐 → 性能对比。记录本机内核、liburing 版本和实际支持能力，不按版本号猜测环境允许某个操作。

## 11. 逐步建立的目录

| 未来路径 | 内容 |
| --- | --- |
| `include/aegisio/` | 对外头文件 |
| `src/` | 基础库实现 |
| `examples/echo/` | Echo 示例 |
| `apps/observekv/` | Parser、命令、KV、应用启动 |
| `apps/edgepulse/` | 后续网关 |
| `tests/` | 单元和集成测试 |
| `bench/` | 实验脚本和输入配置 |
| `AegisIO_docs/docs/reports/` | 实验报告与结果索引 |
| `AegisIO_docs/docs/sessions/` | 会话交接记录 |
| `.github/workflows/` | 确定 GitHub 托管后建立 CI |

这张表是放置约定，不要求现在创建所有空目录或空类。

## 12. G2-04 教学阶段约定与当前适用边界

G2-04 于 2026-10-20 按单线程合同通过实现、回归与个人理解验收。详见[收尾记录](sessions/2026-10-20-g204-close.md)和[当前进度](STATUS.md)。下述行为合同保留，详见[EventLoop驱动Echo](EVENTLOOP_ECHO_STEP2.md)。本阶段用 running_ 表示整个 loop 调用，用 dispatching_ 表示当前事件批次的回调执行；增删注册在非分发阶段允许，事件回调阶段以 EBUSY 拒绝。

同线程 defer_after_batch 只允许在事件回调内入队；整批事件后 FIFO 执行本批任务，即使已请求 quit 也先完成清理。该接口不支持跨线程/循环外投递，也不允许从延迟任务中嵌套排队。最后一个注册被移除且当批任务执行完后，loop 正常结束。

Echo 过渡实现使用 ClientMap 持有 unique_ptr<Client>，Client 持有 Channel/UniqueFd；回调按值保存 fd，closing 立即阻止后续业务，实际 remove/erase/close 延迟至批次末。移除失败保持对象存活并结束服务，Loop 在连接拥有者之前销毁。保持“已登记连接和 fd 在整批中不释放”这一不变量，避免同批旧事件遇到 fd 复用。

这是此前 shared_ptr<TcpConnection> 长期方案之前的局部教学实现；当前没有跨线程或跨批持有连接的异步任务。将来引入 TcpConnection、跨线程队列与 Timer 时重新评估共享/弱引用及登记代际，不能把当前受限方案当成已经解决全部异步生命周期。
