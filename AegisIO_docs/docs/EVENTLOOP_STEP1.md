# EventLoop 第一课：把 Poller 和 Channel 接起来

> 历史课件：G2-03固定注册集合的教学阶段。当前G2-04已演进为按dispatching阶段限制增删，见[ARCHITECTURE](ARCHITECTURE.md)和[CURRENT_TASK](CURRENT_TASK.md)。不要把本文旧running限制覆盖回当前源码；完整课件保留用于理解演进。

G2-03，2026-10-08。代码写在已有 /home/xxwwzz/project/AegisIO。以下是接口和练习，核心 event_loop.cpp 由学习者完成。

## 一、先纠正“注册”的歧义

| 调用 | 实际作用 |
| --- | --- |
| channel.set_callback(fn) | 把将来要调用的函数保存到用户态对象 |
| channel.set_events(EPOLLIN) | 在用户态保存关注标志 |
| poller.add(fd, flags) / modify | 用 epoll_ctl 登记或修改内核监听 |
| poller.wait(active, -1) | 等待内核返回就绪 FD 与实际事件 |
| channel.handle_event(flags) | 当前线程同步调用保存的函数 |

Channel 不会自己醒来；内核不会调用 C++ lambda。EventLoop 是串起等待和调用的执行者。

## 二、第一版的范围与所有权

EventLoop 内部保存 EPollPoller，以及 fd → Channel* 的查找表。这个指针是借用：保存 &channel 不转移所有权，也不会延长对象生命。

测试用作用域内的 UniqueFd 管 socket，Channel 借用它，EventLoop 借用 Channel。注册后两者必须存活；先停止循环并移除注册，再离开作用域。

第一版用固定注册集合：add/remove 只能在 loop 外调用，运行时返回 false 并设置 errno=EBUSY；update 和 quit 可以从当前回调调用。所有调用在同一线程；quit 仅设置标志，不具有跨线程唤醒能力。回调不抛异常、不替换正在执行的回调、不销毁 Channel/FD，也不递归调用 loop。

此边界是教学阶段的明确限制。动态 accept 和连接关闭需要下一步增加批次生命周期/延迟清理，之后再移除限制并接入 Echo。

## 三、头文件

创建 include/aegisio/event_loop.h：

```cpp
#ifndef AEGISIO_EVENT_LOOP_H
#define AEGISIO_EVENT_LOOP_H

#include "aegisio/channel.h"
#include "aegisio/epoll_poller.h"
#include <unordered_map>

class EventLoop {
public:
    EventLoop() = default;
    EventLoop(const EventLoop&) = delete;
    EventLoop& operator=(const EventLoop&) = delete;

    bool valid() const noexcept;
    bool add_channel(Channel& channel);
    bool update_channel(Channel& channel);
    bool remove_channel(Channel& channel);

    bool loop();
    void quit() noexcept;

private:
    EPollPoller poller_;
    std::unordered_map<int, Channel*> channels_;
    bool running_ = false;
    bool quit_ = false;
};

#endif
```

## 四、逐个实现

创建 src/event_loop.cpp，包含自己的头文件、<cerrno>、<vector>。

1. valid：返回 poller_.valid()。
2. add_channel：若 running_，errno=EBUSY，返回 false；FD 为负则 EBADF；表中已有此 FD 则 EEXIST。用 emplace 先保存 &channel，再调用 poller_.add(channel.fd(), channel.events())；底层失败则保存 errno、撤销刚插入的项、恢复 errno 并返回 false。这样映射分配失败不会留下已注册但无映射的监听。成功返回 true。
3. update_channel：表中没有 FD 则 ENOENT；表中指针不是 &channel 则 EINVAL。校验后调用 poller_.modify 并返回结果。仅修改 Channel::events_ 不等于成功更新内核；失败由调用方处理，当前测试直接失败退出。
4. remove_channel：运行中返回 EBUSY；按 update 的方式校验身份。先 poller_.remove，成功后才 erase 映射；失败保留映射和 errno。不要 close 或 delete。
5. quit：只设置 quit_=true。
6. loop：已在运行则 EBUSY；没有注册 Channel 则 ENOENT；无效 Poller 则 EBADF。通过检查后设 running_=true、quit_=false，创建 active 列表。while(!quit_) 调用 wait(active,-1)。EINTR 回到循环重试；其他错误要将 running_ 恢复 false，并返回 false。成功后逐项查找 channels_，存在则 handle_event(event.events)。处理完本批次再检查 quit_。退出时 running_=false，返回 true。

查找/分发的核心片段如下，周围控制流由你完成：

```cpp
auto it = channels_.find(event.fd);
if (it != channels_.end()) {
    Channel* channel = it->second;
    channel->handle_event(event.events);
}
```

用 find，不用 channels_[event.fd]：后者在键不存在时可能插入一个空指针。

loop 是同步执行的：调用它的线程等待事件，也在同一线程执行回调；没有自动创建工作线程。

## 五、用真实事件验证

创建 tests/event_loop_test.cpp。这里发送一个字节，验证完整分发路径；它不是二进制吞吐或 TCP 半包测试，原 Echo 测试仍保留。

```cpp
#include "aegisio/event_loop.h"
#include "aegisio/unique_fd.h"

#include <cerrno>
#include <cstdio>
#include <fcntl.h>
#include <iostream>
#include <sys/socket.h>
#include <unistd.h>

int main()
{
    int fds[2];
    if (::socketpair(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK, 0, fds) == -1) {
        std::perror("socketpair");
        return 1;
    }
    UniqueFd receiver(fds[0]);
    UniqueFd sender(fds[1]);
    Channel channel(receiver.get());
    EventLoop loop;
    if (!loop.valid()) {
        std::perror("EventLoop");
        return 1;
    }

    int calls = 0;
    bool callback_failed = false;
    channel.set_events(EPOLLIN);
    channel.set_callback([&](std::uint32_t events) {
        if (events & EPOLLERR) {
            callback_failed = true;
            loop.quit();
            return;
        }
        if (!(events & (EPOLLIN | EPOLLHUP))) {
            return;
        }
        char byte = '\0';
        ssize_t n;
        do {
            n = ::read(receiver.get(), &byte, 1);
        } while (n == -1 && errno == EINTR);
        if (n == -1 && (errno == EAGAIN || errno == EWOULDBLOCK)) {
            return;
        }
        if (n != 1 || byte != 'X') {
            callback_failed = true;
        } else {
            ++calls;
        }
        loop.quit();
    });

    if (!loop.add_channel(channel)) {
        std::perror("add_channel");
        return 1;
    }
    // 数据先写入缓冲区，随后 loop 仍能获得就绪通知。
    // 连续运行两轮，也检查 loop 开始时是否重置退出标志。
    for (int round = 0; round < 2; ++round) {
        ssize_t n;
        do {
            n = ::write(sender.get(), "X", 1);
        } while (n == -1 && errno == EINTR);
        if (n != 1) {
            std::cerr << "test write failed\n";
            return 1;
        }
        if (!loop.loop()) {
            std::perror("loop");
            return 1;
        }
        if (callback_failed || calls != round + 1) {
            std::cerr << "callback check failed\n";
            return 1;
        }
    }
    if (!loop.remove_channel(channel)) {
        std::perror("remove_channel");
        return 1;
    }
    if (::fcntl(receiver.get(), F_GETFD) == -1) {
        std::perror("socket unexpectedly closed");
        return 1;
    }
    std::cout << "event loop checks passed\n";
}
```

测试程序不手动调用 handle_event；两个 loop 调用都必须通过真实 epoll 返回事件触发回调。单字节 write 失败直接判为测试失败，未使用可能在 Release 下被移除的 assert 包装有副作用的系统调用。

## 六、CMake 与运行

在原 add_library(aegisio STATIC ...) 中追加 src/event_loop.cpp。再增加：

```cmake
add_executable(event_loop_test tests/event_loop_test.cpp)
target_link_libraries(event_loop_test PRIVATE aegisio)
target_compile_options(event_loop_test PRIVATE -Wall -Wextra -Wpedantic)
```

执行：

```bash
cd ~/project/AegisIO
cmake --build build/cmake --target event_loop_test channel_test
./build/cmake/channel_test
timeout 5s ./build/cmake/event_loop_test
```

预期：分别输出 channel checks passed 与 event loop checks passed。timeout 是测试外部的防卡住措施；若退出码是 124，检查事件注册、回调、quit 和循环控制；这不是通过。本任务未要求宣称 CTest 已配置。

## 七、补充验证与解释

基础流程通过后再检查：重复 add 被拒绝；用相同 FD 的另一个 Channel 更新被拒绝；移除未知项被拒绝；在回调里 add/remove 被 EBUSY 拒绝。update 需要单独验证事件兴趣改变后，真实监听行为跟着改变。

能解释：

1. 为什么测试里不再手动调用 handle_event？
2. Channel* 表保存的是对象地址还是所有权？
3. quit 为何能从回调退出当前循环，却不能保证唤醒另一个线程的等待？
4. 为什么在回调里销毁当前 Channel 会引出生命周期问题？

发回 event_loop.h、event_loop.cpp、event_loop_test.cpp、CMake 变更和输出。验收后下一步处理动态连接和延迟清理，再将 Echo 的外层循环搬入 EventLoop。

参考：[epoll_ctl](https://man7.org/linux/man-pages/man2/epoll_ctl.2.html)、[epoll_wait](https://man7.org/linux/man-pages/man2/epoll_wait.2.html)。
