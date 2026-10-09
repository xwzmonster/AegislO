# 当前任务：G2-03 / EventLoop 第一版

更新：2026-10-08。G2-01 Poller 与 G2-02 独立 Channel 代码通过；本任务尚未实现。教学结对：学习者写核心代码，助手检查和纠正。

## 目标

把等待和分发交给 EventLoop：真实 socket 可读 → Poller 返回 fd/事件 → EventLoop 找到 Channel → Channel 调用回调。

第一步只处理循环开始前注册好的 Channel 集合。运行中允许更新事件兴趣和请求退出；暂不允许新增、移除或销毁 Channel。后续补完批次生命周期后再接入 Echo 的动态连接，不能将此教学子步骤称为完整 Reactor。

## 文件

- 新建 include/aegisio/event_loop.h。
- 新建 src/event_loop.cpp。
- 新建 tests/event_loop_test.cpp。
- 在已有 CMake 中向 aegisio 添加源文件，再增加 event_loop_test 目标。
- 当前 Echo 示例保持可运行，待下一步安全接入。

接口、逐方法要求、测试程序和 CMake 命令见 [EVENTLOOP_STEP1.md](EVENTLOOP_STEP1.md)。本轮新增文档提供的是待实现设计，不是已经实现的源码。

## 验收

- [ ] valid/add/update/remove/loop/quit 按课程合同实现。
- [ ] EventLoop 只拥有 Poller，Channel 和 socket 由测试作用域持有。
- [ ] 不在回调中销毁 Channel 或关闭仍注册的 FD。
- [ ] add/remove 在 loop 运行时拒绝执行并返回 EBUSY；避免初版暗中承诺动态连接安全。
- [ ] socketpair 测试由内核就绪事件触发；测试不手动调用 handle_event。
- [ ] 回调调用 quit 后 loop 正常返回；重复 loop 的标志重置正确。
- [ ] update 只更新已经登记的同一个 Channel；失败保留 errno。
- [ ] 移除后 socket 仍打开。
- [ ] 理解验收和 Git 提交号按真实结果记录。

下一任务：允许动态连接注册，加入批次结束后的安全清理并接入 Echo；通过后拆分 TcpConnection/Acceptor。当前不引入线程、eventfd、定时器、协程或 io_uring。
