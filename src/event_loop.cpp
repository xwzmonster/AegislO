#include "aegisio/event_loop.h"

#include <algorithm>
#include <cerrno>
#include <limits>
#include<vector>
#include<unistd.h>
#include <cstdio>   // std::perror
#include <utility> // std::move

namespace {
constexpr auto lag_interval = std::chrono::milliseconds(100);
}

bool EventLoop::valid() const noexcept{
    return wake_registered_;
}

bool EventLoop::add_channel(Channel& channel) {
    if(this->dispatching_) {
        errno = EBUSY;
        return false;
    }

    const int fd = channel.fd();
    if(fd < 0) {
        errno = EBADF;
        return false;
    }

    /* 
        Duplicate registration of the same fd is not allowed
        end() 是一个特殊的尾后迭代器, 
        表示没有找到对应的元素时可以返回的位置
    */
    if(this->channels_.find(fd) != this->channels_.end()) {
        errno = EEXIST;
        return false;
    }

    // double registration
    // 1. user-mode
    this->channels_.emplace(fd, &channel);

    // 2. kernel-mode
    if(!this->poller_.add(fd, channel.events())) {
        // save the actual system call error
        int save_errno = errno;

        // registration failed, roll back user-space registration
        channels_.erase(fd);
        
        errno = save_errno;
        return false;
    }
    return true;
}

bool EventLoop::update_channel(Channel& channel) {
    int fd = channel.fd();
    std::unordered_map<int, Channel*>::iterator it = this->channels_.find(fd);

    if(it == channels_.end()) {
        errno = ENOENT;
        return false;
    }

    if(it->second != &channel) {
        errno = EINVAL;
        return false;
    }
    return this->poller_.modify(fd, channel.events());
}

bool EventLoop::remove_channel(Channel& channel) {
    if(this->dispatching_) {
        errno = EBUSY;
        return false;
    }
    int fd = channel.fd();
    std::unordered_map<int, Channel*>::iterator it = this->channels_.find(fd);
    
    if(it == this->channels_.end()) {
        errno = ENOENT;
        return false;
    }
    if(it->second != &channel) {
        errno = EINVAL;
        return false;
    }
    if(!this->poller_.remove(fd)) {
        return false;
    }

    this->channels_.erase(it);
    return true;
}

// save this operation execute if after the processing of the current batch of events is complete 
bool EventLoop::defer_after_batch(DeferredTask task) {
    if(!task) {
        errno = EINVAL;
        return false;
    }
    if(!this->dispatching_) {
        errno = EPERM;
        return false;
    }

    this->deferred_tasks_.push_back(std::move(task));
    return true; 
}

void EventLoop::run_deferred_tasks() {
    std::vector<DeferredTask> tasks;

    // Retrieve the previously saved tasks
    tasks.swap(this->deferred_tasks_);

    // Execute these tasks sequentially
    for(DeferredTask& task : tasks) {
        task();
    }
}

bool EventLoop::post(DeferredTask task) {
    if (!task) {
        errno = EINVAL;
        return false;
    }
    std::lock_guard lock(task_mutex_);
    if (!accepting_tasks_ || !valid()) {
        errno = valid() ? ECANCELED : EBADF;
        return false;
    }
    posted_tasks_.push_back(std::move(task));
    wake();
    return true;
}

void EventLoop::wake() noexcept {
    if (!wake_registered_) return;
    const int saved_errno = errno;
    int result;
    do {
        result = ::eventfd_write(wake_fd_.get(), 1);
    } while (result < 0 && errno == EINTR);
    // EAGAIN means the fd is already readable.
    errno = saved_errno;
}

void EventLoop::quit() noexcept {
    std::lock_guard lock(task_mutex_);
    accepting_tasks_ = false;
    stopping_ = true;
    wake();
}

void EventLoop::run_posted_tasks() {
    std::deque<DeferredTask> tasks;
    {
        std::lock_guard lock(task_mutex_);
        const auto count = std::min<std::size_t>(posted_tasks_.size(), 256);
        for (std::size_t i = 0; i < count; ++i) {
            tasks.push_back(std::move(posted_tasks_.front()));
            posted_tasks_.pop_front();
        }
    }
    for (auto& task : tasks) task();
}

EventLoop::TimerId EventLoop::run_at(Clock::time_point when, DeferredTask task) {
    if (!task) {
        errno = EINVAL;
        return 0;
    }
    const TimerId id = next_timer_++;
    const auto timer = timers_.emplace(when, Timer{id, std::move(task)});
    try {
        timer_index_.emplace(id, timer);
    } catch (...) {
        timers_.erase(timer);
        throw;
    }
    return id;
}

bool EventLoop::cancel_timer(TimerId id) {
    const auto it = timer_index_.find(id);
    if (it == timer_index_.end()) return false;
    timers_.erase(it->second);
    timer_index_.erase(it);
    return true;
}

int EventLoop::poll_timeout() const {
    {
        std::lock_guard lock(task_mutex_);
        if (stopping_ || !posted_tasks_.empty()) return 0;
    }
    const auto deadline = timers_.empty() ? next_lag_ : std::min(timers_.begin()->first, next_lag_);
    const auto now = Clock::now();
    if (deadline <= now) return 0;
    const auto remaining = deadline - now;
    return static_cast<int>(std::min<std::int64_t>(
        std::chrono::ceil<std::chrono::milliseconds>(remaining).count(),
        std::numeric_limits<int>::max()));
}

void EventLoop::run_timers() {
    const auto now = Clock::now();
    dispatching_ = true;
    for (int i = 0; i < 64 && !timers_.empty() && timers_.begin()->first <= now; ++i) {
        auto timer = timers_.extract(timers_.begin());
        timer_index_.erase(timer.mapped().id);
        timer.mapped().task();
    }
    dispatching_ = false;
    run_deferred_tasks();
}

bool EventLoop::loop() { return run(false); }
bool EventLoop::run_worker() { return run(true); }

bool EventLoop::run(bool keep_alive) {
    if (running_) {
        errno = EBUSY;
        return false;
    }
    if (!valid()) {
        errno = EBADF;
        return false;
    }
    {
        std::lock_guard lock(task_mutex_);
        if (!keep_alive && channels_.empty() && timers_.empty() && posted_tasks_.empty()) {
            errno = ENOENT;
            return false;
        }
        if (!stopping_) accepting_tasks_ = true;
    }

    running_ = true;
    next_lag_ = Clock::now() + lag_interval;
    std::vector<ActiveEvent> active_events;
    int error = 0;
    for (;;) {
        bool stopping;
        {
            std::lock_guard lock(task_mutex_);
            stopping = stopping_;
            if (posted_tasks_.empty() &&
                (stopping || (!keep_alive && channels_.empty() && timers_.empty()))) {
                accepting_tasks_ = false;
                stopping_ = false;
                break;
            }
        }
        if (!stopping) {
            const int ready = poller_.wait(active_events, poll_timeout());
            if (ready == -1 && errno != EINTR) {
                error = errno;
                quit();
                continue;
            }
            dispatching_ = true;
            for (const auto& event : active_events) {
                if (event.fd == wake_fd_.get()) {
                    eventfd_t value;
                    (void)::eventfd_read(wake_fd_.get(), &value);
                } else if (const auto it = channels_.find(event.fd); it != channels_.end()) {
                    it->second->handle_event(event.events);
                }
            }
            dispatching_ = false;
            run_deferred_tasks();
        }
        run_posted_tasks();
        {
            std::lock_guard lock(task_mutex_);
            stopping = stopping_;
        }
        if (!stopping) {
            const auto now = Clock::now();
            if (now >= next_lag_) {
                metrics_.loop_lag.record(now - next_lag_);
                next_lag_ = now + lag_interval;
            }
            run_timers();
        }
    }
    running_ = false;
    if (error) errno = error;
    return error == 0;
}
