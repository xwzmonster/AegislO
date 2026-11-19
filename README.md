# AegisIO

Linux C++20 网络库学习与开发项目，参考 Reactor 设计思想，后续通过 ObserveKV 验证协议解析、可观测性和资源控制。

## 当前实现

核验提交为 `ccf2f6b`。静态库已有 UniqueFd、I/O 辅助函数、EPollPoller、Channel、单线程 EventLoop、Buffer 和 Acceptor。Echo 用 Acceptor 接入新连接，连接表、读写及批末清理仍在 `examples/echo/main.cpp` 中。

当前在工时包 B，将现有读写和连接管理迁入 TcpConnection 与 TcpServer，并把正式 Buffer 接入收发。G2-04 已按单线程合同验收，整个 G2 与 v0.9 仍在开发。源码、归档测试、待补验证分别见[当前进度](AegisIO_docs/docs/STATUS.md)。

## 构建与运行

在 WSL/Linux 的本仓库根目录运行：

```bash
cmake -S . -B build/cmake -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build/cmake
./build/cmake/echo_server
```

服务监听 `127.0.0.1:19090`。用另一个终端运行客户端；结束后用 Ctrl+C 停止服务。只运行一个占用该端口的演示程序。

构建生成静态库、Echo 服务和五个 C++ 测试可执行文件。运行 `ctest --test-dir build/cmake -N` 可列出六项，其中五项是 C++ 测试，另一项为真实 TCP 集成。运行 `ctest --test-dir build/cmake --output-on-failure` 执行全套。

自动集成项 `echo_integration` 调用 `tests/run_echo_integration.py` 启停正式 Echo，并运行 `tests/echo_integration.py`。运行 CTest 前应释放本机 19090 端口。手工调试时也可在已有服务上直接执行后一个脚本。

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
