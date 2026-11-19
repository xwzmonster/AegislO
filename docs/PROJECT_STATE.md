# AegisIO 项目进度、结构与功能追踪表 (docs/PROJECT_STATE.md)
> 源码快照基准：2026-11-19 (用户上传纯净源码包 AegisIO.zip)
> 状态定义：[未开始] | [开发中] | [代码待验收] | [代码已验收、理解待验收] | [完整已验收] | [阻塞]

## 1. 当前已确认的正式仓库目录结构
AegisIO/
├── CMakeLists.txt
├── LICENSE
├── README.md
├── AegisIO_g204_echo_smoke_reference.py
├── docs/
│   ├── PROJECT_STATE.md                 [唯一进度、接口摘要与功能追踪入口]
│   ├── ARCHITECTURE.md                  [架构、所有权、线程模型与设计决策]
│   └── BENCHMARK.md                     [测试环境、方法、压测数据与局限性分析]
├── include/aegisio/
│   ├── unique_fd.h                      [完整已验收]
│   ├── io_utils.h                       [完整已验收]
│   ├── channel.h                        [完整已验收]
│   ├── epoll_poller.h                   [完整已验收]
│   ├── event_loop.h                     [完整已验收]
│   ├── acceptor.h                       [完整已验收]
│   └── buffer.h                         [完整已验收]
├── src/
│   ├── unique_fd.cpp
│   ├── io_utils.cpp
│   ├── channel.cpp
│   ├── epoll_poller.cpp
│   ├── event_loop.cpp
│   ├── acceptor.cpp
│   └── buffer.cpp
├── tests/
│   ├── channel_test.cpp                 [CTest 已通过]
│   ├── event_loop_test.cpp              [CTest 已通过]
│   ├── event_loop_lifecycle_test.cpp    [CTest 已通过]
│   ├── acceptor_test.cpp                [CTest & Sanitizer 已通过]
│   ├── buffer_test.cpp                  [CTest & Sanitizer 已通过]
│   ├── echo_integration.py              [Echo 集成测试脚本]
│   └── run_echo_integration.py          [Echo 集成测试驱动]
└── examples/echo/
    └── main.cpp                         [基于 EventLoop/Acceptor/Buffer 的直接驱动版 Echo]

## 2. 已完成模块的公开接口契约摘要（具体签名以源码包 .h 为准）
1. aegisio::UniqueFd (unique_fd.h)：RAII 独占管理 Linux fd，禁拷贝、支持移动语义。
2. aegisio::io_utils (io_utils.h)：非阻塞 socket 创建与底层 I/O 辅助函数。
3. aegisio::Channel (channel.h)：封装 fd 与事件回调分发，联动 EventLoop 与 EpollPoller（进入 F-05 时需核验事件分发期间连接销毁的保活合同）。
4. aegisio::EpollPoller (epoll_poller.h)：封装 epoll（LT 模式），管理 Channel 注册、更新与移除。
5. aegisio::EventLoop (event_loop.h)：单线程 Reactor 事件循环核心，支持批次事件分发与延迟移除保护。
6. aegisio::Acceptor (acceptor.h)：封装监听 socket、非阻塞 accept 循环与新连接回调分发。
7. aegisio::Buffer (buffer.h)：应用层非阻塞读写缓冲区（含 prependable/readable/writable 区域管理与 readFd 零散读）。

## 3. 全景功能追踪表（Feature Traceability Matrix）

| 功能 ID | 模块 / 功能名称 | 目标版本 | 前置依赖 | 源码位置 | 测试证据与验收要求 | 当前状态 |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| F-01 | UniqueFd & io_utils 底层封装 | v0.9 | 无 | include/aegisio/unique_fd.h, io_utils.h 及 src/ | 基础构建及上层组件联调通过 | [完整已验收] |
| F-02 | Channel & EpollPoller (LT) & EventLoop | v0.9 | F-01 | channel.*, epoll_poller.*, event_loop.* | channel_test, event_loop_test, event_loop_lifecycle_test | [完整已验收] |
| F-03 | Buffer 应用层非阻塞读写缓冲区 | v0.9 | F-01 | include/aegisio/buffer.h, src/buffer.cpp | buffer_test (Debug/Release + ASan/UBSan) | [完整已验收] |
| F-04 | Acceptor 连接接收器与基础 Echo 闭环 | v0.9 | F-02, F-03 | acceptor.*, examples/echo/main.cpp | acceptor_test (+ASan/UBSan), echo_integration.py | [完整已验收] |
| F-05 | TcpConnection 与 TcpServer 单 Reactor 闭环 | v0.9 | F-02~F-04 | 待建 tcp_connection.*, tcp_server.* | 待建 tcp_connection_test、半关闭/短写/UAF保活/Echo重构回归 + ASan | [开发中] |
| F-06 | eventfd 跨线程任务投递与 EventLoopThreadPool (含可选 SO_REUSEPORT) | v0.9 | F-05 | 待建 event_loop_thread.*, event_loop_thread_pool.* | 跨线程投递、并发关闭测试 + TSan (ThreadSanitizer) 验证 | [未开始] |
| F-07 | 定时器队列（基于 steady_clock / timerfd） | v0.9 | F-02 | 待建 timer_queue.* 或 event_loop 定时扩展 | 定时触发精度、取消任务、回调重入单元测试 | [未开始] |
| F-08 | RESP2 二进制安全增量解析器与 Pipeline 支持（含单帧/输入缓冲硬上限） | v0.9 | F-03, F-05 | 待建 include/aegisio/resp_parser.h 及 src/ | 任意分包/粘包、二进制 \r\n/\0、恶意超长报文拒绝、Pipeline 顺序测试 | [未开始] |
| F-09 | ObserveKV 分片并发存储、原子命令 (PING/SET/GET/DEL/EXISTS/INCR) 与 TTL 键过期 | v0.9 | F-06~F-08 | 待建 observe_kv/* | 多线程并发 INCR 原子性测试 (+TSan)、惰性+定期过期边界测试、redis-cli 联调 | [未开始] |
| F-10 | 可观测性指标：连接/流量/请求计数、Loop Lag 监测与延迟直方图 (Histogram) | v1.0 | F-05, F-06 | 待建 metrics.* / histogram.* | 指标并发准确性测试、延迟分位数统计单元测试 | [未开始] |
| F-11 | 高/低水位输出背压控制、连接数与内存预算控制 | v1.0 | F-05, F-09 | tcp_connection.* 扩展及资源控制模块 | 慢客户端堆积模拟测试、高/低水位切换与内存硬上限保护测试 | [未开始] |
| F-12 | RESP2 Fuzz 测试、CI 自动流水线与 redis-benchmark 多维对比实验（单/多 Reactor、全局锁/分片锁、慢客户端） | v1.0 | F-08~F-11 | tests/fuzz/, .github/workflows/, docs/BENCHMARK.md | CI 自动阻断构建、Fuzz 无崩溃、固定环境多轮压测与延迟/锁竞争分析报告 | [未开始] |
| F-13 | epoll ET (边缘触发) 模式演进与 LT/ET 同负载对比 | v1.5 | F-12 | epoll_poller.*, tcp_connection.* 扩展 | 循环读写至 EAGAIN 不丢事件、防饥饿测试、LT/ET 可复现实验对比 | [未开始] |
| F-14 | C++20 Coroutine 异步接口封装（完整挂起/恢复/取消销毁生命周期） | v2.0 | F-12 | 待建 coroutine/* | 连接提前关闭取消、挂起期缓冲区有效性 + ASan 验证、与回调版对比 | [未开始] |
| F-15 | EdgePulse 运行时负载感知（Loop Lag/连接数/队列深度）与多 Reactor 动态调度 | v2.0 | F-06, F-10 | 待建 edge_pulse/* | 负载脉冲采集验证与不均衡负载下的动态分发对比测试 | [未开始] |
| F-16 | Linux 原生 io_uring 异步后端（含在途请求管理、取消与关闭回收） | v3.0 | F-12~F-14 | 待建 io_uring_backend.* | TCP 完整收发闭环、在途操作取消无泄漏 (+ASan)、与 epoll 公平对比分析 | [未开始] |

## 4. 当前推进焦点与前置条件（Next Action）
- 当前任务：F-05 TcpConnection 与 TcpServer 单 Reactor 完整闭环。
- 准入检查：基于最新上传的源码压缩包，检查现有 Channel、EventLoop、Acceptor、Buffer 是否存在真实缺陷或接口缺失（特别是事件分发期间连接销毁的保活机制），将 examples/echo/main.cpp 迁移至 TcpServer -> TcpConnection 标准架构并通过 echo_integration.py 与新增单元测试。