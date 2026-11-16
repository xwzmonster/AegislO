#include "aegisio/acceptor.h"
#include "aegisio/event_loop.h"

#include <cerrno>
#include <cstdlib>
#include <deque>
#include <fcntl.h>
#include <filesystem>
#include <iostream>
#include <memory>
#include <poll.h>
#include <string_view>
#include <sys/epoll.h>
#include <sys/socket.h>
#include <utility>
#include <vector>

namespace injection {
std::deque<int> accept_errors;
std::size_t accept_calls = 0;
int fail_epoll_operation = -1;
int epoll_error = EIO;
void reset() {
    accept_errors.clear();
    accept_calls = 0;
    fail_epoll_operation = -1;
    epoll_error = EIO;
}
}

// These wrappers affect this test executable only, not the library API.
extern "C" int __real_accept4(int, sockaddr*, socklen_t*, int);
extern "C" int __wrap_accept4(int fd, sockaddr* address,
                              socklen_t* length, int flags) {
    ++injection::accept_calls;
    if (!injection::accept_errors.empty()) {
        errno = injection::accept_errors.front();
        injection::accept_errors.pop_front();
        return -1;
    }
    return __real_accept4(fd, address, length, flags);
}

extern "C" int __real_epoll_ctl(int, int, int, epoll_event*);
extern "C" int __wrap_epoll_ctl(int epfd, int operation,
                                int fd, epoll_event* event) {
    if (operation == injection::fail_epoll_operation) {
        injection::fail_epoll_operation = -1;
        errno = injection::epoll_error;
        return -1;
    }
    return __real_epoll_ctl(epfd, operation, fd, event);
}

namespace {
void require(bool condition, std::string_view message) {
    if (!condition) {
        std::cerr << "[FAIL] " << message << " (errno=" << errno << ")\n";
        std::exit(EXIT_FAILURE);
    }
}

sockaddr_in loopback() {
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    address.sin_port = 0;
    return address;
}

void check_flags(int fd) {
    const int status = ::fcntl(fd, F_GETFL);
    const int descriptor = ::fcntl(fd, F_GETFD);
    require(status >= 0 && (status & O_NONBLOCK), "O_NONBLOCK");
    require(descriptor >= 0 && (descriptor & FD_CLOEXEC), "FD_CLOEXEC");
}

std::size_t fd_count() {
    std::size_t count = 0;
    for ([[maybe_unused]] const auto& entry :
         std::filesystem::directory_iterator("/proc/self/fd")) {
        ++count;
    }
    return count;
}

UniqueFd connect_to(sockaddr_in address) {
    UniqueFd client(::socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0));
    require(client.valid(), "client socket");
    const int result = ::connect(client.get(), reinterpret_cast<sockaddr*>(&address),
                                 sizeof(address));
    if (result < 0) {
        require(errno == EINPROGRESS, "connect starts");
        pollfd ready{client.get(), POLLOUT, 0};
        require(::poll(&ready, 1, 2000) == 1, "connect deadline");
        int error = 0;
        socklen_t length = sizeof(error);
        require(::getsockopt(client.get(), SOL_SOCKET, SO_ERROR, &error, &length) == 0,
                "connect SO_ERROR");
        require(error == 0, "connect completes");
    }
    return client;
}

struct Fixture {
    std::vector<UniqueFd> accepted;
    std::vector<int> errors;
    std::unique_ptr<Acceptor> acceptor;
    EventLoop loop; // Destroy the borrower before registered owners on failure.

    Fixture() { require(loop.valid(), "EventLoop valid"); }
    void make(Acceptor::NewConnectionCallback callback = {}, int backlog = 16) {
        if (!callback) {
            callback = [this](UniqueFd fd, sockaddr_in peer) {
                check_flags(fd.get());
                require(peer.sin_family == AF_INET, "peer family");
                require(peer.sin_addr.s_addr == htonl(INADDR_LOOPBACK), "peer address");
                accepted.push_back(std::move(fd));
                loop.quit();
            };
        }
        acceptor = Acceptor::create(loop, loopback(), std::move(callback),
            [this](int error) { errors.push_back(error); }, backlog);
        require(bool(acceptor), "create Acceptor");
    }
};

void test_setup_and_stop() {
    Fixture f;
    f.make();
    require(!f.acceptor->listening(), "create does not register");
    require(f.acceptor->local_address().sin_port != 0, "port zero resolved");
    check_flags(f.acceptor->fd());
    const int listener = f.acceptor->fd();
    require(f.acceptor->start(), "start");
    require(f.acceptor->start(), "start idempotent");
    require(f.acceptor->listening(), "listening after start");
    require(f.acceptor->stop(), "stop");
    require(f.acceptor->stop(), "stop idempotent");
    require(!f.acceptor->listening() && f.acceptor->fd() == -1, "stopped state");
    require(::fcntl(listener, F_GETFD) == -1 && errno == EBADF, "listener closed");
    require(!f.acceptor->start() && errno == ECANCELED, "stopped is terminal");
    require(!f.loop.loop() && errno == ENOENT, "no stale Channel registration");
}

void test_validation_and_bind_failure() {
    Fixture f;
    f.make();
    const auto before = fd_count();
    auto cb = [](UniqueFd, sockaddr_in) {};
    auto err = [](int) {};
    require(!Acceptor::create(f.loop, loopback(), {}, err) && errno == EINVAL,
            "empty connection callback");
    require(!Acceptor::create(f.loop, loopback(), cb, {}) && errno == EINVAL,
            "empty error callback");
    require(!Acceptor::create(f.loop, loopback(), cb, err, 0) && errno == EINVAL,
            "invalid backlog");
    auto invalid = loopback();
    invalid.sin_family = AF_INET6;
    require(!Acceptor::create(f.loop, invalid, cb, err) && errno == EAFNOSUPPORT,
            "invalid family");
    auto duplicate = Acceptor::create(f.loop, f.acceptor->local_address(), cb, err);
    require(!duplicate && errno == EADDRINUSE, "occupied listening endpoint");
    require(fd_count() == before, "create failures release temporary descriptors");
    require(f.acceptor->stop(), "stop without start");
}

void test_registration_failure_preserves_owner() {
    Fixture f;
    f.make();
    const int listener = f.acceptor->fd();
    injection::fail_epoll_operation = EPOLL_CTL_ADD;
    require(!f.acceptor->start() && errno == EIO, "ADD failure reported");
    require(!f.acceptor->listening() && f.acceptor->fd() == listener, "failed ADD keeps ready fd");
    require(f.acceptor->start(), "retry start after failed ADD");
    injection::fail_epoll_operation = EPOLL_CTL_DEL;
    require(!f.acceptor->stop() && errno == EIO, "DEL failure reported");
    require(f.acceptor->listening() && f.acceptor->fd() == listener, "failed DEL keeps state and fd");
    check_flags(listener);
    auto client = connect_to(f.acceptor->local_address());
    require(f.loop.loop(), "registration usable after failed DEL");
    require(f.accepted.size() == 1, "accept after failed DEL");
    require(f.acceptor->stop(), "retry stop");
}

void test_dispatch_and_deferred_registration() {
    Fixture f;
    std::unique_ptr<Channel> connection_channel;
    bool registered_at_batch_end = false;
    f.make([&](UniqueFd fd, sockaddr_in) {
        f.accepted.push_back(std::move(fd));
        connection_channel = std::make_unique<Channel>(f.accepted.back().get());
        connection_channel->set_events(EPOLLIN);
        require(!f.loop.add_channel(*connection_channel) && errno == EBUSY,
                "new connection callback runs during dispatch");
        require(!f.acceptor->stop() && errno == EBUSY, "no stop during dispatch");
        require(f.acceptor->listening(), "rejected stop preserves state");
        require(f.loop.defer_after_batch([&] {
            require(f.loop.add_channel(*connection_channel), "batch-end register");
            registered_at_batch_end = true;
            require(f.loop.remove_channel(*connection_channel), "batch-end remove");
            require(f.acceptor->stop(), "batch-end stop");
        }), "queue structural work");
        f.loop.quit();
    });
    require(f.acceptor->start(), "start");
    auto client = connect_to(f.acceptor->local_address());
    require(f.loop.loop(), "dispatch loop");
    require(registered_at_batch_end && f.accepted.size() == 1, "quit still drains deferred work");
}

void test_unretained_fd_is_closed() {
    Fixture f;
    int received = -1;
    f.make([&](UniqueFd fd, sockaddr_in) {
        received = fd.get();
        f.loop.quit();
    });
    require(f.acceptor->start(), "start");
    auto client = connect_to(f.acceptor->local_address());
    require(f.loop.loop(), "drop-connection loop");
    require(received >= 0 && ::fcntl(received, F_GETFD) == -1 && errno == EBADF,
            "callback did not retain ownership: accepted fd closed");
    require(f.acceptor->stop(), "stop");
}

void test_retryable_errors() {
    Fixture f;
    f.make();
    require(f.acceptor->start(), "start");
    auto client = connect_to(f.acceptor->local_address());
    injection::accept_errors = {EINTR, ECONNABORTED, ENETDOWN, EPROTO,
        ENOPROTOOPT, EHOSTDOWN, ENONET, EHOSTUNREACH, EOPNOTSUPP,
        ENETUNREACH, EAGAIN};
    require(f.loop.loop(), "retryable errors loop");
    require(f.errors.empty() && f.accepted.size() == 1, "retry preserves listener");
    require(injection::accept_errors.empty(), "all injected errors exercised");
    require(f.acceptor->stop(), "stop");
}

void test_fatal_errors() {
    for (int error : {EMFILE, ENFILE, ENOMEM, ENOBUFS, EBADF, EINVAL, EPERM}) {
        injection::reset();
        Fixture f;
        f.make();
        require(f.acceptor->start(), "start");
        const int listener = f.acceptor->fd();
        auto client = connect_to(f.acceptor->local_address());
        injection::accept_errors = {error};
        require(f.loop.loop(), "fatal accept stops loop normally");
        require(f.errors == std::vector<int>{error}, "saved error delivered once");
        require(f.accepted.empty() && injection::accept_calls == 1, "no fatal-error busy retry");
        require(!f.acceptor->listening() && f.acceptor->fd() == listener, "failed retains registered fd");
        require(!f.acceptor->start() && errno == ECANCELED, "failed cannot restart");
        require(f.acceptor->stop(), "failed state can unregister and close");
    }
}

void test_accept_budget() {
    Fixture f;
    constexpr std::size_t count = Acceptor::kMaxAcceptAttemptsPerEvent + 2;
    std::size_t first_batch_count = 0;
    f.make([&](UniqueFd fd, sockaddr_in) {
        f.accepted.push_back(std::move(fd));
        if (f.accepted.size() == 1) {
            require(f.loop.defer_after_batch([&] { first_batch_count = f.accepted.size(); }),
                    "observe first accept batch");
        }
        if (f.accepted.size() == count) f.loop.quit();
    }, 128);
    require(f.acceptor->start(), "start");
    std::vector<UniqueFd> clients;
    for (std::size_t i = 0; i < count; ++i) clients.push_back(connect_to(f.acceptor->local_address()));
    require(f.loop.loop(), "multi-batch accept");
    require(first_batch_count == Acceptor::kMaxAcceptAttemptsPerEvent, "one event has bounded attempts");
    require(f.accepted.size() == count && f.errors.empty(), "LT resumes queued connections");
    require(f.acceptor->stop(), "stop");
}

void test_eintr_budget() {
    Fixture f;
    std::size_t calls_at_batch_end = 0;
    f.make([&](UniqueFd fd, sockaddr_in) {
        f.accepted.push_back(std::move(fd));
        if (f.accepted.size() == 1) {
            injection::accept_errors.assign(Acceptor::kMaxAcceptAttemptsPerEvent + 1, EINTR);
            require(f.loop.defer_after_batch([&] { calls_at_batch_end = injection::accept_calls; }),
                    "observe interrupted batch");
        } else {
            f.loop.quit();
        }
    });
    require(f.acceptor->start(), "start");
    auto first = connect_to(f.acceptor->local_address());
    auto second = connect_to(f.acceptor->local_address());
    require(f.loop.loop(), "EINTR budget loop");
    require(calls_at_batch_end == Acceptor::kMaxAcceptAttemptsPerEvent,
            "EINTR attempts count against batch budget");
    require(f.accepted.size() == 2 && f.errors.empty(), "EINTR retries eventually accept");
    require(f.acceptor->stop(), "stop");
}
}

int main() {
    const auto before = fd_count();
    for (auto test : {test_setup_and_stop, test_validation_and_bind_failure,
                     test_registration_failure_preserves_owner,
                     test_dispatch_and_deferred_registration,
                     test_unretained_fd_is_closed, test_retryable_errors,
                     test_fatal_errors, test_accept_budget, test_eintr_budget}) {
        injection::reset();
        test();
    }
    require(fd_count() == before, "all test fixture descriptors released");
    std::cout << "acceptor checks passed\n";
}
