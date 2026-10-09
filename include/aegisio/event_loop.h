#ifndef AEGISIO_EVENTLOOP_H
#define AEGISIO_EVENTLOOP_H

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