#include "aegisio/event_loop.h"

#include<cerrno>
#include<vector>
#include<unistd.h>
#include <cstdio>   // std::perror
#include <utility> // std::move

bool EventLoop::valid() const noexcept{
    return this->poller_.valid();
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

bool EventLoop::loop() {
    if(this->running_) {
        errno = EBUSY;
        return false;
    }

    if(this->channels_.empty()) {
        errno = ENOENT;
        return false;
    }

    if(!this->poller_.valid()) {
        errno = EBADF;
        return false;
    }

    std::vector<ActiveEvent> active_events;

    this->running_ = true;
    this->quit_ = false;
    this->dispatching_ = false;

    while(!this->quit_) {
        active_events.clear();

        const int ready = this->poller_.wait(active_events, -1);
        if(ready == -1) {
            if(errno == EINTR) {
                continue;
            }
            const int saved_errno = errno;
            std::perror("epoll_Wait");

            this->running_ = false;
            this->dispatching_ = false;
            this->quit_ = false;
            errno = saved_errno;

            return false;
        }

        // Phase 1: Distribute this batch of events
        this->dispatching_ = true;
        for(int i = 0; i < ready; i++) {
            const int fd = active_events[i].fd;
            const uint32_t events = active_events[i].events;

            std::unordered_map<int, Channel*>::iterator it = this->channels_.find(fd);

            if(it == this->channels_.end()) {
                continue;
            }

            it->second->handle_event(events);
        }
        // Phase 2: This batch of events has been fully dispatched
        this->dispatching_ = false;

        // Phase 3: Perform queued structural changes after all callbacks return.
        run_deferred_tasks();
        
        // Do not enter epoll_wait(-1) after removing the last Channel.
        if(this->channels_.empty()) {
            break;
        }
    }
    this->running_ = false;
    this->dispatching_ = false;
    this->quit_ = false;
    return true;
}

void EventLoop::quit() noexcept {
    this->quit_ = true;
}