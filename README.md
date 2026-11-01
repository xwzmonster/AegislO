# AegisIO

Linux C++20 网络库学习与开发项目，参考 Reactor 设计思想，后续通过 ObserveKV 验证协议解析、可观测性和资源控制。

## 当前实现

依据2026-10-15上传快照be16a9a，已有：

- aegisio静态库：UniqueFd、I/O辅助函数、EPollPoller、Channel、带批次末延迟操作的单线程EventLoop。
- echo_server：由EventLoop/Channel驱动epoll LT非阻塞多连接Echo，保留二进制回显、部分发送进度、半关闭回复和安全批末清理。
- channel_test、event_loop_test、event_loop_lifecycle_test三个测试；生命周期测试覆盖动态注册、同批关闭与移除最后Channel后退出。

**2026-10-20：G2-04已按当前单线程阶段合同通过验收，当前进入工时包B的正式Buffer准备，先核对既有lab实现。** 三路径与边界理解已通过；本机历史CTest、此前直接编译/TCP复验和最新快照对比的适用范围见[STATUS](AegisIO_docs/docs/STATUS.md)。本轮没有新测试运行，未直接访问WSL；整个G2与v0.9尚未完成。

正式Buffer/Acceptor/TcpConnection/TcpServer、通用跨线程任务/Timer、ObserveKV、可观测性、预算/背压、CI和Benchmark尚未完成。CTest登记不等于远程CI通过；当前受限defer不等于已完成eventfd任务系统。

## 构建与运行

在 WSL/Linux 的本仓库根目录运行：

```bash
cmake -S . -B build/cmake -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build/cmake
./build/cmake/echo_server
```

服务监听 `127.0.0.1:19090`。用另一个终端运行客户端；结束后用 Ctrl+C 停止服务。只运行一个占用该端口的演示程序。

CMake生成 `build/cmake/libaegisio.a`、`build/cmake/echo_server`、`build/cmake/channel_test`、`build/cmake/event_loop_test` 和 `build/cmake/event_loop_lifecycle_test`。运行 Channel 测试：`./build/cmake/channel_test`；EventLoop 测试：`timeout 5s ./build/cmake/event_loop_test`。完成编译后也可统一运行：`ctest --test-dir build/cmake --output-on-failure`。`ctest --test-dir build/cmake -N` 仅列出测试，应显示 Total Tests: 3；零项测试不算通过。

TCP回归脚本 `tests/echo_integration.py` 已对同字节快照的EventLoop Echo通过上一轮复验（见STATUS的E-RETEST）；先启动 echo_server，再在另一个终端运行 `python3 tests/echo_integration.py`。它不自动启动服务器，也未登记为 CTest 项。

## 文档入口

- [协作说明](AGENTS.md)
- [当前进度](AegisIO_docs/docs/STATUS.md)
- [当前任务](AegisIO_docs/docs/CURRENT_TASK.md)
- [EventLoop 第一课](AegisIO_docs/docs/EVENTLOOP_STEP1.md)
- [G2-04：EventLoop 驱动 Echo](AegisIO_docs/docs/EVENTLOOP_ECHO_STEP2.md)
- [EPollPoller 第一课](AegisIO_docs/docs/EPOLLPOLLER_STEP1.md)
- [完整项目说明](AegisIO_docs/docs/PROJECT_SPEC.md)
- [架构设计](AegisIO_docs/docs/ARCHITECTURE.md)
- [路线图](AegisIO_docs/docs/ROADMAP.md) / [每日任务](AegisIO_docs/docs/DAILY_PLAN.md) / [需求追踪](AegisIO_docs/docs/REQUIREMENTS_TRACE.md)
- [测试规范](AegisIO_docs/docs/TESTING.md)

## 仓库分工

`/home/xxwwzz/aegisio-lab` 保存学习实验；`/home/xxwwzz/project/AegisIO` 保存正式实现与本套文档。两个仓库已经存在，分别维护。项目文档保留在 `AegisIO_docs/`，不需要重新建库或移动整套文档。

11 月目标仍为单 EventLoop epoll LT + ObserveKV 四命令 + 可观测性 + 慢客户端保护 + 验证资料；已实现范围以当前进度为准。

## 版本目标

2026年11月v0.9、12月v1.0、2027年1月v1.5并提前推进v2.0、2月完成v2.0/v3.0剩余及最终验收，完整项目冲刺目标为2027-02-28。全部原功能、学习与工程标准保留；1320h为可校准初始估算，实际投入弹性安排。月/周工时、内部检查点和风险处理只在ROADMAP维护；这里只描述目标，不宣称版本已发布。
