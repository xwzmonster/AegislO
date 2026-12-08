#ifndef AEGISIO_EVENTLOOP_H
#define AEGISIO_EVENTLOOP_H

#include "aegisio/channel.h"
#include "aegisio/epoll_poller.h"
#include "aegisio/metrics.h"
#include <chrono>
#include <deque>
#include <map>
#include <mutex>
#include <sys/eventfd.h>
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

    // Thread-safe while the EventLoop object lives. quit() closes admission;
    // accepted tasks drain on the owner thread before loop() returns normally.
    [[nodiscard]] bool post(DeferredTask task);
    bool loop();
    void quit() noexcept;
    // Allows a worker with no application Channels to wait for work.
    [[nodiscard]] bool run_worker();

    using Clock = std::chrono::steady_clock;
    using TimerId = std::uint64_t;
    // Owner thread only. Timer callbacks have the same batch rules as I/O.
    TimerId run_at(Clock::time_point when, DeferredTask task);
    bool cancel_timer(TimerId id);
    LoopMetrics& metrics() noexcept { return metrics_; }

private:
    bool run(bool keep_alive);
    void wake() noexcept;
    void run_posted_tasks();
    int poll_timeout() const;
    void run_timers();

    EPollPoller poller_;
    UniqueFd wake_fd_{::eventfd(0, EFD_NONBLOCK | EFD_CLOEXEC)};
    bool wake_registered_ = wake_fd_.valid() && poller_.add(wake_fd_.get(), EPOLLIN);
    std::unordered_map<int, Channel*> channels_;
    mutable std::mutex task_mutex_;
    std::deque<DeferredTask> posted_tasks_;
    bool stopping_ = false; // Protected by task_mutex_.
    bool accepting_tasks_ = true;

    struct Timer { TimerId id; DeferredTask task; };
    std::multimap<Clock::time_point, Timer> timers_;
    std::unordered_map<TimerId, decltype(timers_)::iterator> timer_index_;
    TimerId next_timer_ = 1;
    LoopMetrics metrics_;
    Clock::time_point next_lag_{};

    // Save the actions to be performed after this batch of events concludes.
    std::vector<DeferredTask> deferred_tasks_;

    bool running_ = false;
    // Is the EventLoop currently executing this batch of Channel callbacks one by one
    bool dispatching_ = false;

    void run_deferred_tasks();
};

#endif
