#include "aegisio/event_loop_thread_pool.h"

#include <cerrno>
#include <system_error>

EventLoopThreadPool::EventLoopThreadPool(std::size_t count) {
    loops_.reserve(count);
    threads_.reserve(count);
    for (std::size_t i = 0; i < count; ++i) loops_.push_back(std::make_unique<EventLoop>());
}

EventLoopThreadPool::~EventLoopThreadPool() { stop(); }

bool EventLoopThreadPool::start(const std::function<void(int)>& on_error) {
    if (started_ || !on_error) {
        errno = started_ ? EALREADY : EINVAL;
        return false;
    }
    for (const auto& loop : loops_) {
        if (!loop->valid()) {
            errno = EBADF;
            return false;
        }
    }
    started_ = true;
    try {
        for (const auto& loop : loops_) {
            threads_.emplace_back([target = loop.get(), on_error] {
                if (!target->run_worker()) on_error(errno);
            });
        }
    } catch (const std::system_error& e) {
        stop();
        errno = e.code().value();
        return false;
    }
    return true;
}

void EventLoopThreadPool::stop() noexcept {
    if (threads_.empty()) return;
    for (const auto& loop : loops_) loop->quit();
    for (auto& thread : threads_) thread.join();
    threads_.clear();
}
