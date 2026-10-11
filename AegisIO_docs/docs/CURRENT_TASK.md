# 当前任务：G2-03 / EventLoop 第一版收尾

更新：2026-10-11。固定集合 EventLoop 已实现，真实分发、注册身份与成功监听更新已验证。教学结对：学习者写核心代码，助手检查、复验和纠正。

## 目标与当前范围

真实 socket 可读 → Poller 返回 fd/事件 → EventLoop 查找 Channel → Channel 调用回调，这条路径已跑通。

当前仍是单线程、固定注册集合：loop 前登记 Channel，运行中允许更新事件兴趣和请求退出，禁止 add/remove 及销毁正在登记的 Channel/socket。Echo 尚未接入，不能将此教学子步骤称为支持动态连接的完整 Reactor。

## 已有文件

- include/aegisio/event_loop.h 与 src/event_loop.cpp 已实现。
- tests/event_loop_test.cpp 已包含真实收发、两轮运行、登记身份、运行中移除拒绝与成功监听更新。
- CMake 已将 event_loop.cpp 编入 aegisio，已有 channel_test/event_loop_test 两个目标。
- CTest 尚未登记；Echo 示例仍使用原 Poller 流程。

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
- [ ] 当前小步：接入 CTest，在 Debug 下发现并通过两项测试，每项超时为 5 秒。
- [ ] channel_test 使用 assert；在宣称 Release 测试有效前改为始终执行的显式检查。
- [ ] 课程收尾：运行中 add 返回 EBUSY 的补充验证；批次退出语义与理解验收。回调内成功 update、系统错误分支尚无运行证据，保持明确记录。
- [ ] 清理 loop 中无行为的 if (quit_) 空块；不添加 break，保持处理完本批后退出的约定。
- [ ] 学习者独立解释：set_events 与 update 的区别、quit 的状态/唤醒限制、分发期间对象生命周期。

## 下一小步：CTest 统一入口

仅需修改根 CMakeLists.txt：在 project 后启用 enable_testing；保留已有构建目标；为 channel_test 与 event_loop_test 添加 add_test(NAME ... COMMAND ...)；设置两个测试 TIMEOUT 为 5。

本机执行：

```bash
cmake -S . -B build/cmake -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build/cmake --target channel_test event_loop_test
ctest --test-dir build/cmake -N
ctest --test-dir build/cmake --output-on-failure
```

以上是待执行命令。预期 -N 列出恰好 2 项测试，实际运行 2/2 通过；零项测试不算通过。常规 ctest 命令不替代编译，先 build 再运行。当前助手环境缺少 CMake/CTest，本轮仅用 G++ 复验两个程序，未执行这组 CTest 命令。

完成该小步后再收尾 Release 检查有效性和剩余验收。后续任务为动态注册、批次结束后的安全清理、Echo 接入，再拆分 TcpConnection/Acceptor。当前不引入线程、eventfd、定时器、协程或 io_uring。
