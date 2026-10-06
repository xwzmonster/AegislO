#ifndef AEGISIO_EPOLL_POLLER_H
#define AEGISIO_EPOLL_POLLER_H

#include "aegisio/unique_fd.h"

#include <array>
#include <cstdint>
#include <vector>
#include <sys/epoll.h>

struct ActiveEvent {
    int fd;
    std::uint32_t events;
};

// Register listener, wait, and return ready events
class EPollPoller {
public:
    EPollPoller();

    EPollPoller(const EPollPoller&) = delete;
    EPollPoller& operator=(const EPollPoller&) = delete;

    bool valid() const noexcept;

    bool add(int fd, std::uint32_t events);
    bool modify(int fd, std::uint32_t events);
    bool remove(int fd);

    int wait(std::vector<ActiveEvent>& active, int timeout_ms);

private:
    UniqueFd epoll_fd_;
    // Fixed-length result buffer for epoll_wait() to fill
    std::array<struct epoll_event, 64> ready_events_{};
};

#endif