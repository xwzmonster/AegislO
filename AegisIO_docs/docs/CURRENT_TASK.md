# 当前任务：G2-04 / EventLoop 驱动多连接 Echo

更新：2026-10-12。此前 Channel 显式检查已修正，用户本机 Debug/Release 各 2/2 通过，上传副本 -DNDEBUG 复验通过。以 G2-03 已验证实现作为基线；理解与尚未验证的边界不虚构勾选。

用户要求加大任务粒度：按完整功能集中讲解、实现、运行和审查，不再逐个 if/错误码拆交付。

## 交付目标

启动 echo_server 后，由 EventLoop 驱动 accept、连接读写和关闭；保留二进制、多连接、半关闭回复；使用批次末操作避免销毁执行中的 Channel 或误用同批旧 fd 事件。

完整设计、接口提示、实现顺序与验收步骤见 [EVENTLOOP_ECHO_STEP2](EVENTLOOP_ECHO_STEP2.md)。该文档是待实现合同，当前源码尚未包含这项改造。

## 集中修改范围

| 文件 | 本阶段工作 |
| --- | --- |
| include/aegisio/event_loop.h | dispatching_、defer_after_batch 接口和延迟任务容器 |
| src/event_loop.cpp | 事件分发/批次末任务两阶段，安全阶段增删监听，quit 后仍完成本批清理 |
| examples/echo/main.cpp | Client 持有 Channel，连接表唯一持有 Client，closing + 统一延迟关闭，main 交给 loop |
| tests/event_loop_lifecycle_test.cpp | 新增一个测试程序，覆盖运行中更换注册集合和同批关闭/销毁顺序 |
| CMakeLists.txt | 登记新的生命周期测试并设置 5 秒超时 |
| tests/echo_integration.py | 已提供并在旧 Echo 上验证；重构后重新运行 |

read_from_client/write_to_client、现有两个测试及其有效检查保留。暂不同时拆 TcpConnection/Acceptor，不引入并发。

## 验收清单

- [ ] running_ 与 dispatching_ 分工正确；回调内直接 add/remove 仍 EBUSY，批次末任务内允许。
- [ ] defer_after_batch 按文档合同保存并执行，quit 不跳过当批任务。
- [ ] Client/Channel/fd 在整个事件批次内保持存活；closing 阻止后续业务和重复清理。
- [ ] remove 成功后再销毁；失败保留对象、记录错误并安全结束。
- [ ] listener 与连接都经 Channel 回调，main 无旧 Poller.wait 分发循环。
- [ ] 两种生命周期场景通过；原有两个测试继续通过；Debug/Release 各实际运行 3 项。
- [ ] 新 EventLoop Echo 通过已提供 TCP 回归脚本。
- [ ] 学习者结合代码解释新连接登记、消息分发、关闭释放三个路径。

本轮仅完成任务设计、进度更新和回归工具，以上新功能均待实现。完成整个功能块后统一发回；具体卡点可随时单独询问。
