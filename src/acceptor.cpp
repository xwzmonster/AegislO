#include "aegisio/acceptor.h"
#include "aegisio/event_loop.h"

#include <cerrno>
#include <sys/epoll.h>
#include <sys/socket.h>
#include <utility>

Acceptor::Acceptor(EventLoop& loop, UniqueFd listener, sockaddr_in address, NewConnectionCallback on_connection, ErrorCallback on_error)
    : loop_(loop), listener_(std::move(listener)), channel_(listener_.get()), 
      local_address_(address), on_connection_(std::move(on_connection)), on_error_(std::move(on_error)) {
    
    channel_.set_events(EPOLLIN);
    channel_.set_callback([this](std::uint32_t events) {
        this->handle_event(events);
    });
}

std::unique_ptr<Acceptor> Acceptor::create(EventLoop& loop, const sockaddr_in& address, NewConnectionCallback on_connection, ErrorCallback on_error, int backlog) {
    return bind_listener(loop, address, std::move(on_connection), std::move(on_error), backlog, false);
}

std::unique_ptr<Acceptor> Acceptor::create_reuse_port(EventLoop& loop, const sockaddr_in& address,
    NewConnectionCallback on_connection, ErrorCallback on_error, int backlog) {
    return bind_listener(loop, address, std::move(on_connection), std::move(on_error), backlog, true);
}

std::unique_ptr<Acceptor> Acceptor::bind_listener(EventLoop& loop, const sockaddr_in& address,
    NewConnectionCallback on_connection, ErrorCallback on_error, int backlog, bool reuse_port) {
    if(!on_connection || !on_error || backlog <= 0) {
        errno = EINVAL;
        return nullptr;
    }

    if(address.sin_family != AF_INET) {
        errno = EAFNOSUPPORT;
        return nullptr;
    }

    if(!loop.valid()) {
        errno = EBADF;
        return nullptr;
    }

    UniqueFd listener(::socket(AF_INET, SOCK_STREAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0));
    if(!listener.valid()) {
        return nullptr;
    }
    const auto fail_creation = [&listener](int error) -> std::unique_ptr<Acceptor> {
        listener = UniqueFd{};
        errno = error;
        return nullptr;
    };

    const int reuse = 1;
    if(::setsockopt(listener.get(), SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse)) == -1) {
        return fail_creation(errno);
    }
    if (reuse_port && ::setsockopt(listener.get(), SOL_SOCKET, SO_REUSEPORT, &reuse, sizeof(reuse)) == -1) {
        return fail_creation(errno);
    }

    if(::bind(listener.get(), reinterpret_cast<const sockaddr*>(&address), sizeof(address)) == -1) {
        return fail_creation(errno);
    }

    if(::listen(listener.get(), backlog) == -1) {
        return fail_creation(errno);
    }

    sockaddr_in actual{};
    socklen_t length = sizeof(actual);
    if(::getsockname(listener.get(), (sockaddr*)&actual, &length) == -1) {
        return fail_creation(errno);
    }
    if(length != sizeof(actual) || actual.sin_family != AF_INET) {
        return fail_creation(EAFNOSUPPORT);
    }

    return std::unique_ptr<Acceptor>(new Acceptor(loop, std::move(listener), actual, std::move(on_connection), std::move(on_error)));
}

bool Acceptor::start() {
    if(this->state_ == State::Listening) {
        return true;
    }

    if(this->state_ == State::Failed || this->state_ == State::Stopped) {
        errno = ECANCELED;
        return false;
    }

    if(!loop_.add_channel(channel_)) {
        return false;
    }
    this->state_ = State::Listening;
    return true;
}

bool Acceptor::stop() {
    if(this->state_ == State::Stopped) {
        return true;
    }
    if(this->state_ == State::Listening || this->state_ == State::Failed) {
        if(!loop_.remove_channel(channel_)) {
            return false;
        }
    }

    this->listener_ = UniqueFd{};
    this->state_ = State::Stopped;
    return true;
}

bool Acceptor::listening() const noexcept {
    return this->state_ == State::Listening;
}

int Acceptor::fd() const noexcept {
    return this->listener_.get();
}

sockaddr_in Acceptor::local_address() const noexcept {
    return this->local_address_;
}

void Acceptor::fail(int error) {
    if(this->state_ == State::Failed) {
        return;
    }
    this->state_ = State::Failed;
    this->loop_.quit();
    on_error_(error);
}

void Acceptor::handle_event(std::uint32_t events) {
    if(this->state_ == State::Failed) {
        this->loop_.quit();
        return ;
    }

    if(this->state_ != State::Listening) {
        return ;
    }

    if(events & (EPOLLERR | EPOLLHUP)) {
        int error = 0;
        socklen_t length = sizeof(error);
        if(::getsockopt(listener_.get(), SOL_SOCKET, SO_ERROR, &error, &length) == -1) {
            error = errno;
        } else if(length != sizeof(error) || error == 0) {
            error = EIO;
        }
        fail(error);
        return;
    }

    if(!(events & EPOLLIN)) {
        return;
    }

    for (std::size_t attempt = 0; attempt < kMaxAcceptAttemptsPerEvent; ++attempt) {
        sockaddr_in peer{};
        socklen_t length = sizeof(peer);
        const int fd = ::accept4(listener_.get(), reinterpret_cast<sockaddr*>(&peer), &length,
                                 SOCK_NONBLOCK | SOCK_CLOEXEC);
        if (fd >= 0) {
            UniqueFd connection(fd);
            on_connection_(std::move(connection), peer);
            continue;
        }
        const int error = errno;
        if (error == EINTR || error == ECONNABORTED || error == ENETDOWN ||
            error == EPROTO || error == ENOPROTOOPT || error == EHOSTDOWN ||
            error == ENONET || error == EHOSTUNREACH || error == EOPNOTSUPP ||
            error == ENETUNREACH) {
            continue;
        }
        if (error == EAGAIN || error == EWOULDBLOCK) return;
        fail(error);
        return;
    }
}


