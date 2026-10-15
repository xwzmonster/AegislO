# AegisIO

Linux C++20 网络库学习与开发项目，参考 Reactor 设计思想，后续通过 ObserveKV 验证协议解析、可观测性和资源控制。

## 当前实现

截至 2026-10-12，正式仓库已有：

- aegisio 静态库：UniqueFd、I/O 辅助函数、EPollPoller、Channel、固定集合的单线程 EventLoop。
- echo_server：通过 Poller 实现 epoll LT 非阻塞多连接和二进制回显，保留部分写入进度及半关闭后的回复。
- channel_test：空回调安全、设置时不执行、按实际事件调用、事件兴趣保持；四组显式检查已正确实现。
- event_loop_test：真实 socketpair 自动分发、两轮运行、登记身份/错误码、监听事件更新、移除后 fd 仍有效。

Channel/EventLoop 尚未接入 Echo。当前 G2-03 的基础分发和监听更新已通过，CTest 已接入且用户本机 Debug/Release 均 2/2 通过，下一完整功能块为 G2-04：批次末动态注册/清理，并让 Echo 使用 EventLoop。

ObserveKV、可观测性、输出水位与硬上限、CI、Benchmark 尚未实现。CTest 已登记两个测试程序，每项超时 5 秒；channel_test 的显式检查已修正，用户本机 Debug/Release 各 2/2 通过。不等于已建立自动化测试流水线。

## 构建与运行

在 WSL/Linux 的本仓库根目录运行：

```bash
cmake -S . -B build/cmake -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build/cmake
./build/cmake/echo_server
```

服务监听 `127.0.0.1:19090`。用另一个终端运行客户端；结束后用 Ctrl+C 停止服务。只运行一个占用该端口的演示程序。

CMake 生成 `build/cmake/libaegisio.a`、`build/cmake/echo_server`、`build/cmake/channel_test` 和 `build/cmake/event_loop_test`。运行 Channel 测试：`./build/cmake/channel_test`；EventLoop 测试：`timeout 5s ./build/cmake/event_loop_test`。完成编译后也可统一运行：`ctest --test-dir build/cmake --output-on-failure`。`ctest --test-dir build/cmake -N` 仅列出测试，应显示 Total Tests: 2；零项测试不算通过。

TCP 回归脚本 `tests/echo_integration.py` 已对当前 Poller Echo 验证通过；先启动 echo_server，再在另一个终端运行 `python3 tests/echo_integration.py`。它不自动启动服务器，也未登记为 CTest 项。

## 文档入口

- [协作说明](AGENTS.md)
- [当前进度](AegisIO_docs/docs/STATUS.md)
- [当前任务](AegisIO_docs/docs/CURRENT_TASK.md)
- [EventLoop 第一课](AegisIO_docs/docs/EVENTLOOP_STEP1.md)
- [G2-04：EventLoop 驱动 Echo](AegisIO_docs/docs/EVENTLOOP_ECHO_STEP2.md)
- [EPollPoller 第一课](AegisIO_docs/docs/EPOLLPOLLER_STEP1.md)
- [完整项目说明](AegisIO_docs/docs/PROJECT_SPEC.md)
- [架构设计](AegisIO_docs/docs/ARCHITECTURE.md)
- [路线图](AegisIO_docs/docs/ROADMAP.md)
- [测试规范](AegisIO_docs/docs/TESTING.md)

## 仓库分工

`/home/xxwwzz/aegisio-lab` 保存学习实验；`/home/xxwwzz/project/AegisIO` 保存正式实现与本套文档。两个仓库已经存在，分别维护。项目文档保留在 `AegisIO_docs/`，不需要重新建库或移动整套文档。

11 月目标仍为单 EventLoop epoll LT + ObserveKV 四命令 + 可观测性 + 慢客户端保护 + 验证资料；已实现范围以当前进度为准。
