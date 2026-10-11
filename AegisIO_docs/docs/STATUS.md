# 当前进度：事实入口

更新时间：2026-10-12（Asia/Singapore）。依据 AegisIO(20261011-160017).zip、用户本机输出、对话中的解释与上传副本复验。未直接访问或修改用户 WSL。

## 当前定位

- 正式仓库：/home/xxwwzz/project/AegisIO。
- 学习仓库：/home/xxwwzz/aegisio-lab，保持独立。
- 文档目录：AegisIO_docs/docs/。
- 已通过代码阶段：G2-01 EPollPoller；G2-02 独立 Channel。
- 当前 G2-03：固定注册集合的单线程 EventLoop 已实现；真实 socket 自动分发、两轮运行、登记身份检查、成功监听更新已通过。CTest 已接入，用户本机 Debug/Release 均 2/2 通过；但 channel_test 末项显式检查含两个运算符错误，当前小步尚未验收，不宣称整个阶段全部完成。
- Echo 尚未接入 Channel/EventLoop；TcpConnection、ObserveKV 尚未实现。
- 11 月范围沿用 ROADMAP，按验收推进，不按日历跳课。

## 文件和目标

| 文件或目标 | 当前事实 |
| --- | --- |
| aegisio | STATIC 库，包含 unique_fd.cpp、io_utils.cpp、epoll_poller.cpp、channel.cpp、event_loop.cpp |
| echo_server | 已使用 EPollPoller；accept、连接集合、读写与关闭仍在 examples/echo/main.cpp |
| channel_test | 已移除 <cassert>，前三组显式计数检查正确；末项误用 == 与逻辑或，不能正确验证事件兴趣保持；旧 assert 仅保留为注释 |
| event_loop_test | 真实 socketpair 自动分发；两轮运行；EBUSY/EEXIST/EINVAL/ENOENT；EPOLLOUT 改为 EPOLLIN；移除后 fd 有效 |
| EventLoop | 拥有 Poller，借用 Channel*；运行中允许 update/quit，拒绝 add/remove；单线程、固定注册集合 |
| Channel | 借用 int fd，保存事件兴趣及 std::function 回调，不关闭 fd |
| EPollPoller | 独占 epoll 实例；add/modify/remove/wait；不拥有连接 fd |
| CTest | 已配置 enable_testing、两个 add_test、每项 TIMEOUT 5；用户本机 Debug/Release 均 2/2 通过，但末项测试判断待修正 |
| CI | 尚未配置或运行，不能将本地 CTest 通过等同于远程 CI 通过 |

## 本轮验证：显式检查发现漏检

用户本机：Debug 与 Release 构建均成功，两个目录的 CTest 均实际运行两项、全部 Passed，紧接着 echo $? 均为 0。Release 使用 GNU 11.4.0。此次 --output-on-failure 拼写正确。

源码审查：channel_test 的三组计数分别为 (0,0)、(1,0)、(2,1)，均正确；末项实际为 `if(channel.events() == (EPOLLIN || EPOLLOUT))`，失败条件应使用 `!=`，事件位组合应使用 `|`。在当前 Linux 头文件中 EPOLLIN=1、EPOLLOUT=4，按位或为 5，逻辑或为 true（参与比较时为 1）。原条件在 events() 返回错误的 0 或 4 时也不会报错，因此本步尚未通过。

助手用仓库之外的临时文件复验，未改用户项目源码。G++ C++20、-O2 -DNDEBUG、-Wall -Wextra -Wpedantic，四次编译均无诊断：

| 测试版本 | Channel 实现 | 实际结果 |
| --- | --- | --- |
| 上传的测试 | 正常实现 | channel checks passed，退出 0 |
| 上传的测试 | 临时令 events() 错误返回 0 | 仍显示 passed，退出 0，确认漏检 |
| 临时修正末项为 != 与按位或 | 正常实现 | passed，退出 0 |
| 临时修正末项为 != 与按位或 | 临时令 events() 错误返回 0 | 输出 channel events changed unexpectedly，退出 1 |

临时故障与修正均未写回 src/channel.cpp 或 tests/channel_test.cpp。环境仍无 CMake/CTest，本轮没有独立执行 CTest，也未重跑未改动的 event_loop_test。用户本机两组通过记录有效，但测试程序返回成功不等于所有判断都写对。

下一步只需学习者修正末项两个运算符，保留前三组正确逻辑和原调用顺序，重新构建 channel_test 后，在现有 Debug/Release 目录各运行 CTest。

## 历史验证：CTest 接入（上一轮）

用户本机：Debug 配置与两项目标构建成功；ctest --test-dir build/cmake -N 列出 channel_test、event_loop_test，Total Tests: 2；随后实际运行两项均 Passed，100% tests passed, 0 tests failed out of 2，紧接着 echo $? 为 0。

用户实际运行命令把 --output-on-failure 拼成 --output-on-failture。输出仍证明该次两项测试实际通过，但错误拼写不能保证失败详情开关生效。已纠正，后续使用 --output-on-failure；无需为这个拼写问题否定已通过结果。

上传副本：审查确认根 CMake 在 project 后调用 enable_testing，两个 add_test 的 NAME/COMMAND 均正确，TIMEOUT 对两项均设置为 5。本环境仍没有 CMake、Ninja 或 CTest，未独立执行 CTest；没有人为让测试卡住验证 5 秒终止，只确认配置存在。

channel.cpp、event_loop.cpp、channel_test.cpp、event_loop_test.cpp 与上一份逐字节相同，因此沿用上一轮 G++ 实测结果，本轮没有重复相同测试。CMake 文件头的 add_executable/add_test 注释内容正确；学习者尚未独立回答理解问题，不仅凭注释勾选理解通过。

## 历史验证：针对旧 assert 的 NDEBUG 实验

只在仓库之外的临时副本中将 assert(read_calls == 0) 改成 assert(read_calls == 99)，故意制造错误预期，原始源码未改。使用 G++ C++20、-Wall -Wextra -Wpedantic：

- -O0 -g、不定义 NDEBUG：编译无诊断；运行触发断言失败，进程收到 SIGABRT（Python subprocess 返回 -6）。
- -O2 -DNDEBUG：编译无诊断；仍输出 channel checks passed，退出码 0。

这证明断言被关闭后，错误的测试条件也可能漏检，不表示正常业务代码已有错误，更不表示项目 Release 测试已验收。当时安排将七处 assert 替换为四组显式失败检查；本轮审查发现其中末项转换错误，详见本轮验证。

## 前轮已验证的行为

AegisIO(9).zip 上传副本使用 G++ C++20、-Wall -Wextra -Wpedantic、-g 重新编译两个测试，均无诊断；timeout 5s 运行均通过、退出码 0。包含：真实 socketpair 分发、两轮读取 X、EPOLLOUT 更新为 EPOLLIN、回调拒绝 EPOLLOUT、重复 add 的 EEXIST、错误 Channel 身份的 EINVAL、quit 后运行中 remove 的 EBUSY、循环外 remove 成功、移除后 update/remove 的 ENOENT、fd 仍打开。

仍只有源码审查、没有对应运行验证：运行中 add 拒绝、回调内成功 update、多个事件的批次退出顺序、EINTR 重试及等待错误恢复。loop 中仍有一个无行为的 if (quit_) 空块，可在收尾时删除。

该历史轮次尚未运行真实项目的 Release CTest；本轮用户已提供 Release 输出。助手本轮仍未运行 CMake/CTest、Sanitizer、TCP Echo 回归或 CI。此前 Poller/Echo 的历史验证继续保留为历史证据，不计为本轮新测。

## 理解记录

已通过：学习者能解释 set_callback 保存操作而不调用；output 保存完整字符串，sent 保存已发送数量；find(fd) 成功只证明映射记录存在，不证明 Channel 对象仍存活。

已纠正、继续验收：EventLoop 发起 handle_event 调用，Channel 成员函数再调用回调；quit() 后 quit_ 为 true，但 running_ 在真正退出前仍为 true，失败的 remove 不会自动排队重试；set_events 只改用户态字段，update_channel 才提交内核修改。本轮代码已正确运用监听更新，但尚无新增独立口述回答。

本轮新发现的理解点：按位或 | 与逻辑或 || 的用途，以及 assert 的成功条件转换为 if 失败条件时需要取反。

仍待解释：已有 add_executable 为什么还需要 add_test；当前 quit 为什么不能唤醒其他线程中的等待；事件分发中为何不能立即销毁 Channel；成功更新场景中两次调用各改变什么。理解与代码测试分开记录，不据此要求重做已通过代码。

## Git 上传快照

HEAD：93ef8ef Supplementary testing；此前 131a6ac Supplementary testing、0c02540 Supplementary testing。

上传副本初次 git status --short 仅显示已跟踪的 AegisIO-ctest-progress-2026-10-11.patch 被删除。保留该删除，未提交或推送。助手本轮只更新四份进度文档并生成针对本次上传内容的增量文档补丁，未将临时测试修正写回源码。

## 下一步

按 [CURRENT_TASK](CURRENT_TASK.md) 修正 channel_test.cpp 末项判断，在现有 Debug/Release 目录重新构建 channel_test 并运行两项 CTest。通过后才收尾固定集合边界和理解验收，再进入动态连接与安全清理。
