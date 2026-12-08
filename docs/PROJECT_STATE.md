# AegisIO 项目进度与功能追踪

2026-12-09 在本地 WSL2 核对。Git 基线为 `main` 的 `3d955a5`，叠加本轮工作区改动。F-01～F-04 的完整验收沿用 2026-11-19 源码快照记录。该快照中的 F-05 状态为「开发中」。

| 路径 | 职责 |
| --- | --- |
| `include/aegisio/`、`src/` | fd、epoll LT、EventLoop、线程池、Acceptor、TCP、缓冲、RESP2 和指标 |
| `examples/echo/` | 使用 TcpServer/TcpConnection 的 Echo |
| `apps/observekv/` | RESP2 服务入口、命令分派、分片 KV 及 TTL |
| `tests/`、`tests/fuzz/` | 单元测试、真实 TCP 集成、RESP2 Fuzz 与种子 |
| `bench/`、`.github/workflows/` | 本地压测驱动和 Linux CI 工作流 |

线程归属和公开使用约定见 [ARCHITECTURE.md](ARCHITECTURE.md)。

## 功能追踪

| 功能 ID | 模块 / 功能名称 | 目标版本 | 前置依赖 | 源码位置 | 测试证据与验收要求 | 当前状态 |
| :--- | :--- | :--- | :--- | :--- | :--- | :--- |
| F-01 | UniqueFd & io_utils 底层封装 | v0.9 | 无 | include/aegisio/unique_fd.h, io_utils.h 及 src/ | 基础构建及上层组件联调通过 | [完整已验收] |
| F-02 | Channel & EpollPoller (LT) & EventLoop | v0.9 | F-01 | channel.*, epoll_poller.*, event_loop.* | channel_test, event_loop_test, event_loop_lifecycle_test | [完整已验收] |
| F-03 | Buffer 应用层非阻塞读写缓冲区 | v0.9 | F-01 | include/aegisio/buffer.h, src/buffer.cpp | buffer_test (Debug/Release + ASan/UBSan) | [完整已验收] |
| F-04 | Acceptor 连接接收器与基础 Echo 闭环 | v0.9 | F-02, F-03 | acceptor.*, examples/echo/main.cpp | acceptor_test (+ASan/UBSan), echo_integration.py | [完整已验收] |
| F-05 | TcpConnection / TcpServer 单 Reactor 闭环与 Echo 迁移 | v0.9 | F-02～F-04 | `tcp_connection.*`、`tcp_server.*`、`examples/echo` | Echo 二进制收发、半关闭、100 次重连。真实 TCP 短写、EAGAIN、重复关闭、排空超时。批内两事件与批末析构回归 | [代码已验收、理解待验收] |
| F-06 | eventfd 跨线程投递、EventLoopThreadPool、SO_REUSEPORT | v0.9 | F-05 | `event_loop.*`、`event_loop_thread_pool.*`、`tcp_server.*`、`acceptor.*` | `event_loop_async_test` 验证停机竞态、已接受任务排空及 join。`tcp_connection_test` 验证 RR 与 SO_REUSEPORT | [代码已验收、理解待验收] |
| F-07 | 单调时钟定时器队列 | v0.9 | F-02 | `event_loop.*` | `event_loop_async_test` 验证不提前触发、同批取消及回调重入。`tcp_connection_test` 验证排空期限 | [代码已验收、理解待验收] |
| F-08 | RESP2 增量解析、Pipeline、单帧及输入上限 | v0.9 | F-03、F-05 | `resp_parser.*`、`apps/observekv/main.cpp` | `resp_parser_test` 任意分包、二进制数据、非法长度及精确上限。`observekv_integration` 测 400 条流水线和残帧 EOF | [代码已验收、理解待验收] |
| F-09 | ObserveKV 分片 KV、原子 INCR、多键命令与 TTL | v0.9 | F-06～F-08 | `apps/observekv/kv_store.*`、`apps/observekv/main.cpp` | `kv_store_test` 的 16,000 次并发自增及两种过期回归。TCP 并发 1,600 次 INCR 和 redis-cli 6.0.16 联通 | [代码已验收、理解待验收] |
| F-10 | Per-Loop 与全局连接、流量、请求、Lag 和延迟分位数 | v1.0 | F-05、F-06 | `metrics.*`、`event_loop.*`、`tcp_connection.*`、`tcp_server.*` | `metrics_test` 比对直方图合并、分位数和慢回调。TCP 集成核对全局和工作 Loop 的精确计数 | [代码已验收、理解待验收] |
| F-11 | 输出高低水位、连接与 TCP 缓冲内存预算 | v1.0 | F-05、F-09 | `tcp_connection.*`、`tcp_server.*`、`buffer_budget.*`、`buffer.*` | `buffer_budget_test` 并发竞争、堆分配归还。`observekv_limits` 覆盖慢读者停读/恢复、连接拒绝、预算拒绝及连接退出归还 | [代码已验收、理解待验收] |
| F-12 | CTest、Sanitizer、RESP2 Fuzz、GitHub Actions 与性能对照 | v1.0 | F-08～F-11 | `CMakeLists.txt`、`tests/fuzz`、`.github/workflows/ci.yml`、`bench/observekv_bench.py` | 本地四组 CTest 各 14/14。Fuzz 20,000 次。单/多 Reactor、全局/分片锁及慢客户端实测见 [BENCHMARK.md](BENCHMARK.md)。GitHub Actions 待远端运行 | [代码待验收] |
| F-13 | epoll ET (边缘触发) 模式演进与 LT/ET 同负载对比 | v1.5 | F-12 | epoll_poller.*, tcp_connection.* 扩展 | 循环读写至 EAGAIN 不丢事件、防饥饿测试、LT/ET 可复现实验对比 | [未开始] |
| F-14 | C++20 Coroutine 异步接口封装（完整挂起/恢复/取消销毁生命周期） | v2.0 | F-12 | 待建 coroutine/* | 连接提前关闭取消、挂起期缓冲区有效性 + ASan 验证、与回调版对比 | [未开始] |
| F-15 | EdgePulse 运行时负载感知（Loop Lag/连接数/队列深度）与多 Reactor 动态调度 | v2.0 | F-06, F-10 | 待建 edge_pulse/* | 负载脉冲采集验证与不均衡负载下的动态分发对比测试 | [未开始] |
| F-16 | Linux 原生 io_uring 异步后端（含在途请求管理、取消与关闭回收） | v3.0 | F-12~F-14 | 待建 io_uring_backend.* | TCP 完整收发闭环、在途操作取消无泄漏 (+ASan)、与 epoll 公平对比分析 | [未开始] |

## 本轮验证

- 改动前在 `/tmp/aegisio-baseline` 配置 Debug、Ninja 并运行 CTest。沙箱内 4/6，监听 socket 创建受限。沙箱外 6/6。
- 分批在 `/tmp/aegisio-f05` 跑到 7/7，`/tmp/aegisio-f07` 跑到 8/8 并核对 RR/SO_REUSEPORT。F-08～F-09 的 `resp_parser_test`、`kv_store_test`、`observekv_integration` 3/3；redis-cli 6.0.16 使用默认 RESP2。`/tmp/aegisio-f11` 的指标、预算和 TCP 全量回归 14/14。
- 最终使用独立的 Debug、Release、ASan/UBSan、TSan 构建目录运行 CTest，各 14/14。排空超时回归覆盖真实 TCP 发送窗口耗尽后归还连接和缓冲。
- Clang 14 libFuzzer 使用仓库中的 5 个种子，固定随机种子 20261209，20,000 次。首次在沙箱内的 LeakSanitizer 退出检查受限，沙箱外复跑完整通过。复现命令与压测原始数据位置见 [BENCHMARK.md](BENCHMARK.md)。
- GitHub Actions 工作流已配置，YAML 和任务矩阵已在本地解析。GitHub 托管运行仍待验证。F-05～F-11 的理解验收待用户完成。
