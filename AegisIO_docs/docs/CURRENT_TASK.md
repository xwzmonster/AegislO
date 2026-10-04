# 当前任务：G2-01 / EPollPoller

更新：2026-10-02。正式工程基线已经通过；本任务待学习者开始实现。工作模式：教学结对。

## 目标

把 Echo 示例中的 epoll 资源管理、ADD/MOD/DEL 和等待操作提取为 EPollPoller。完成后示例仍通过现有回显验证。

## 当前路径

- 正式项目：`/home/xxwwzz/project/AegisIO`。
- 学习实验：`/home/xxwwzz/aegisio-lab`。
- 本文档相对正式根目录：`AegisIO_docs/docs/CURRENT_TASK.md`。

两个仓库都已经存在；不重新初始化、不整体迁移文档、不覆盖已有源码。

## 本次涉及文件

1. 新建 `include/aegisio/epoll_poller.h`。
2. 新建 `src/epoll_poller.cpp`。
3. 在已有 CMake 的 aegisio 库目标中加入新源文件。
4. 修改 `examples/echo/main.cpp`，通过 Poller 登记和等待事件。
5. 根据结果更新本文档和 STATUS；必要时增加一个真实的 Poller 行为测试。

本任务的接口和实现提示见 [EPOLLPOLLER_STEP1.md](EPOLLPOLLER_STEP1.md)。当前没有提供已实现的 Poller 源文件，不应将教程中的接口草案写成已完成模块。

## 所有权与错误合同

- Poller 仅拥有 epoll 实例 FD；连接 FD 继续由 Client 内的 UniqueFd 拥有，监听 FD 仍由 main 中的 UniqueFd 拥有。
- add/modify/remove 成功返回 true；失败返回 false，保留 errno；remove 不 close 被监听的 FD。
- wait 清空输出列表，执行一次 epoll_wait，返回事件数、超时 0 或错误 -1；EINTR 交由当前调用方重试。
- 返回的 ActiveEvent 是值对象，只包含 fd 和实际事件标志；当前实现仍用 fd 查找 Client。
- 连接正常结束仍需 EOF 且待发送数据已全部交给内核；取消监听、释放连接、结束对此引用的访问。
- 保持 LT 和非阻塞收发；后续再做 Channel、EventLoop、连接管理与缓冲区，不在本轮增加它们。

## 执行顺序

1. 确认基线和本次文档修改已在用户本地保存；按 git status 选择性提交。
2. 解释 Poller 的职责，学习者写头文件和构造/valid/add。
3. 按同样方式完成 modify/remove/wait，检查所有失败分支。
4. 加入库目标、替换示例中的原始 epoll 系统调用。
5. 构建并运行基本、多连接、二进制、半关闭回显检查；再检查一次 remove 不关闭 socket、wait 不保留上次结果。
6. 学习者说明 epoll FD 与连接 FD 分别由谁关闭，MOD 为什么跟随输出队列变化。

## 验收

- [ ] epoll_poller.cpp 被编进 aegisio 库，示例链接成功。
- [ ] 示例不再直接调用 epoll_create1/epoll_ctl/epoll_wait。
- [ ] Poller 不拥有或关闭业务连接 FD。
- [ ] wait 的输出列表每次刷新，只返回本次就绪事件。
- [ ] 基本、多连接、64 KiB 二进制、半关闭回显行为保持一致。
- [ ] 能解释上述所有权和错误合同。
- [ ] 更新状态并保存本地 Git 快照（提交号以实际结果填写）。

下一候选任务：在 Poller 验收后引入 Channel / EventLoop。未完成则继续 G2-01。
