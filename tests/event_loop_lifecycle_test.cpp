#include "aegisio/event_loop.h"
#include "aegisio/unique_fd.h"

#include <cerrno>
#include <cstdint>
#include <cstdio>
#include <iostream>
#include <memory>
#include <sys/socket.h>
#include <unistd.h>
#include <unordered_map>
#include <utility>

// Two ends of a nonblocking Unix-domain socketpair. The receiver is monitored
// by Channel, while the sender generates a REAL kernel readability event.
struct SocketPair {
    UniqueFd receiver;
    UniqueFd sender;

    SocketPair() {
        int fds[2] = {-1, -1};
        if (::socketpair(AF_UNIX, SOCK_STREAM | SOCK_NONBLOCK, 0, fds) == 0) {
            receiver = UniqueFd(fds[0]);
            sender = UniqueFd(fds[1]);
        }
    }

    bool valid() const noexcept {
        return receiver.valid() && sender.valid();
    }
};

bool write_byte(int fd, char value) {
    ssize_t n;
    do {
        n = ::write(fd, &value, 1);
    } while (n == -1 && errno == EINTR);
    return n == 1;
}

bool read_byte(int fd, char expected) {
    char actual = '\0';
    ssize_t n;
    do {
        n = ::read(fd, &actual, 1);
    } while (n == -1 && errno == EINTR);
    return n == 1 && actual == expected;
}

// A's callback cannot directly add/remove while dispatching; it defers the
// change, and B's pre-written data must then trigger B's callback for real.
bool test_dynamic_registration() {
    SocketPair a;
    SocketPair b;
    if (!a.valid() || !b.valid()) {
        std::perror("socketpair");
        return false;
    }

    Channel channel_a(a.receiver.get());
    Channel channel_b(b.receiver.get());
    EventLoop loop;
    bool failed = false;
    int a_calls = 0;
    int b_calls = 0;
    int deferred_calls = 0;

    // Empty tasks are invalid even when called outside the dispatch phase.
    errno = 0;
    if (loop.defer_after_batch({}) || errno != EINVAL) {
        std::cerr << "empty deferred task should fail with EINVAL\n";
        return false;
    }
    errno = 0;
    if (loop.defer_after_batch([] {}) || errno != EPERM) {
        std::cerr << "defer outside dispatch should fail with EPERM\n";
        return false;
    }

    channel_a.set_events(EPOLLIN);
    channel_b.set_events(EPOLLIN);

    channel_a.set_callback([&](std::uint32_t events) {
        ++a_calls;
        if (!(events & EPOLLIN) || !read_byte(a.receiver.get(), 'A')) {
            failed = true;
            loop.quit();
            return;
        }

        // Structural changes are forbidden during this batch's dispatch.
        errno = 0;
        const bool removed = loop.remove_channel(channel_a);
        const int remove_errno = errno;
        errno = 0;
        const bool added = loop.add_channel(channel_b);
        const int add_errno = errno;
        if (removed || remove_errno != EBUSY || added || add_errno != EBUSY) {
            failed = true;
            loop.quit();
            return;
        }

        if (!loop.defer_after_batch([&]() {
                ++deferred_calls;
                errno = 0;
                if (loop.defer_after_batch([] {}) || errno != EPERM) {
                    failed = true; // No nested deferred submissions.
                }
                if (!loop.remove_channel(channel_a)) {
                    std::perror("deferred remove A");
                    failed = true;
                    loop.quit();
                    return;
                }
                if (!loop.add_channel(channel_b)) {
                    std::perror("deferred add B");
                    failed = true;
                    loop.quit();
                }
            })) {
            std::perror("defer A->B");
            failed = true;
            loop.quit();
        }
        if (deferred_calls != 0) {
            failed = true; // The queued work must NOT execute inline.
        }
    });

    channel_b.set_callback([&](std::uint32_t events) {
        ++b_calls;
        if (!(events & EPOLLIN) || !read_byte(b.receiver.get(), 'B') ||
            deferred_calls != 1) {
            failed = true;
        }
        if (!loop.defer_after_batch([&]() {
                ++deferred_calls;
                if (!loop.remove_channel(channel_b)) {
                    std::perror("deferred remove B");
                    failed = true;
                }
                loop.quit();
            })) {
            std::perror("defer remove B");
            failed = true;
            loop.quit();
        }
    });

    if (!loop.add_channel(channel_a)) {
        std::perror("initial add A");
        return false;
    }
    // Prepare actual readable data before entering the event loop. B is not
    // registered yet, so only A can be dispatched in the first iteration.
    if (!write_byte(a.sender.get(), 'A') || !write_byte(b.sender.get(), 'B')) {
        std::perror("write test bytes");
        return false;
    }
    if (!loop.loop()) {
        std::perror("loop (dynamic registration)");
        return false;
    }
    if (failed || a_calls != 1 || deferred_calls != 2 || b_calls != 1) {
        std::cerr << "dynamic registration counts failed: A=" << a_calls
                  << " deferred=" << deferred_calls << " B=" << b_calls << '\n';
        return false;
    }
    errno = 0;
    if (loop.remove_channel(channel_b) || errno != ENOENT) {
        std::cerr << "B should already have been removed by its deferred task\n";
        return false;
    }
    return true;
}

// A Client owns both its fd and its Channel; EventLoop borrows Channel*.
struct TrackedClient {
    TrackedClient(UniqueFd connection, int& destroyed)
        : fd(std::move(connection)), channel(fd.get()), destroyed_count(destroyed) {}

    ~TrackedClient() {
        ++destroyed_count;
    }

    UniqueFd fd;
    Channel channel;
    bool closing = false;
    int& destroyed_count;
};

// Both sockets are ready BEFORE poller.wait(). Whichever callback comes first
// requests close of both clients. The second callback must skip business,
// and no object may be destroyed until the whole batch has been dispatched.
bool test_deferred_destruction() {
    SocketPair a;
    SocketPair b;
    if (!a.valid() || !b.valid()) {
        std::perror("socketpair");
        return false;
    }

    const int fd_a = a.receiver.get();
    const int fd_b = b.receiver.get();
    int destroyed = 0;
    int callback_count = 0;
    int business_count = 0;
    int skipped_count = 0;
    bool failed = false;

    // Declaration order matters: loop is destroyed BEFORE clients on return.
    std::unordered_map<int, std::unique_ptr<TrackedClient>> clients;
    EventLoop loop;

    clients.emplace(fd_a, std::make_unique<TrackedClient>(std::move(a.receiver), destroyed));
    clients.emplace(fd_b, std::make_unique<TrackedClient>(std::move(b.receiver), destroyed));

    auto request_close = [&](int fd) {
        auto it = clients.find(fd);
        if (it == clients.end() || it->second->closing) {
            return;
        }
        it->second->closing = true; // immediate, but keep the object alive
        if (!loop.defer_after_batch([&, fd]() {
                if (callback_count != 2) { // must run AFTER both callbacks
                    failed = true;
                }
                auto pos = clients.find(fd);
                if (pos == clients.end()) {
                    failed = true;
                    return;
                }
                if (!loop.remove_channel(pos->second->channel)) {
                    std::perror("deferred remove client");
                    failed = true;
                    loop.quit();
                    return; // NEVER destroy an object still borrowed by loop
                }
                clients.erase(pos); // destroys Channel and closes fd via RAII
            })) {
            std::perror("defer close");
            failed = true;
            loop.quit();
        }
    };

    auto on_event = [&](int fd, std::uint32_t events) {
        ++callback_count;
        auto it = clients.find(fd);
        if (it == clients.end() || destroyed != 0) {
            failed = true; // neither Client may be destroyed mid-dispatch
            loop.quit();
            return;
        }
        if (it->second->closing) {
            ++skipped_count; // the second callback does no business work
            return;
        }
        ++business_count;
        const char expected = fd == fd_a ? 'A' : 'B';
        if (!(events & EPOLLIN) || !read_byte(fd, expected)) {
            failed = true;
        }
        request_close(fd_a);
        request_close(fd_b);
        if (destroyed != 0) {
            failed = true;
        }
        loop.quit(); // MUST still dispatch rest of the batch, then clean up
    };

    for (auto& entry : clients) {
        const int fd = entry.first;
        auto& channel = entry.second->channel;
        channel.set_events(EPOLLIN);
        channel.set_callback([&, fd](std::uint32_t events) {
            on_event(fd, events);
        });
        if (!loop.add_channel(channel)) {
            std::perror("initial add tracked client");
            return false;
        }
    }

    // Both fds will be readable before the first epoll_wait. The test does not
    // assume A's event precedes B's event.
    if (!write_byte(a.sender.get(), 'A') || !write_byte(b.sender.get(), 'B')) {
        std::perror("write both clients");
        return false;
    }
    if (!loop.loop()) {
        std::perror("loop (deferred destruction)");
        return false;
    }
    if (failed || callback_count != 2 || business_count != 1 ||
        skipped_count != 1 || destroyed != 2 || !clients.empty()) {
        std::cerr << "destruction test failed: callbacks=" << callback_count
                  << " business=" << business_count << " skipped=" << skipped_count
                  << " destroyed=" << destroyed << " remaining=" << clients.size()
                  << '\n';
        return false;
    }
    return true;
}

// If a deferred task removes the last channel, loop() must return even
// WITHOUT anyone calling quit(). Otherwise the next epoll_wait(-1) hangs.
bool test_exit_when_empty() {
    SocketPair pair;
    if (!pair.valid()) {
        std::perror("socketpair (empty registration)");
        return false;
    }
    Channel channel(pair.receiver.get());
    EventLoop loop;
    bool callback_seen = false;
    bool deferred_seen = false;
    bool failed = false;

    channel.set_events(EPOLLIN);
    channel.set_callback([&](std::uint32_t events) {
        callback_seen = true;
        if (!(events & EPOLLIN) || !read_byte(pair.receiver.get(), 'Z')) {
            failed = true;
        }
        if (!loop.defer_after_batch([&]() {
                deferred_seen = true;
                if (!loop.remove_channel(channel)) {
                    failed = true;
                }
            })) {
            failed = true;
            loop.quit();
        }
    });

    if (!loop.add_channel(channel) || !write_byte(pair.sender.get(), 'Z')) {
        std::perror("setup empty registration test");
        return false;
    }
    if (!loop.loop()) {
        std::perror("loop (last channel removed)");
        return false;
    }
    if (failed || !callback_seen || !deferred_seen) {
        std::cerr << "loop did not finish cleanly after removing last channel\n";
        return false;
    }
    return true;
}

int main() {
    if (!test_dynamic_registration()) {
        return 1;
    }
    if (!test_deferred_destruction()) {
        return 1;
    }
    if (!test_exit_when_empty()) {
        return 1;
    }
    std::cout << "event loop lifecycle checks passed\n";
    return 0;
}
