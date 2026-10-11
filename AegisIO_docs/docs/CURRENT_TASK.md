# 当前任务：G2-03 / EventLoop 第一版收尾

更新：2026-10-12。固定集合 EventLoop 已实现，真实分发、注册身份与成功监听更新已验证；CTest 在用户本机 Debug/Release 下均 2/2 通过，但 Channel 末项测试判断有两个运算符错误，当前小步尚未验收。教学结对：学习者写核心代码，助手检查、复验和纠正。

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
- [x] channel_test 已改为显式检查且移除 <cassert>；前三组计数判断正确，用户本机 Debug/Release 各两项 CTest 通过。
- [ ] 当前小步：修正末项误写的 == 与 ||；只有正确比较事件位组合后，才能验收这次检查转换。
- [ ] 课程收尾：运行中 add 返回 EBUSY 的补充验证；批次退出语义与理解验收。回调内成功 update、系统错误分支尚无运行证据，保持明确记录。
- [ ] 清理 loop 中无行为的 if (quit_) 空块；不添加 break，保持处理完本批后退出的约定。
- [ ] 学习者独立解释：add_executable 与 add_test 的分工、set_events 与 update 的区别、quit 的状态/唤醒限制、分发期间对象生命周期。

## 下一小步：修正 Channel 末项失败条件

只修改 tests/channel_test.cpp 的最后一个检查：

```cpp
if (channel.events() != (EPOLLIN | EPOLLOUT)) {
    std::cerr << "channel events changed unexpectedly\n";
    return 1;
}
```

失败条件是“当前关注事件不等于最初的读写组合”。组合事件标志使用按位或 |；前三组计数检查的 || 则保留，因为它组合的是两个真假条件。旧 assert 注释可删除，但保留所有调用和有效检查。

临时故障实验已经确认：现有错误检查在 events() 返回 0 时仍通过；修正后的临时检查会返回 1，正常实现仍返回 0。实验未写回源码，用户本机修正后仍需验收。

已有两个构建目录，无需重新配置：

```bash
cmake --build build/cmake --target channel_test
ctest --test-dir build/cmake --output-on-failure
cmake --build build/release --target channel_test
ctest --test-dir build/release --output-on-failure
```

以上是修正后待运行命令。两次 CTest 都应实际运行两项并通过；请提供修正片段与两次输出。理解检查：为什么计数检查保留 ||，但组合 EPOLLIN/EPOLLOUT 使用 |？

这次先解决已发现的漏检，不增加新模块。之后按上方清单收尾固定集合边界和理解验收，再进入动态连接、安全清理与 Echo 接入。
