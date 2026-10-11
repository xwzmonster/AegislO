# 当前任务：G2-03 / EventLoop 第一版收尾

更新：2026-10-11。固定集合 EventLoop 已实现，真实分发、注册身份与成功监听更新已验证；CTest 在用户本机 Debug 下 2/2 通过。教学结对：学习者写核心代码，助手检查、复验和纠正。

## 目标与当前范围

真实 socket 可读 → Poller 返回 fd/事件 → EventLoop 查找 Channel → Channel 调用回调，这条路径已跑通。

当前仍是单线程、固定注册集合：loop 前登记 Channel，运行中允许更新事件兴趣和请求退出，禁止 add/remove 及销毁正在登记的 Channel/socket。Echo 尚未接入，不能将此教学子步骤称为支持动态连接的完整 Reactor。

## 已有文件

- include/aegisio/event_loop.h 与 src/event_loop.cpp 已实现。
- tests/event_loop_test.cpp 已包含真实收发、两轮运行、登记身份、运行中移除拒绝与成功监听更新。
- CMake 已将 event_loop.cpp 编入 aegisio，已有 channel_test/event_loop_test 两个目标。
- CTest 已登记 channel_test 与 event_loop_test，两项 TIMEOUT 均为 5；Echo 示例仍使用原 Poller 流程。

接口合同保留在 [EVENTLOOP_STEP1.md](EVENTLOOP_STEP1.md)。其中基础测试代码是课程起始示例，当前实现在 tests/event_loop_test.cpp；进度以 STATUS 与本文件为准。

## 已验证与剩余项

- [x] 源码审查：valid/add/update/remove/loop/quit 按当前固定集合约定实现。
- [x] 所有权审查：EventLoop 拥有 Poller；测试作用域持有 Channel 和 socket，映射只借用指针。
- [x] 真实 socketpair 就绪事件触发分发，没有手动调用 handle_event。
- [x] 回调请求 quit 后 loop 返回；同一对象连续运行两次，计数及读取内容正确。
- [x] 回调 quit 后 remove 返回 EBUSY，且原登记保留。
- [x] 重复 add 返回 EEXIST；错误 Channel 身份更新/移除返回 EINVAL；移除后 update/remove 返回 ENOENT。
- [x] 正确 Channel 从 EPOLLOUT 更新为 EPOLLIN，真实读取成功；回调拒绝 EPOLLOUT。
- [x] 循环外移除成功且底层 socket 仍有效。
- [x] CTest 已接入，用户本机 Debug 下发现并通过两项测试；源码确认每项配置 5 秒超时，未人为触发超时。
- [ ] 当前小步：channel_test 的七处 assert 改为四组显式 if/return 检查，随后在 Debug 与 Release 下各运行两项 CTest。
- [ ] 课程收尾：运行中 add 返回 EBUSY 的补充验证；批次退出语义与理解验收。回调内成功 update、系统错误分支尚无运行证据，保持明确记录。
- [ ] 清理 loop 中无行为的 if (quit_) 空块；不添加 break，保持处理完本批后退出的约定。
- [ ] 学习者独立解释：add_executable 与 add_test 的分工、set_events 与 update 的区别、quit 的状态/唤醒限制、分发期间对象生命周期。

## 下一小步：让 Channel 测试在 Release 下仍有效

只修改 tests/channel_test.cpp：移除全部 assert 和不再使用的 <cassert>，在原位置保留以下四组检查。检查失败输出定位信息并从 main 返回 1，全部检查通过后再输出成功消息。

| 位置 | 必须满足的条件 |
| --- | --- |
| set_callback 之后 | read_calls == 0 且 write_calls == 0 |
| 第一次 handle_event(EPOLLIN) 之后 | read_calls == 1 且 write_calls == 0 |
| 第二次 handle_event(EPOLLIN \| EPOLLOUT) 之后 | read_calls == 2 且 write_calls == 1 |
| 处理完事件后 | channel.events() == (EPOLLIN \| EPOLLOUT) |

计数检查用“任意一个值不符合就失败”的逻辑，即 != 与 ||。测试预期不变；不要求实现新测试框架。临时错误预期实验已经证明 NDEBUG 会使当前 assert 漏检，实验不会写回源码。

修改后在本机执行：

```bash
cmake --build build/cmake --target channel_test event_loop_test
ctest --test-dir build/cmake --output-on-failure
cmake -S . -B build/release -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/release --target channel_test event_loop_test
ctest --test-dir build/release --output-on-failure
```

以上是修改后待运行命令；Debug 与 Release 都应实际运行两项并通过。每次关注失败信息及退出码，不把最后一条命令成功当作前面全部成功。使用 --output-on-failure，不能拼成 --output-on-failture。两个构建目录分开，保留现有 Debug 配置。

完成后发回修改后的 channel_test.cpp 和两次 CTest 输出。通过后收尾其余边界与理解验收，再进入动态注册、批次结束后的安全清理、Echo 接入和 TcpConnection/Acceptor。当前不引入线程、eventfd、定时器、协程或 io_uring。
