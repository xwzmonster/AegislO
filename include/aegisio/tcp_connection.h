#ifndef AEGISIO_TCP_CONNECTION_H
#define AEGISIO_TCP_CONNECTION_H

#include "aegisio/buffer.h"
#include "aegisio/channel.h"
#include "aegisio/event_loop.h"
#include "aegisio/unique_fd.h"

#include <chrono>
#include <any>
#include <functional>
#include <string_view>

class TcpServer;

// 固定归属一个 Loop，业务只在本连接的消息回调中借用连接和输入 Buffer。
class TcpConnection {
public:
    using MessageCallback = std::function<void(TcpConnection&, Buffer&)>;
    TcpConnection(const TcpConnection&) = delete;
    TcpConnection& operator=(const TcpConnection&) = delete;
    ~TcpConnection();

    [[nodiscard]] bool send(std::string_view bytes); // 成功表示已复制进有界发送队列
    [[nodiscard]] bool send_parts(std::span<const std::string_view> parts);
    void shutdown_write();                          // 排空后半关闭; 仍可读
    void close();                                   // 放弃待发数据, 批末移除
    void close_after_flush();                       // 停止读，发送已排队回复后关闭
    void continue_input();                          // 下一轮处理尚在 Buffer 中的请求
    std::any& context() noexcept { return context_; }
    bool can_process_input() const noexcept { return state_ == State::Open && !input_ended_ && !read_paused_; }
    void record_request(EventLoop::Clock::duration elapsed) noexcept;
    std::size_t pending_bytes() const noexcept;

private:
    friend class TcpServer;
    using Clock = std::chrono::steady_clock;
    enum class State { Open, Draining, WriteShut, Closing };

    struct Limits {
        std::size_t buffer;
        std::size_t high_water;
        std::size_t low_water;
        std::chrono::seconds drain_timeout;
    };
    TcpConnection(EventLoop&, UniqueFd, const MessageCallback&, const MessageCallback& on_eof,
                  std::function<void(int)> on_close, Limits, std::pmr::memory_resource&);
    void handle_event(std::uint32_t events);
    void read_once();
    void write_once(bool full_hangup);
    void finish_io();
    void request_close(int error);
    std::uint32_t wanted_events() const noexcept;

    EventLoop& loop_;
    UniqueFd fd_;
    Channel channel_; // 借用 fd_；析构顺序先 Channel 后 fd
    Buffer input_;
    Buffer output_;
    const MessageCallback& on_message_;
    const MessageCallback& on_eof_;
    std::function<void(int)> on_close_;
    State state_ = State::Open;
    bool input_ended_ = false;
    bool read_paused_ = false;
    Limits limits_;
    EventLoop::TimerId drain_timer_ = 0;
    EventLoop::TimerId input_timer_ = 0;
    std::any context_;
};

#endif
