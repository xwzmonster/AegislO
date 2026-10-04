# AegisIO

Linux C++20 网络库学习与开发项目，参考 Reactor 设计思想，后续通过 ObserveKV 验证协议解析、可观测性和资源控制。

## 当前实现

截至 2026-10-02，正式仓库已有：

- `aegisio` 静态库目标：UniqueFd 和 I/O 辅助函数。
- `echo_server` 示例：原始 epoll LT、非阻塞多连接、二进制回显、部分写入进度、半关闭后发送剩余回显。
- 用户本机 CMake/Ninja 构建和基本、多连接、64 KiB 二进制回显验证。

网络事件循环和连接管理目前仍在 `examples/echo/main.cpp`。下一步实现 EPollPoller，再逐步拆出 EventLoop、Channel、Acceptor 和 TcpConnection。

ObserveKV、可观测性、输出水位与硬上限、自动化测试/CI、Benchmark 尚未实现。当前版本是开发基线，尚未达到 v0.9 发布标准。

## 构建与运行

在 WSL/Linux 的本仓库根目录运行：

```bash
cmake -S . -B build/cmake -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build/cmake
./build/cmake/echo_server
```

服务监听 `127.0.0.1:19090`。用另一个终端运行客户端；结束后用 Ctrl+C 停止服务。只运行一个占用该端口的演示程序。

CMake 生成 `build/cmake/libaegisio.a` 和 `build/cmake/echo_server`。当前 CMake 尚未注册 CTest 测试，不能把零项测试记作通过。

## 文档入口

- [协作说明](AGENTS.md)
- [当前进度](AegisIO_docs/docs/STATUS.md)
- [当前任务](AegisIO_docs/docs/CURRENT_TASK.md)
- [EPollPoller 第一课](AegisIO_docs/docs/EPOLLPOLLER_STEP1.md)
- [完整项目说明](AegisIO_docs/docs/PROJECT_SPEC.md)
- [架构设计](AegisIO_docs/docs/ARCHITECTURE.md)
- [路线图](AegisIO_docs/docs/ROADMAP.md)
- [测试规范](AegisIO_docs/docs/TESTING.md)

## 仓库分工

`/home/xxwwzz/aegisio-lab` 保存学习实验；`/home/xxwwzz/project/AegisIO` 保存正式实现与本套文档。两个仓库已经存在，分别维护。项目文档保留在 `AegisIO_docs/`，不需要重新建库或移动整套文档。

11 月目标仍为单 EventLoop epoll LT + ObserveKV 四命令 + 可观测性 + 慢客户端保护 + 验证资料；已实现范围以当前进度为准。
