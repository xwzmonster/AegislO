#ifndef AEGISIO_ACCEPTOR_H
#define AEGISIO_ACCEPTOR_H

#include "aegisio/channel.h"
#include "aegisio/unique_fd.h"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <netinet/in.h>

class EventLoop;

class Acceptor {
public:
    using NewConnectionCallback = std::function<void(UniqueFd, sockaddr_in)>;
    using ErrorCallback = std::function<void(int)>;
    static constexpr std::size_t kMaxAcceptAttemptsPerEvent = 64;

    static std::unique_ptr<Acceptor> create(EventLoop& loop, const sockaddr_in& address, NewConnectionCallback on_connection, ErrorCallback on_error, int backlog = 16);
    static std::unique_ptr<Acceptor> create_reuse_port(EventLoop& loop, const sockaddr_in& address,
        NewConnectionCallback on_connection, ErrorCallback on_error, int backlog);

    ~Acceptor() = default;
    Acceptor(const Acceptor&) = delete;
    Acceptor& operator=(const Acceptor&) = delete;
    Acceptor(Acceptor&&) = delete;
    Acceptor& operator=(Acceptor&&) = delete;

    [[nodiscard]] bool start();
    [[nodiscard]] bool stop(); // Registered listeners cannot stop during dispatch.
    bool listening() const noexcept;
    int fd() const noexcept; // Borrowed; callers must not close or re-register it.
    sockaddr_in local_address() const noexcept;

private:
    enum class State { Ready, Listening, Failed, Stopped };
    static std::unique_ptr<Acceptor> bind_listener(EventLoop&, const sockaddr_in&,
        NewConnectionCallback, ErrorCallback, int backlog, bool reuse_port);
    Acceptor(EventLoop& loop, UniqueFd listener, sockaddr_in address, NewConnectionCallback on_connection, ErrorCallback on_error);
    void handle_event(std::uint32_t events);
    void fail(int error);

    EventLoop& loop_;
    UniqueFd listener_;
    Channel channel_;
    sockaddr_in local_address_{};
    NewConnectionCallback on_connection_;
    ErrorCallback on_error_;
    State state_ = State::Ready;
};

#endif
