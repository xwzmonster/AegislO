# 当前进度：事实入口

更新时间：2026-10-08（Asia/Singapore）。依据 AegisIO(1).zip、用户本机输出、用户解释与上传副本验证。未直接访问或修改用户 WSL。

## 当前定位

- 正式仓库：/home/xxwwzz/project/AegisIO。
- 学习仓库：/home/xxwwzz/aegisio-lab，保持独立。
- 文档目录：AegisIO_docs/docs/。
- 已通过代码阶段：G2-01 EPollPoller；G2-02 独立 Channel。
- 下一任务：G2-03 固定注册集合的单线程 EventLoop，见 CURRENT_TASK 和 EVENTLOOP_STEP1。
- Channel 尚未接入 Echo；EventLoop、TcpConnection、ObserveKV 均尚未实现。
- 11 月范围沿用 ROADMAP，按验收推进，不按日历跳课。

## 文件和目标

| 文件或目标 | 当前事实 |
| --- | --- |
| aegisio | STATIC 库，包含 unique_fd.cpp、io_utils.cpp、epoll_poller.cpp、channel.cpp |
| echo_server | 已使用 EPollPoller；accept、连接集合、读写与关闭仍在 examples/echo/main.cpp |
| channel_test | tests/channel_test.cpp，验证空回调、注册不执行、实际事件分发与兴趣保持 |
| Channel | 借用 int FD，保存事件兴趣及 std::function 回调，不关闭 FD |
| EPollPoller | 独占 epoll 实例；add/modify/remove/wait；不拥有连接 FD |
| CTest / CI | 尚未配置，不能将独立测试程序通过等同于 CTest/CI 通过 |

## 本轮验证

用户本机：CMake/Ninja 构建 channel_test 成功，运行输出 channel checks passed。

上传副本：本环境没有 CMake/Ninja，使用 G++ C++20、-Wall -Wextra -Wpedantic 编译当前 channel.cpp 和 channel_test.cpp，无诊断，运行通过。

另用临时真实 socketpair 验证：写入含空字节的三字节消息，经现有 Poller 返回实际事件，再调用现有 Channel 的回调读取并逐字节核对，通过；Channel 析构后 socket 仍可收发。临时检查没有加入用户项目的测试目录，未声称新增 CTest。

历史证据：上轮 Poller 上传副本通过事件列表刷新、MOD 生效、DEL 不关闭 FD、析构不关闭业务 FD；Echo 通过基本、多连接、64 KiB 二进制、空半关闭和同连接多次交换。本轮没有重复整套 Echo 测试。更早强制小发送缓冲的部分写入/EAGAIN 验证属于历史实验，不等于本轮新测。

## 理解记录

已通过：学习者能解释 set_callback 保存操作而不调用，handle_event 收到实际事件后调用；能说明注册与执行分阶段、Channel 不包含具体业务逻辑。

已纠正但尚待运用：set_callback 只保存用户态处理函数；set_events 只保存用户态关注标志；真正向内核登记/更新由 Poller 的 add/modify 完成。std::move 本身是转换表达式，赋值才将回调保存到成员。

下一轮检查：EventLoop 如何从 fd 找到 Channel；谁调用回调；对象和 FD 谁拥有；为什么回调中不能立即销毁正在执行的 Channel。

此前 Poller 所有权与 EOF 的独立口述验收无新增回答，保持待验收；不据此要求重做已通过代码。

## Git 上传快照

最近提交：9c20db9 channel；此前 d00aba0 epoll_poller、af64d57 build: add library and epoll echo baseline。

上传时以下文件仍有未提交修改：CMakeLists.txt、include/aegisio/channel.h、src/channel.cpp、tests/channel_test.cpp。本轮审阅以这些工作区内容为准，未覆盖、提交或推送它们。用户本机后续状态以 git status 为准。

## 下一步

执行 [CURRENT_TASK](CURRENT_TASK.md) 和 [EventLoop 第一课](EVENTLOOP_STEP1.md)。本轮提供的文档补丁只更新文档，不包含 EventLoop 实现或 CMake 修改。
