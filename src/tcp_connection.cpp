#include "aegisio/tcp_connection.h"
#include "aegisio/event_loop.h"

#include <algorithm>
#include <cassert>
#include <cerrno>
#include <exception>
#include <new>
#include <sys/epoll.h>
#include <sys/socket.h>
#include <unistd.h>
#include <utility>

TcpConnection::TcpConnection(EventLoop& loop, UniqueFd fd, const MessageCallback& message,
    const MessageCallback& on_eof, std::function<void(int)> on_close,
    Limits limits, std::pmr::memory_resource& budget)
    : loop_(loop), fd_(std::move(fd)), channel_(fd_.get()),
      input_(limits.buffer, budget), output_(limits.buffer, budget), on_message_(message), on_eof_(on_eof),
      on_close_(std::move(on_close)), limits_(limits) {
    assert(fd_.valid());
    this->channel_.set_events(wanted_events());
    this->channel_.set_callback([this](uint32_t events) {
        this->handle_event(events);
    });
}

std::size_t TcpConnection::pending_bytes() const noexcept {
    return output_.readable_bytes();
}

TcpConnection::~TcpConnection() {
    if (drain_timer_) loop_.cancel_timer(drain_timer_);
    if (input_timer_) loop_.cancel_timer(input_timer_);
}

bool TcpConnection::send(std::string_view bytes) {
    return send_parts(std::span(&bytes, 1));
}

bool TcpConnection::send_parts(std::span<const std::string_view> parts) {
    if (state_ != State::Open) {
        errno = EPIPE;
        return false;
    }
    try {
        if (output_.append_parts(parts)) {
            if (!read_paused_ && pending_bytes() >= limits_.high_water) {
                read_paused_ = true;
                loop_.metrics().read_pauses.fetch_add(1, std::memory_order_relaxed);
            }
            return true;
        }
    } catch (const std::bad_alloc&) {
        // Socket-level failure: release this connection's reservations at batch end.
    }
    request_close(ENOBUFS);
    errno = ENOBUFS;
    return false;
}

void TcpConnection::record_request(EventLoop::Clock::duration elapsed) noexcept {
    loop_.metrics().requests.record(elapsed);
}

void TcpConnection::shutdown_write() {
    if (state_ == State::Open) {
        state_ = State::Draining;
        const auto now = Clock::now();
        const auto room = std::chrono::duration_cast<std::chrono::seconds>(
            Clock::time_point::max() - now);
        const auto deadline = limits_.drain_timeout > room ? Clock::time_point::max() : now + limits_.drain_timeout;
        drain_timer_ = loop_.run_at(deadline, [this] {
            drain_timer_ = 0;
            request_close(ETIMEDOUT);
        });
    }
}

void TcpConnection::close() {
    request_close(0);
}

void TcpConnection::close_after_flush() {
    input_ended_ = true;
    shutdown_write();
}

void TcpConnection::continue_input() {
    if (input_timer_ || !can_process_input()) return;
    input_timer_ = loop_.run_at(Clock::now(), [this] {
        input_timer_ = 0;
        if (!can_process_input()) return;
        on_message_(*this, input_);
        finish_io();
    });
}

void TcpConnection::request_close(int error) {
    if (state_ == State::Closing) return;
    state_ = State::Closing;
    on_close_(error); // Server 将 DEL 和销毁排到批末；返回后 this 仍存活
}

void TcpConnection::read_once() {
    char chunk[16 * 1024];
    // 只取缓冲区剩余空间；满时额外探读一个字节，区分 EOF 与真正超限。
    const auto room = input_.max_bytes() - input_.readable_bytes();
    const std::size_t size = room == 0 ? 1 : std::min(room, sizeof(chunk));
    ssize_t n;
    do {
        n = ::read(fd_.get(), chunk, size);
    } while (n < 0 && errno == EINTR);
    if (n > 0) {
        const auto count = static_cast<std::size_t>(n);
        loop_.metrics().bytes_read.fetch_add(count, std::memory_order_relaxed);
        bool appended;
        try {
            appended = input_.append({chunk, count});
        } catch (const std::bad_alloc&) {
            request_close(ENOBUFS);
            return;
        }
        if (!appended) {
            request_close(EMSGSIZE);
            return;
        }
        on_message_(*this, input_);
    } else if (n == 0) {
        input_ended_ = true;
        if (on_eof_) on_eof_(*this, input_);
        shutdown_write();
    } else if (errno != EAGAIN && errno != EWOULDBLOCK) {
        request_close(errno);
    }
}

void TcpConnection::write_once(bool full_hangup) {
    const auto bytes = output_.peek();
    ssize_t n;
    do {
        n = ::send(fd_.get(), bytes.data(), bytes.size(), MSG_NOSIGNAL);
    } while (n < 0 && errno == EINTR);
    if (n > 0) {
        const auto count = static_cast<std::size_t>(n);
        loop_.metrics().bytes_written.fetch_add(count, std::memory_order_relaxed);
        if (!output_.consume(count)) std::terminate();
        if (read_paused_ && pending_bytes() <= limits_.low_water) {
            read_paused_ = false;
            loop_.metrics().read_resumes.fetch_add(1, std::memory_order_relaxed);
            if (can_process_input() && input_.readable_bytes() && !input_timer_) on_message_(*this, input_);
        }
    } else if (n == 0) {
        request_close(EIO);
    } else if (errno != EAGAIN && errno != EWOULDBLOCK) {
        request_close(errno);
    } else if (full_hangup) {
        // HUP 始终上报；双方已挂断且发送无进展时结束连接，避免空转。
        request_close(EPIPE);
    }
}

std::uint32_t TcpConnection::wanted_events() const noexcept {
    const std::uint32_t read_events = input_ended_ || input_timer_ || read_paused_ ? 0 : EPOLLIN | EPOLLRDHUP;
    return read_events | (pending_bytes() ? static_cast<std::uint32_t>(EPOLLOUT) : 0);
}

void TcpConnection::finish_io() {
    if (state_ == State::Closing) return;
    if (state_ == State::Draining && pending_bytes() == 0) {
        int rc;
        do {
            rc = ::shutdown(fd_.get(), SHUT_WR);
        } while (rc < 0 && errno == EINTR);
        if (rc < 0) {
            request_close(errno);
            return;
        }
        state_ = State::WriteShut;
        loop_.cancel_timer(drain_timer_);
        drain_timer_ = 0;
    }
    if (input_ended_ && state_ == State::WriteShut) {
        close();
        return;
    }
    const auto wanted = wanted_events();
    if (wanted != channel_.events()) {
        channel_.set_events(wanted);
        if (!loop_.update_channel(channel_)) request_close(errno);
    }
}

void TcpConnection::handle_event(std::uint32_t events) {
    if (state_ == State::Closing) return;
    if (events & EPOLLERR) {
        int error = 0;
        socklen_t len = sizeof(error);
        if (::getsockopt(fd_.get(), SOL_SOCKET, SO_ERROR, &error, &len) < 0)
            error = errno;
        request_close(error ? error : EIO);
        return;
    }
    if (!input_ended_ && !input_timer_ && !read_paused_ &&
        (events & (EPOLLIN | EPOLLRDHUP | EPOLLHUP))) read_once();
    if (state_ == State::Closing) return;
    if (pending_bytes() && (events & (EPOLLOUT | EPOLLHUP)))
        write_once((events & EPOLLHUP) != 0);
    finish_io();
}
