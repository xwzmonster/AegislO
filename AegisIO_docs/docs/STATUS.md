# 当前进度：事实入口

更新时间：2026-10-02（Asia/Singapore）。依据用户上传的 AegisIO.zip、用户本机命令输出和上传副本复验；不是对用户电脑的实时访问。

## 当前定位

| 字段 | 当前值 |
| --- | --- |
| 学习仓库 | `/home/xxwwzz/aegisio-lab`，已存在 |
| 正式仓库 | `/home/xxwwzz/project/AegisIO`，已存在，上传快照带 Git 元数据及远程配置 |
| 文档目录 | 正式仓库内 `AegisIO_docs/docs/` |
| 当前任务 | G2-01：提取 EPollPoller，并保持 Echo 行为一致 |
| 最近通过的代码阶段 | G1 原始 epoll LT Echo；正式静态库与示例构建基线 |
| 理解状态 | 已讲解；需要学习者复述所有权、事件兴趣更新、EOF 和剩余输出的关系，尚未独立验收 |
| 11 月目标 | 争取 11-22 发布 v0.9，11 月底作为修复缓冲；取决于各阶段验收 |

## 已有文件和目标

| 文件/目标 | 当前事实 |
| --- | --- |
| `CMakeLists.txt` | C++20；`aegisio` STATIC；`echo_server` 链接该库；目标级警告选项 |
| `include/aegisio/unique_fd.h`、`src/unique_fd.cpp` | 唯一 FD 所有权、禁止复制、支持移动、析构关闭 |
| `include/aegisio/io_utils.h`、`src/io_utils.cpp` | 阻塞式 write_all 和 set_nonblocking |
| `examples/echo/main.cpp` | 原始 epoll LT Echo；Client 状态、连接集合、接收/发送、事件注册/更新/移除尚在示例中 |
| CTest / CI | 当前上传源码未接入；不能声称自动测试或 CI 已通过 |

`write_all` 不能直接充当非阻塞连接的有状态输出队列；Echo 使用 `Client::output` 与 `sent` 保存部分写入进度。

## 验证证据

### 用户本机

用户在 `/home/xxwwzz/project/AegisIO` 配置并构建成功：

```bash
cmake -S . -B build/cmake -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build/cmake
./build/cmake/echo_server
```

用户提供了基本回显、多连接（A 空闲时 B 可完成回显，B 结束后 A 继续）、64 KiB 二进制数据一致的通过输出。

客户端通过 Python 标准库连接 `127.0.0.1:19090`；其终端当前目录在 aegisio-lab 不影响它连接正式仓库启动的服务器。

### 上传副本复验

本次审阅环境没有 CMake/Ninja，因此没有在这里运行用户的 CMake 构建。使用 G++ C++20 与警告选项分别编译两个基础源文件，用 `ar` 生成静态库，再链接上传的 Echo 示例；无编译诊断。

该独立构建通过：多连接、包含空字节的数据、64 KiB 字节对比、空连接半关闭和 EOF。此前原始 epoll 示例还在缩小发送缓冲区的测试配置下实际触发部分写入和 EAGAIN，256 KiB 回显一致；此项不是新运行的正式仓库自动化测试。

这些证据证明当前基础路径可工作，不等于通过资源耗尽、长时间稳定性、资源上限、性能或所有异常路径验证。

## Git 状态（上传时快照）

最近提交：`abe8663`，主题 `docs: project documentation`。正式仓库此前确实已经创建并保存过项目文档。

上传快照中 `.gitignore`、`CMakeLists.txt`、`include/`、`src/`、`examples/` 尚未被跟踪。用户本地如已有后续提交，以本地 `git status` 为准；此处不声称已经提交、推送或修改用户 WSL 文件。

## 版本看板

| 阶段 | 代码状态 | 理解状态 |
| --- | --- | --- |
| G0 构建/调试/Git基础 | 后续 CMake 和 Git 有证据；早期 GDB 等细项未在本包重验，不要求因此重做全部课程 | 按需补充 |
| G1 原始 epoll LT Echo | 当前基础场景代码通过 | 待独立复述 |
| 正式工程骨架 | 静态库＋Echo 示例通过 | 库与示例依赖关系待复述 |
| G2-01 EPollPoller | 待实现 | 待学习/验收 |
| G2 后续 Reactor 模块 | 待实现 | 待学习/验收 |
| G3 ObserveKV | 待实现 | 待学习/验收 |
| G4 可观测性/资源限制 | 待实现 | 待学习/验收 |
| G5 发布与实验报告 | 待实现 | 待学习/验收 |

## 下一步

执行 [CURRENT_TASK](CURRENT_TASK.md) 与 [EPollPoller 第一课](EPOLLPOLLER_STEP1.md)。完成后更新代码验证、理解验证、实际提交号和下一任务。
