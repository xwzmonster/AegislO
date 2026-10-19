# AegisIO 项目说明书

需求基线：2026-09-15；2026-10-15仅同步进度入口与强化排期引用，原需求/技术合同不变。实现状态只在[STATUS](STATUS.md)和代码证据中确认；最终目标2027-02-28，版本日期/工时见[ROADMAP](ROADMAP.md)，逐项映射见[REQUIREMENTS_TRACE](REQUIREMENTS_TRACE.md)。

## 1. 一句话定位

**AegisIO 是计划参考 Muduo 设计思想实现的 Linux C++20 异步网络运行时，通过 ObserveKV 和 EdgePulse 两个应用，研究网络收发、可观测性、慢客户端保护及多后端异步 I/O 的工程实现。**

“运行时”在这里指管理事件循环、连接、任务、定时器与异步操作的一组基础组件。初期把它理解成“网络库”即可。

## 2. 为什么做

学习目标是把基础语法和实际系统连接起来：从编译、资源管理、线程和 Socket，走到 Reactor、协议解析、连接生命周期与性能实验。

项目要回答四类可验证的问题：

1. 多条连接的数据分多次到达，程序怎样完整收发并正确关闭？
2. 程序吞吐下降时，怎样知道是回调阻塞、任务积压还是输出缓冲区增长？
3. 客户端持续发送但读取很慢时，服务端怎样限制资源、维持其他连接可用？
4. 加入线程池、不同调度、ET、协程、io_uring 后，行为是否仍正确，哪些负载受益？

独特性来自“问题、实现、实验、结论”的证据链。采用更多技术名词本身不构成亮点。

## 3. 三个组成部分

| 名称 | 定位 | 验证重点 |
| --- | --- | --- |
| AegisIO | 网络基础库 | Reactor、线程归属、缓冲区、定时器、异步操作 |
| ObserveKV | RESP2 子集内存 KV 服务 | 增量解析、Pipeline、工具互操作、请求延迟 |
| EdgePulse | 后续遥测网关 | 订阅扇出、慢消费者、最新状态合并、资源预算 |

ObserveKV 不是完整 Redis，初期不做持久化、复制、集群、事务、Lua、完整数据类型或完整客户端兼容。EdgePulse 首先采用自定义 TCP 应用协议，不宣称 MQTT 兼容。

## 4. 版本范围

| 版本/阶段 | 必须形成的结果 | 实际状态入口 |
| --- | --- | --- |
| 学习实验 | 构建链、RAII、线程、Socket、原始 epoll Echo | 见STATUS及历史证据，不重新起步 |
| v0.1 / G2 | 单线程 epoll LT 网络库与 Echo | 见STATUS；本表不记完成 |
| v0.5 / G3 | ObserveKV 四命令与 Pipeline | 见STATUS；本表不记完成 |
| v0.8 / G4 | 可观测性、缓冲区限制、回归测试 | 见STATUS；本表不记完成 |
| v0.9 / G5 | 11 月可展示发布版 | 见STATUS；本表不记完成 |
| v1.0 | 多 EventLoop、TTL、Fuzz、全局预算、存储模型基线 | 见STATUS；本表不记完成 |
| v1.5 | EdgePulse、负载调度、ReusePort、Hash Sharding | 见STATUS；本表不记完成 |
| v2.0 | epoll ET 与 Callback/Coroutine 双 API | 见STATUS；本表不记完成 |
| v3.0 | 原生 io_uring 后端、取消和统一行为验证 | 见STATUS；本表不记完成 |

版本号是项目内部规划，不意味着这些版本已存在。先满足功能门槛，再创建实际版本标签。

## 5. v0.9 需求与验收映射

| ID | 要求 | 最低验收证据 |
| --- | --- | --- |
| NET-01 | epoll LT、非阻塞监听与连接 | 多连接 Echo、反复断连、错误路径 |
| NET-02 | EventLoop/Channel/EPollPoller | 模块职责清楚，事件注册/修改/移除测试 |
| NET-03 | Acceptor/TcpConnection/TcpServer/Buffer | 部分读写、输出清空、fd 清理验证 |
| TASK-01 | eventfd 与有界跨线程任务投递 | 生产者投递、唤醒、停止时行为测试 |
| KV-01 | RESP2 命令请求增量解析 | 任意分段、多个请求一起到达、非法输入测试 |
| KV-02 | PING、SET、GET、DEL | redis-cli 及原始字节客户端验证 |
| KV-03 | Pipeline 与顺序 | 同连接命令按接收顺序执行、按序回复 |
| OBS-01 | Metrics 和 Loop Lag | 注入慢回调后可观测变化 |
| OBS-02 | 处理延迟直方图 | 固定边界、样本数、单位、分位估计测试 |
| BP-01 | 输出高低水位和硬上限 | 慢读客户端导致暂停/恢复/关闭的证据 |
| LIM-01 | 输入、参数、连接和任务预算 | 超限拒绝，其他连接继续工作 |
| ENG-01 | 自动测试、Sanitizer、CI | 与发布提交对应的真实运行记录 |
| PERF-01 | 可复现实验和演示 | 环境、参数、原始数据、限制说明 |

多线程线程池、EXISTS/INCR 是增强项。截止检查未达成时进入 v1.0；正确性、协议边界、关键亮点与文档证据不降级为口头承诺。

## 6. ObserveKV 初版协议合同

请求支持“非空数组，元素全部为非空值的 bulk string”，可包含长度为零的字符串；命令名称以 ASCII 大小写不敏感处理，key/value 保持原始字节。请求中的 null bulk、嵌套数组及其他 RESP 类型不属于初版范围。响应按命令需要使用 simple string、error、integer、bulk string、null bulk。

RESP 的 bulk 长度以字节计，能表达包含空字节的数据；客户端命令采用 bulk strings 数组。这是增量解析和二进制安全的依据。[Redis 协议说明](https://redis.io/docs/latest/develop/reference/protocol-spec/)

| 命令 | 初版范围 | 返回约定 |
| --- | --- | --- |
| `PING` / `PING message` | 支持无参数或一个消息 | 无参 `+PONG`；带参回复同内容 bulk |
| `SET key value` | 仅三参数形式，不支持 NX/EX 等选项 | 成功 `+OK` |
| `GET key` | 一个 key | 存在则 bulk，缺失则 null bulk |
| `DEL key [key ...]` | 至少一个 key；重复 key 只删除一次 | 实际删除数量的 integer |
| 未知命令/参数数目错误 | 消息边界可确定 | `-ERR ...`，连接可以继续使用 |
| 非法格式/声明规模超限 | 无法可靠继续解析 | 有界错误回复后关闭，或直接关闭；策略固定并测试 |

不支持 inline 命令解析和 RESP3。所谓 redis-cli 兼容，限定为记录版本下的 RESP2 支持命令；不能推导出任意 Redis 客户端都兼容。附加探测命令如 `HELLO`、`CLIENT`、`CONFIG`、`SELECT` 是否出现，要在工具对接时核实；显式说明不支持，只有需要且语义明确时才扩展，不能返回假成功。

增量 Parser 至少区分 `NeedMore`、`Complete`、`ProtocolError`；超限可以作为带原因的 `ProtocolError`。推荐消费式状态机，保留游标和已完成参数，避免每到一个字节从头重扫整个请求。无完整命令时不能执行 SET；同连接后续命令不得超越前面的未完成命令。

## 7. 可观测性合同

| 指标 | 初版定义 |
| --- | --- |
| active_connections | 当前 Loop 拥有的活跃连接数 |
| bytes_read / bytes_written | 实际从/向 Socket 成功传输的应用字节计数 |
| pending_tasks | 等待执行的任务数；不含已经取出的当前批次 |
| output_buffer_bytes | 用户态待发送字节数；不包含内核 Socket Buffer |
| loop_lag | 定时探针预定执行时刻到实际开始执行时刻的非负差值 |
| slow_callbacks | 执行时长超过明确阈值的回调次数 |
| requests_total / protocol_errors | 完整请求数/协议错误数 |
| request_processing_latency | 完整请求可处理到回复序列化并被发送路径接受的用时 |

全部时长使用单调时钟，报告单位明确。处理延迟不包含客户端网络往返或回复完全送达的时间；客户端端到端延迟单独报告。

直方图采用固定桶的初版实现，p50/p95/p99 是桶级估计，报告窗口和桶精度；`+Inf` 桶包含相应样本时只报告超出最大有限边界，不能伪造精确数值。跨 Loop 合并桶计数后计算分位数，不能平均各 Loop 的 p99。

初版定期导出结构化快照文件即可，不要求网页仪表盘。记录导出开销；若同步文件写入影响 Loop，在后续改为有界异步导出。

## 8. 慢客户端与资源限制

初始实验参数建议：输出低水位 256 KiB、高水位 512 KiB、硬上限 1 MiB；单 value 上限 256 KiB，单请求总量上限 1 MiB；参数数目上限 128，长度头行上限 64 字节。它们是可配置的项目初值，后续用测试确定，绝不是 Redis 的完整限制。

达到输出高水位时暂停读取并暂停处理已缓存在输入中的后续命令；继续发送既有回复。低于低水位后恢复，并调度处理既有输入。下一次追加将越过硬上限时，在分配前拒绝并关闭慢连接。必须限制单轮处理预算以免大 Pipeline 独占 Loop。

单连接上限不能证明整个进程内存有界。初版还设置最大连接数、输入限制、任务队列限制及 KV 逻辑数据预算，明确预算统计不等于 RSS；v1.0 再实施全局动态缓冲区预算。ObserveKV 中 key 数和总 key/value 字节预算用受控插入策略维护，容量不足时返回固定错误，不悄悄丢弃已有 key。

Pipeline 下服务端可能积压回复；这是本项目慢客户端实验的业务依据。[Redis Pipeline 说明](https://redis.io/docs/latest/develop/using-commands/pipelining/)

## 9. 长期能力的完成标准

| 能力 | 必须解决的问题 |
| --- | --- |
| 多 EventLoop | 一个连接固定归属一个 Loop；跨线程投递、关闭、停机可验证 |
| TTL | 单调时钟、过期语义、惰性删除和定期清理；过期 key 在读取前正确处理 |
| Hash Sharding | key 所有权一致；跨分片 DEL 等命令明确原子性和回复顺序策略 |
| 负载调度 | RR 基线、P2C、加权评分；度量尺度统一，负载采样过时也有稳定行为 |
| ReusePort | 对比单 Acceptor 与每 Loop Listener；区分内核连接分配和应用调度 |
| EdgePulse | latest-state 模式可合并，可靠消息不能静默丢弃；序列号揭示跳过 |
| ET | 正确处理就绪排空、预算耗尽后的显式重调度 |
| 协程 | 操作完成、超时、取消争用只恢复一次；frame 与连接生命周期清楚 |
| io_uring | 原生 Accept/Recv/Send 和取消，等待完成事件后安全回收资源 |

不预设多线程、ET、协程或 io_uring 更快。每一项都应保持行为合同，并通过相同工作负载对比。

## 10. 项目价值与限制

可用于展示 Linux 网络、C++ 资源管理、系统调试与工程验证能力。发布前不宣称生产就绪；性能报告只支持已测环境与负载。前期学习和实现并行，不要求一次精通全部 C++；每一模块对应的资源、线程、数据路径与错误处理需要能亲口解释。
