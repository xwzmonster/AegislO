# G2-04：让 EventLoop 驱动多连接 Echo

原任务编写于2026-10-12，历史起点为AegisIO(20261011-160727).zip。2026-10-15上传快照已包含本任务实现及现有回归证据；个人理解与收尾验收仍待完成，当前请读[CURRENT_TASK](CURRENT_TASK.md)与[STATUS](STATUS.md)。下文实现步骤描述原任务合同，保留教学过程，不要求重新创建已存在代码。

## 1. 本阶段结束时应得到什么

启动现有 echo_server 后，监听、接收新连接、读写与关闭都经过 EventLoop/Channel；原有二进制回显、多个连接、部分写入处理和半关闭回复保持正确。通过一组生命周期测试与一份可重复运行的 TCP 回归脚本。

本阶段保留现有 read_from_client/write_to_client，不同时拆出 TcpConnection/Acceptor，也不引入线程、eventfd、协程、io_uring 或通用任务调度器。先把事件循环真正接到已有服务上；下一阶段再按职责拆类。

预计涉及 2～3 个主要编程工作段，可连贯完成后统一发回；不是承诺必须在一个晚上一口气完成。

## 2. 历史起点：2026-10-12实现的缺口

当前 main.cpp 自己调用 Poller.wait，遍历 ActiveEvent，再按 fd 判断监听/连接分支。独立 EventLoop 已能等待并分发，但 Echo 还没有使用它。

另一个关键变化是连接销毁：Client 将持有 Channel，而 Channel 中存有正在执行的回调。如果回调中直接 clients.erase(fd)，会销毁仍在使用的 Client/Channel；同批其他事件也可能继续涉及已关闭连接。

本阶段选定的解法是分成两个时段：回调阶段记录动作；当前事件批次全部结束后再统一修改注册集合、销毁连接。

“批次”指一次 poller.wait 返回的 active_events 集合，不是一次回调。

## 3. EventLoop 的新合同

保留 running_，新增 dispatching_。二者含义不同：running_ 表示 loop() 尚未返回；dispatching_ 表示正在遍历本次 active_events 并执行事件回调。

| 阶段 | running_ | dispatching_ | add/remove |
| --- | --- | --- | --- |
| loop 外 | false | false | 允许 |
| 本批事件回调中 | true | true | 拒绝，false + EBUSY |
| 批次结束后的任务中 | true | false | 允许 |

update_channel 仍可从同一线程的回调中调用。loop() 的防递归检查仍使用 running_，不能为了允许清理就把 running_ 临时设成 false。

在 event_loop.h 增加必要的 <functional>、<vector>，以及以下接口/成员提示：

```cpp
// public
using DeferredTask = std::function<void()>;
bool defer_after_batch(DeferredTask task);

// private
bool dispatching_ = false;
std::vector<DeferredTask> deferred_tasks_;
void run_deferred_tasks();
```

这是严格限定用途的“本批结束后执行”接口：

- 先检查空 task：false，errno=EINVAL。
- 非空 task 只接受当前事件回调阶段的调用；若 !dispatching_，false，errno=EPERM。
- 接受后按入队顺序保存任务，立即返回 true；此处不执行任务。
- 仅限 Loop 所在线程，没有跨线程安全性或唤醒能力。
- 回调和延迟任务遵守当前不抛异常的约定。
- 执行延迟任务时不允许再用本接口嵌套排队，避免隐藏的跨批队列和等待问题。

这组限制是本阶段选择的接口合同，不是 C++ 或 epoll 自带规则。

### EventLoop 实现顺序

1. add_channel/remove_channel 中的 EBUSY 条件由 running_ 改成 dispatching_；其余身份、错误码、回滚规则保持。
2. 实现 defer_after_batch：验证合同，std::move 保存函数对象。
3. 实现 run_deferred_tasks：将成员 vector swap 到局部 vector，依次执行；本批每项只执行一次。
4. loop 中获得事件后设 dispatching_=true；遍历全部事件，逐个查表并调用 handle_event。
5. 遍历结束设 dispatching_=false，然后执行本批延迟任务。
6. 即使回调已经 quit，也必须先处理完本批事件和本批延迟任务，再退出外层循环。
7. 所有任务执行完后，如果 channels_ 已为空，让本次 loop 正常结束，避免对空注册集合无限等待；进入 loop 时集合为空仍沿用 ENOENT。
8. 正常结束复位 running_/dispatching_/quit_；等待失败时保留 errno 并恢复状态。EINTR 沿用重试。
9. 删除现有空的 if (quit_) 块；不要在事件 for 循环内加提前 break。

伪代码中的关键相对位置：

```text
等待获得本批事件
进入分发阶段
遍历并分发本批所有事件
离开分发阶段
执行本批延迟任务
检查退出请求/是否还存在注册项
```

这不是完整实现，错误路径按原有代码保留。

## 4. Client 的所有权与稳定地址

本阶段使用 unique_ptr 表达服务器对 Client 的唯一所有权。不要把“容器 rehash 会移动 Client 对象”当作理由：unordered_map 的 rehash 本身不使元素引用/指针失效。这里选择 unique_ptr 是为了直接构造包含不可拷贝 Channel 的 Client，并明确由连接表统一销毁它。

结构提示：

```cpp
struct Client {
    explicit Client(UniqueFd socket)
        : fd(std::move(socket)), channel(fd.get()) {}

    UniqueFd fd;
    Channel channel;
    std::string output;
    std::size_t sent = 0;
    bool is_read_EOF = false;
    bool closing = false;
};

using ClientMap = std::unordered_map<int, std::unique_ptr<Client>>;
```

增加 <memory>、<utility> 等实际使用的头文件。fd 在声明顺序上必须位于 channel 前；成员按声明顺序初始化。

创建 Client 的关键形式：

```cpp
auto client = std::make_unique<Client>(std::move(connection));
```

容器持有 Client，Client 持有 fd 与 Channel，EventLoop 只借用 Channel*。存入容器时移动 unique_ptr，不移动已经构造好的 Client。更新取对象的代码时，it->second 是 unique_ptr，Client& 对应 *it->second。

将当前全局 clients 移到 main 的作用域。让连接表、监听 fd 和监听 Channel 都比 EventLoop 活得久。例如完成监听 socket 创建后，依次声明：

```cpp
ClientMap clients;
Channel listener_channel(listener.get());
bool fatal_error = false;
EventLoop loop;
```

listener 在这些对象之前已经存在。作用域退出时 EventLoop 先销毁，再销毁其借用的对象；即使发生致命清理错误，也不会让仍在运行的 Loop 使用已释放的 Channel。

## 5. 把现有 Echo 接上回调

### 监听回调

将现有 fd == listener.get() 内的 accept 循环搬到 listener_channel 的回调中。监听 Channel 关注 EPOLLIN，并在进入 loop 前登记。

每个成功 accept 的连接按以下顺序处理：

1. 用 UniqueFd 接管新 fd，设置非阻塞。
2. 创建持有 Channel 的 Client，初始化关注事件为 EPOLLIN。
3. 为该 Client.channel 设置读写回调，按值捕获该连接的 fd；clients/loop/fatal_error 只引用 main 中长寿命对象。
4. 把 Client 的 unique_ptr 放入 clients。
5. 通过 defer_after_batch 排队，在批次结束时调用 add_channel。

不要在 accept 循环里把局部的 client、connection 或迭代器按引用捕获进长期回调。捕获 fd 的形式可用 [&, client_fd]，确保 client_fd 是按值保存。

排队失败：新连接尚未登记，可清理该未登记 Client，然后记录致命错误并 quit。批次末 add 失败：打印错误，清理尚未成功登记的 Client；不要留下无监听的孤立连接。正常的 add 失败回滚仍由现有 EventLoop 实现负责。

### 连接回调

按捕获的 fd 查找 clients；未找到或 closing==true，立即返回。找到正常连接后，保留你已有的处理顺序：

- EPOLLERR 进入关闭请求。
- 可读/挂断事件调用 read_from_client。
- 可写事件调用 write_to_client。
- EOF 且 output 已全部发送才进入正常关闭。
- 重算 wanted_events，调用 channel.set_events，再调用 loop.update_channel。
- read/write/update 致命失败统一请求关闭。

read_from_client、write_to_client 的部分收发、EINTR、EAGAIN、EOF 与 sent 逻辑继续使用，不重新发明一套收发函数。SIGPIPE 的原有处理也保留。

is_read_EOF 表示不再收到新输入，仍可能有回复要发送；closing 表示已经决定释放连接、停止其后续业务处理。两者不能混为一个状态。

## 6. 统一关闭入口

建议增加一个普通辅助函数，不需要新建类：

```cpp
void request_close(EventLoop& loop, ClientMap& clients,
                   int fd, bool& fatal_error);
```

行为要求：

1. 查找连接；不存在或已经 closing，直接返回。
2. 立刻标记 closing=true，防止同批后续事件继续读写，也防止重复排队。
3. 排队一个批次末任务，按值捕获 fd，并引用长寿命的 loop/clients/fatal_error。
4. 任务执行时重新查表，先 remove_channel，成功后才 clients.erase(fd)。
5. erase 销毁 Client，进而销毁 Channel 并由 UniqueFd 关闭 socket；Poller 不直接 close 业务 fd。
6. remove 失败不能继续 erase。设置 fatal_error，调用 quit，保留对象到 Loop 完全停止后；利用上面的作用域销毁顺序安全退出，最终 main 返回非零。
7. 排队失败也记录 fatal_error 并 quit，不在当前回调中强行销毁已登记对象。

对同一条连接的重复关闭请求只安排一次清理。所有正常关闭和读写错误都走这个入口。

为什么整批结束才关闭 fd：本批仍保存旧的 fd 事件；如果立即关闭并接收新连接，编号可能复用，旧事件可能被错认成新连接。当前方案在本批内保留已登记连接和 fd，回调根据 closing 跳过业务处理，到整批结束后才销毁。这个论证依赖“所有已登记连接都遵守关闭入口”，不授权其他代码在回调中直接 close/delete/erase。

## 7. main 最后保留什么

main 保留监听 socket 配置、容器、两个种类的回调设置、监听 Channel 登记，最后调用一次 loop.loop()。删除 main 中旧的 Poller.wait 和 ActiveEvent 分发循环。

Loop 返回后检查它的返回值和 fatal_error。这里仍是单线程服务器，没有新增工作线程或跨线程任务。

本阶段独立 Channel 测试可手动调用 handle_event；真实 socket 与 Echo 的集成路径必须经内核事件和 EventLoop 自动分发。

## 8. 集中验收：两种生命周期场景 + Echo 回归

新建一个 tests/event_loop_lifecycle_test.cpp，新增一个 CMake/CTest 目标 event_loop_lifecycle_test，TIMEOUT 5。不用为每个场景再新建可执行程序。

### 场景 A：回调后更换注册集合

使用 A、B 两组非阻塞 socketpair。开始只登记 A，先往 A、B 的发送端各写入一个字节。

- A 回调中直接 add B、remove A 均应失败且 errno=EBUSY；它们不能破坏现有登记。
- A 回调排队任务：回调返回后 remove A，再 add B。检查任务没有在 A 回调内部执行。
- A 不 quit；下一轮 B 必须收到之前已写入的字节，证明运行期间登记真实生效。
- B 回调排队 remove B，再 quit。loop 返回后确认 B 的清理已执行；最后一个登记被移除后不能挂住。
- 回调次数 A=1、B=1；成功 remove 后对应 socket 仍打开，由测试作用域 UniqueFd 持有。

这个场景将之前尚未运行验证的回调内 add 拒绝，与新的批次末 add/remove 成功放在同一个有业务意义的测试中。

### 场景 B：本批互相关闭与延迟销毁

创建两个持有 Channel 的测试连接，均登记 EPOLLIN，并在进入 loop 前使两者可读。当前 Poller 一次最多返回 64 项，这里只有两个就绪项。

两个回调采用对称逻辑，不假定 epoll 返回 A 还是 B 在先。先执行的回调处理自己的事件，将两个连接都标记 closing，排队批次末移除并销毁两个连接，然后 quit。另一个回调检查 closing 并跳过读写。

检查本批两个回调均到达，只有一个执行实际业务，另一个被 closing 跳过；销毁发生在两个回调都返回之后；清理只执行一次，loop 正常退出。用计数/轨迹检查时序，不只检查没有崩溃，也不依赖 sleep 猜顺序。

这同时覆盖当前回调自身销毁风险、同批其他连接失效，以及 quit 仍完成本批和清理的约定。

### 原有测试

channel_test 与 event_loop_test 保留。原 event_loop_test 在事件回调中 remove 仍应得到 EBUSY，不需要删除这条检查。重复登记、对象身份、成功 update 等原验证继续有效。

### TCP 回归

本补丁提供 tests/echo_integration.py。它针对已经启动的 127.0.0.1:19090 Echo 校验：二进制与同连接多次交换、64 KiB 分段发送、空闲连接不阻塞另一连接、带回复/空半关闭、100 次重连后服务仍可用。

历史上脚本先对旧Poller Echo通过；2026-10-15同字节快照的EventLoop Echo已通过上一轮复验，具体来源见STATUS的E-RETEST。源码未变且证据有效时无需为文档同步重跑；后续有相关代码改动再运行对应回归。64 KiB 校验没有保证强制触发部分 write/EAGAIN，不据此宣称所有压力与资源限制场景已通过。脚本有超时和逐字节比较，失败返回非零，不依赖 Python assert。

## 9. 本阶段统一运行命令

完成代码与第三个 CTest 目标后：

```bash
cmake -S . -B build/cmake -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build/cmake
ctest --test-dir build/cmake --output-on-failure

cmake -S . -B build/release -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/release
ctest --test-dir build/release --output-on-failure
```

当前CMake已登记3项，上传包含本机两个配置各3/3的历史日志；以上命令用于需要重新验证的本机运行，不代表本轮文档审核实际执行了CTest。生命周期测试还增加了“未调用quit而移除最后Channel后正常退出”的场景。

终端 A：

```bash
./build/cmake/echo_server
```

终端 B：

```bash
python3 tests/echo_integration.py
```

预期打印五组 PASS 和 echo integration checks passed。测试结束后在终端 A 停止自己启动的服务，避免下次监听端口被占用。

## 10. 一次提交什么来复核

当前已有EventLoop、Echo、生命周期测试与CMake及相关快照证据；后续代码有变化时再发最新差异和相关验证输出，未变化的已有成果不重写。中间遇到具体编译错误或不理解的设计可以随时问，但不需要每写完一个 if 就等待许可。

结合自己的最终代码说明三件事：一个新连接怎样登记；一条消息怎样到达回调；一个连接怎样从 closing 走到 fd 真正关闭。理解问题和功能验收合在这次交付中，不另拆多轮问答。

设计依据：当前 ARCHITECTURE/DECISIONS 的批次存活与延迟清理原则；Linux epoll(7) 对缓存事件和动态关闭的说明： https://man.archlinux.org/man/epoll.7 。这里的两阶段接口是本项目的教学实现选择，并非唯一正确的 Reactor 设计。
