#ifndef AEGISIO_EVENTLOOP_H
#define AEGISIO_EVENTLOOP_H

#include "aegisio/channel.h"
#include "aegisio/epoll_poller.h"
#include <unordered_map>

#include<vector>
#include<functional>

class EventLoop {
public:
    EventLoop() = default;
    EventLoop(const EventLoop&) = delete;
    EventLoop& operator=(const EventLoop&) = delete;

    bool valid() const noexcept;
    bool add_channel(Channel& channel);
    bool update_channel(Channel& channel);
    bool remove_channel(Channel& channel);

    using DeferredTask = std::function<void()>;
    bool defer_after_batch(DeferredTask task);

    bool loop();
    void quit() noexcept;

private:
    EPollPoller poller_;
    std::unordered_map<int, Channel*> channels_;

    // Save the actions to be performed after this batch of events concludes.
    std::vector<DeferredTask> deferred_tasks_;

    bool running_ = false;
    bool quit_ = false;
    // Is the EventLoop currently executing this batch of Channel callbacks one by one
    bool dispatching_ = false;

    void run_deferred_tasks();
};

#endif