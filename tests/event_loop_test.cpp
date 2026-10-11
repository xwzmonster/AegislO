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
    channel.set_events(EPOLLOUT);
    channel.set_callback([&](std::uint32_t events) {
        if (events & (EPOLLERR | EPOLLOUT)) {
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

        errno = 0;
        const bool removed = loop.remove_channel(channel);
        int removed_errno = errno;

        if(removed || removed_errno != EBUSY) {
            callback_failed = true;
        }
    });

    if (!loop.add_channel(channel)) {
        std::perror("add_channel");
        return 1;
    }
    // test1: 重复注册同一个 Channel
    errno = 0;
    const bool added_again = loop.add_channel(channel);
    const int add_errno = errno;
    if(added_again || add_errno != EEXIST) {
        std::cerr << "duplicate add should fail with EEXIST\n";
        return 1;
    }

    // test2: 创建另一个 Channel：fd 相同, 但对象地址不同
    Channel another_channel(channel.fd());
    errno = 0;
    const bool update_other = loop.update_channel(another_channel);
    const int update_other_errno = errno;
    if(update_other || update_other_errno != EINVAL) {
        std::cerr << "wrong channel update should fail with EINVAL\n";
        return 1;
    }

    // test3: 未注册的另一个 Channel 不能移除原登记
    errno = 0;
    const bool removed_other = loop.remove_channel(another_channel);
    int removed_other_errno = errno;
    if(removed_other || removed_other_errno != EINVAL) {
        std::cerr << "wrong channel remove should fail with EINVAL\n";
        return 1;
    }

    // 将已登记的原Channel改为关注可读事件
    channel.set_events(EPOLLIN);
    if(!loop.update_channel(channel)) {
        std::perror("update_channel");
        return 1;
    }

    
    // 数据先写入缓冲区, 随后 loop 仍能获得就绪通知
    // 连续运行两轮, 也检查 loop 开始时是否重置退出标志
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
    // 两轮真实收发完成后, 正常移除原 Channel
    if (!loop.remove_channel(channel)) {
        std::perror("remove_channel");
        return 1;
    }

    // test4: 移除后, 不能再更新该 Channel 
    errno = 0;
    const bool updated_after_remove = loop.update_channel(channel);
    const int update_after_remove_errno = errno;
    if (updated_after_remove || update_after_remove_errno != ENOENT) {
        std::cerr << "update after remove should fail with ENOENT\n";
        return 1;
    }

    // test5: 移除后, 不能再次移除该 Channel
    errno = 0;
    const bool removed_again = loop.remove_channel(channel);
    const int remove_again_errno = errno;

    if (removed_again || remove_again_errno != ENOENT) {
        std::cerr << "remove again should fail with ENOENT\n";
        return 1;
    }

    // 确认 Channel 被移除后, 底层fd仍然有效
    if (::fcntl(receiver.get(), F_GETFD) == -1) {
        std::perror("socket unexpectedly closed");
        return 1;
    }
    std::cout << "event loop checks passed\n";
}