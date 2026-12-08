#include "aegisio/tcp_server.h"

#include <algorithm>
#include <cerrno>
#include <cstdlib>
#include <iostream>
#include <mutex>
#include <set>
#include <string>
#include <sys/socket.h>
#include <unistd.h>

namespace {
EventLoop* running_loop = nullptr;
const std::string reply(16384, 'r');
std::size_t sent = 0;
int writes = 0;

void require(bool value, const char* what) {
    if (!value) {
        std::cerr << what << " (errno=" << errno << ")\n";
        std::exit(1);
    }
}

UniqueFd connect_to(sockaddr_in address, int receive_buffer = 0) {
    UniqueFd socket(::socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0));
    require(socket.valid(), "client socket");
    const timeval timeout{2, 0};
    require(::setsockopt(socket.get(), SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout)) == 0,
            "socket timeout");
    if (receive_buffer) {
        require(::setsockopt(socket.get(), SOL_SOCKET, SO_RCVBUF, &receive_buffer, sizeof(receive_buffer)) == 0,
                "client receive window");
    }
    require(::connect(socket.get(), reinterpret_cast<sockaddr*>(&address), sizeof(address)) == 0,
            "connect");
    return socket;
}
}

extern "C" ssize_t __real_send(int, const void*, size_t, int);
extern "C" ssize_t __wrap_send(int fd, const void* data, size_t size, int flags) {
    require((flags & MSG_NOSIGNAL) != 0, "SIGPIPE suppression");
    if (!running_loop) return __real_send(fd, data, size, flags);
    if (++writes == 1) {
        errno = EAGAIN;
        return -1;
    }
    // Force real short writes independently of OS TCP autotuning.
    const ssize_t result = __real_send(fd, data, std::min<std::size_t>(size, 777), flags);
    if (result > 0) sent += static_cast<std::size_t>(result);
    if (sent == reply.size()) running_loop->quit();
    return result;
}

void test_workers(bool reuse_port) {
    EventLoop loop;
    std::mutex mutex;
    std::set<std::thread::id> seen;
    TcpServer::Options options;
    options.workers = 2;
    options.reuse_port = reuse_port;
    TcpServer server(loop, [&](TcpConnection& connection, Buffer& input) {
        {
            std::lock_guard lock(mutex);
            seen.insert(std::this_thread::get_id());
        }
        require(connection.send(input.peek()), "worker echo");
        input.clear();
    }, options);
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    require(server.start(address), "start worker listeners");
    std::jthread client([&] {
        for (int i = 0; i < 16; ++i) {
            auto socket = connect_to(server.local_address());
            require(::write(socket.get(), "w", 1) == 1, "send to worker");
            char received;
            require(::read(socket.get(), &received, 1) == 1 && received == 'w', "receive from worker");
        }
        loop.quit();
    });
    require(loop.run_worker(), "run listener loop");
    client.join();
    require(server.stop() && !server.error(), "worker shutdown and join");
    require(!seen.empty() && !seen.contains(std::this_thread::get_id()), "callbacks belong to workers");
    require(reuse_port || seen.size() == 2, "round robin reaches both workers");
}

void test_drain_timeout() {
    using namespace std::chrono_literals;
    EventLoop loop;
    const std::string large_reply(512 * 1024, 'd');
    TcpServer::Options options;
    options.socket_send_buffer = 8192;
    options.drain_timeout = 1s;
    bool requested = false;
    TcpServer server(loop, [&](TcpConnection& connection, Buffer& input) {
        require(!requested && input.peek() == "d", "one drain request");
        requested = true;
        require(connection.send(large_reply), "queue large drain reply");
        connection.close_after_flush();
        loop.run_at(EventLoop::Clock::now() + 1250ms, [&] { loop.quit(); });
    }, options);
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    require(server.start(address), "start drain timeout test");
    auto client = connect_to(server.local_address(), 8192);
    require(::write(client.get(), "d", 1) == 1, "request reply and stop reading");
    require(loop.loop() && !server.error(), "run drain deadline");
    const auto result = server.per_loop_metrics().front();
    require(requested && result.bytes_written > 0 && result.bytes_written < large_reply.size(),
            "TCP window kept drain blocked");
    require(result.connections_active == 0 && server.buffer_bytes() == 0,
            "deadline closed connection and returned buffer budget");
    require(server.stop(), "stop server after drain timeout");
}

int main() {
    EventLoop loop;
    running_loop = &loop;
    int close_calls = 0;
    TcpServer server(loop, [&](TcpConnection& conn, Buffer& input) {
        if (input.peek() == "x") {
            ++close_calls;
            conn.close();
            conn.close();
            require(!conn.send("discard") && errno == EPIPE, "closed connection cannot send");
            return;
        }
        require(input.peek() == "r", "request bytes");
        input.clear();
        require(conn.send(reply), "queue response");
        conn.shutdown_write();
        conn.shutdown_write();
    }, {});
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    require(server.start(address), "start server");
    auto first = connect_to(server.local_address());
    auto second = connect_to(server.local_address());
    require(::write(first.get(), "x", 1) == 1, "trigger reentrant close");
    require(::write(second.get(), "r", 1) == 1, "trigger reply");
    require(::shutdown(second.get(), SHUT_WR) == 0, "client half close");
    require(loop.loop() && !server.error(), "run TCP callbacks");
    char chunk[4096];
    require(close_calls == 1 && ::read(first.get(), chunk, 1) == 0, "close released socket");
    std::string received;
    for (;;) {
        const ssize_t n = ::read(second.get(), chunk, sizeof(chunk));
        require(n >= 0, "receive reply through EOF");
        if (n == 0) break;
        received.append(chunk, static_cast<std::size_t>(n));
    }
    require(writes > 2 && received == reply, "short writes resumed with exact reply");
    require(server.stop(), "clean stop");
    running_loop = nullptr;
    test_workers(false);
    test_workers(true);
    test_drain_timeout();
}
