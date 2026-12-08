#ifndef AEGISIO_TCP_SERVER_H
#define AEGISIO_TCP_SERVER_H

#include "aegisio/acceptor.h"
#include "aegisio/buffer_budget.h"
#include "aegisio/event_loop_thread_pool.h"
#include "aegisio/tcp_connection.h"

#include <atomic>
#include <memory>
#include <optional>
#include <unordered_map>

// Start and stop on the listener loop's thread, outside event dispatch.
// Callbacks can run concurrently when workers are enabled.
class TcpServer {
public:
    struct Options {
        std::size_t buffer_limit = Buffer::kDefaultMaxBytes;
        std::size_t max_connections = 1024;
        std::chrono::seconds drain_timeout{5};
        int backlog = 128;
        std::size_t workers = 0;
        bool reuse_port = false;
        TcpConnection::MessageCallback on_eof;
        std::optional<std::size_t> high_water;
        std::optional<std::size_t> low_water;
        std::size_t buffer_budget = 64 * 1024 * 1024;
        int socket_send_buffer = 0; // 0 leaves TCP autotuning at its system default.
    };

    TcpServer(EventLoop& loop, TcpConnection::MessageCallback message, Options options);
    ~TcpServer();
    TcpServer(const TcpServer&) = delete;
    TcpServer& operator=(const TcpServer&) = delete;

    [[nodiscard]] bool start(const sockaddr_in& address);
    [[nodiscard]] bool stop();
    sockaddr_in local_address() const noexcept;
    int error() const noexcept { return error_.load(); }
    // Call from the listener thread. After stop(), the final worker data is retained.
    std::vector<MetricsSnapshot> per_loop_metrics() const;
    std::size_t buffer_bytes() const noexcept { return buffer_budget_.used(); }
    std::size_t allocation_denials() const noexcept { return buffer_budget_.denied(); }
    std::size_t connection_rejections() const noexcept { return rejected_.load(std::memory_order_relaxed); }

private:
    struct LoopState {
        explicit LoopState(EventLoop& owner) : loop(owner) {}
        EventLoop& loop;
        std::unique_ptr<Acceptor> listener;
        std::unordered_map<int, std::unique_ptr<TcpConnection>> connections;
    };

    bool listen(std::unique_ptr<Acceptor>& listener, EventLoop& loop,
                const sockaddr_in& address, LoopState* local);
    void accept(UniqueFd socket, LoopState* local);
    void attach(UniqueFd socket, LoopState& target);
    bool remove(LoopState& state, int fd);
    void fail(int error);

    EventLoop& loop_;
    TcpConnection::MessageCallback message_;
    Options options_;
    BufferBudget buffer_budget_;
    TcpConnection::Limits limits_{};
    std::unique_ptr<EventLoopThreadPool> pool_;
    std::vector<std::unique_ptr<LoopState>> states_;
    std::unique_ptr<Acceptor> acceptor_;
    sockaddr_in local_address_{};
    std::size_t next_worker_ = 0;
    std::atomic_size_t connections_{0};
    std::atomic_size_t rejected_{0};
    std::atomic_int error_{0};
    std::vector<MetricsSnapshot> stopped_metrics_;
};

#endif
