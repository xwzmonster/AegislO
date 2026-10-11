# 当前进度：事实入口

更新时间：2026-10-11（Asia/Singapore）。依据 AegisIO(9).zip、用户本机输出、对话中的解释与上传副本复验。未直接访问或修改用户 WSL。

## 当前定位

- 正式仓库：/home/xxwwzz/project/AegisIO。
- 学习仓库：/home/xxwwzz/aegisio-lab，保持独立。
- 文档目录：AegisIO_docs/docs/。
- 已通过代码阶段：G2-01 EPollPoller；G2-02 独立 Channel。
- 当前 G2-03：固定注册集合的单线程 EventLoop 已实现；真实 socket 自动分发、两轮运行、登记身份检查、成功监听更新已通过。CTest 接入与理解验收待收尾，不宣称整个阶段全部完成。
- Echo 尚未接入 Channel/EventLoop；TcpConnection、ObserveKV 尚未实现。
- 11 月范围沿用 ROADMAP，按验收推进，不按日历跳课。

## 文件和目标

| 文件或目标 | 当前事实 |
| --- | --- |
| aegisio | STATIC 库，包含 unique_fd.cpp、io_utils.cpp、epoll_poller.cpp、channel.cpp、event_loop.cpp |
| echo_server | 已使用 EPollPoller；accept、连接集合、读写与关闭仍在 examples/echo/main.cpp |
| channel_test | 验证空回调、注册不执行、实际事件分发与兴趣保持；使用 assert，当前复验未定义 NDEBUG |
| event_loop_test | 真实 socketpair 自动分发；两轮运行；EBUSY/EEXIST/EINVAL/ENOENT；EPOLLOUT 改为 EPOLLIN；移除后 fd 有效 |
| EventLoop | 拥有 Poller，借用 Channel*；运行中允许 update/quit，拒绝 add/remove；单线程、固定注册集合 |
| Channel | 借用 int fd，保存事件兴趣及 std::function 回调，不关闭 fd |
| EPollPoller | 独占 epoll 实例；add/modify/remove/wait；不拥有连接 fd |
| CTest / CI | 尚未配置，不能将独立测试程序通过等同于 CTest/CI 通过 |

## 本轮验证

用户本机：CMake/Ninja 构建 event_loop_test 成功；timeout 5s ./build/cmake/event_loop_test 输出 event loop checks passed，紧接着 echo $? 为 0。

上传副本：文件执行环境恢复，可以读取 AegisIO(9).zip。本环境有 G++，没有 CMake、Ninja 或 CTest。使用 G++ C++20、-Wall -Wextra -Wpedantic、-g，分别编译当前库源文件与 channel_test.cpp / event_loop_test.cpp；两次编译无诊断。各用 timeout 5s 运行，输出分别为 channel checks passed / event loop checks passed，退出码均为 0。没有使用压缩包中的旧构建产物。

本轮确认：

1. 初始登记 EPOLLOUT，在 loop 之前 set_events(EPOLLIN) 并成功调用 update_channel(channel)；回调将 EPOLLOUT 或 EPOLLERR 判为失败；两轮读取 X 均通过。
2. 重复 add 返回 EEXIST；相同 fd 的另一个 Channel 更新/移除返回 EINVAL；非法操作后原 Channel 仍能完成两轮运行。
3. 回调 quit 后、loop 尚未返回时，remove 返回 EBUSY；两轮结束后正常 remove 成功，之后 update/remove 返回 ENOENT。
4. 移除后 fcntl(F_GETFD) 成功，说明 socket 仍打开。

代码审查可见但本轮没有对应运行验证：运行中 add 拒绝、回调内成功 update、多个事件的批次退出顺序、EINTR 重试及等待错误恢复。loop 中仍有一个无行为的 if (quit_) 空块，可在收尾时删除。

本轮未运行 CMake/CTest、Release/NDEBUG、Sanitizer、TCP Echo 回归或 CI。下一步由学习者接入 CTest 并在本机提供输出；当前只能记为待实现/待运行。

历史证据：此前 Poller 副本检查过事件列表刷新、MOD 生效、DEL 不关闭 fd、析构不关闭业务 fd；Echo 曾通过基本、多连接、64 KiB 二进制、空半关闭和同连接多次交换。更早强制小发送缓冲的部分写入/EAGAIN 验证属于历史实验，不等于本轮新测。

## 理解记录

已通过：学习者能解释 set_callback 保存操作而不调用；output 保存完整字符串，sent 保存已发送数量；find(fd) 成功只证明映射记录存在，不证明 Channel 对象仍存活。

已纠正、继续验收：EventLoop 发起 handle_event 调用，Channel 成员函数再调用回调；quit() 后 quit_ 为 true，但 running_ 在真正退出前仍为 true，失败的 remove 不会自动排队重试；set_events 只改用户态字段，update_channel 才提交内核修改。本轮代码已正确运用监听更新，但尚无新增独立口述回答。

仍待解释：当前 quit 为什么不能唤醒其他线程中的等待；事件分发中为何不能立即销毁 Channel；成功更新场景中两次调用各改变什么。理解与代码测试分开记录，不据此要求重做已通过代码。

## Git 上传快照

HEAD：0c02540 Supplementary testing；此前 d74301b Supplementary testing、6b2b421 Channel and EventLoop。

上传副本初次 git status --short 仅显示 tests/event_loop_test.cpp 有未提交修改。本轮按工作区版本复验，未修改、提交或推送源码。助手随后只更新 README、AGENTS 基线及 STATUS/CURRENT_TASK，并提供文档补丁；用户 WSL 后续状态仍以本机 git status 为准。

## 下一步

按 [CURRENT_TASK](CURRENT_TASK.md) 接入 CTest：登记 channel_test 和 event_loop_test，并设置单项 5 秒超时；使用 Debug 构建确认恰好发现并通过两项测试。接入后再处理 channel_test 的 Release 检查有效性及课程要求的剩余验收，再进入动态连接与安全清理。
