#include"aegisio/epoll_poller.h"

EPollPoller::EPollPoller() : epoll_fd_(::epoll_create1(EPOLL_CLOEXEC)){

}

bool EPollPoller::valid() const noexcept {
    return this->epoll_fd_.valid();
}

bool EPollPoller::add(int fd, std::uint32_t events) {
    epoll_event event{};
    event.data.fd = fd;
    event.events = events;

    return ::epoll_ctl(this->epoll_fd_.get(), EPOLL_CTL_ADD, fd, &event) != -1;
}

bool EPollPoller::modify(int fd, std::uint32_t events) {
    epoll_event event{};
    event.data.fd = fd;
    event.events = events;

    return ::epoll_ctl(this->epoll_fd_.get(), EPOLL_CTL_MOD, fd, &event) != -1;
}

bool EPollPoller::remove(int fd) {
    return ::epoll_ctl(this->epoll_fd_.get(), EPOLL_CTL_DEL, fd, nullptr) != -1;
}

int EPollPoller::wait(std::vector<ActiveEvent>& active, int timeout_ms) {
    active.clear();

    int n = epoll_wait(this->epoll_fd_.get(), this->ready_events_.data(), static_cast<int>(this->ready_events_.size()), timeout_ms);
    if(n > 0) {
        for(int i = 0; i < n; i++) {
            int fd = ready_events_[i].data.fd;
            uint32_t events = ready_events_[i].events;
            active.push_back({fd, events});
        }
    }
    return n;
}