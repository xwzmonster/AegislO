#include "aegisio/channel.h"

#include <cassert>
#include <iostream>
#include <sys/epoll.h>

int main()
{
    // 本测试只检查事件分发，不操作真实 FD。
    Channel channel(-1);

    // 没设置回调时，应当可以安全调用。
    channel.handle_event(EPOLLIN);

    int read_calls = 0;
    int write_calls = 0;

    channel.set_events(EPOLLIN | EPOLLOUT);

    channel.set_callback([&](std::uint32_t received_events) {
        if (received_events & EPOLLIN) {
            ++read_calls;
        }
        if (received_events & EPOLLOUT) {
            ++write_calls;
        }
    });

    assert(read_calls == 0);
    assert(write_calls == 0);

    // 虽然关注读和写，但本次只发生读事件
    channel.handle_event(EPOLLIN);

    assert(read_calls == 1); // 1
    assert(write_calls == 0); // 0

    // 第二次同时报告读和写
    channel.handle_event(EPOLLIN | EPOLLOUT);

    assert(read_calls == 2);
    assert(write_calls == 1);

    // 处理结果不能覆盖原来登记的事件兴趣。
    assert(channel.events() == (EPOLLIN | EPOLLOUT));

    std::cout << "channel checks passed\n";
}