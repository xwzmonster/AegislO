#ifndef AEGISIO_EVENT_LOOP_THREAD_POOL_H
#define AEGISIO_EVENT_LOOP_THREAD_POOL_H

#include "aegisio/event_loop.h"

#include <memory>
#include <thread>
#include <vector>

// Configure the Loops before start(), use post() while running, and clean up
// their Channels on the caller thread after stop() has joined all workers.
class EventLoopThreadPool {
public:
    explicit EventLoopThreadPool(std::size_t count);
    ~EventLoopThreadPool();
    EventLoop& at(std::size_t index) { return *loops_.at(index); }
    [[nodiscard]] bool start(const std::function<void(int)>& on_error);
    void stop() noexcept;

private:
    std::vector<std::unique_ptr<EventLoop>> loops_;
    std::vector<std::thread> threads_;
    bool started_ = false;
};

#endif
