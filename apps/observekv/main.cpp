#include "aegisio/resp_parser.h"
#include "aegisio/tcp_server.h"
#include "kv_store.h"

#include <array>
#include <cerrno>
#include <charconv>
#include <csignal>
#include <cstdio>
#include <iostream>
#include <limits>
#include <pthread.h>
#include <sys/signalfd.h>
#include <unistd.h>

namespace {
using namespace std::chrono_literals;

constexpr std::string_view protocol_error = "-ERR Protocol error\r\n";

// 不区分大小写的命令匹配
bool is_command(std::string_view input, std::string_view uppercase) {
    if (input.size() != uppercase.size()) return false;
    for (std::size_t i = 0; i < input.size(); ++i) {
        const char c = input[i];
        if ((c >= 'a' && c <= 'z' ? c - ('a' - 'A') : c) != uppercase[i]) return false;
    }
    return true;
}

// 发送 RESP 批量字符串
void bulk(TcpConnection& connection, std::string_view value) {
    /* 
        RESP 协议里, 批量字符串的格式是: $长度\r\n内容\r\n
        假如value = "hello", 最终发到网络上的字节流: $5\r\nhello\r\n
        前缀字符串prefix
    */
    const auto prefix = "$" + std::to_string(value.size()) + "\r\n";

    // 打包三段视图: prefix, value, "\r\n"
    const std::array<std::string_view, 3> parts{prefix, value, "\r\n"};
    
    // 将parts三部分按顺序发送出去
    (void)connection.send_parts(parts);
}

std::optional<KvStore::Clock::time_point> ttl(std::string_view unit, std::string_view text) {
    const bool seconds = is_command(unit, "EX");
    if (!seconds && !is_command(unit, "PX")) return std::nullopt;
    std::int64_t count = 0;
    const auto end = text.data() + text.size();
    const auto parsed = std::from_chars(text.data(), end, count);
    const auto now = KvStore::Clock::now();
    const auto room = std::chrono::duration_cast<std::chrono::milliseconds>(
        KvStore::Clock::time_point::max() - now).count();
    const int factor = seconds ? 1000 : 1;
    if (parsed.ec != std::errc{} || parsed.ptr != end || count <= 0 || count > room / factor)
        return std::nullopt;
    return now + std::chrono::milliseconds(count * factor);
}

void execute(TcpConnection& conn, KvStore& store, const RespParser& parser, std::string_view frame) {
    const auto arg = [&](std::size_t i) { return parser.argument(frame, i); };
    const auto command = arg(0);
    const auto count = parser.argument_count();
    constexpr std::string_view arity = "-ERR wrong number of arguments\r\n";
    if (is_command(command, "PING")) {
        if (count == 2) bulk(conn, arg(1));
        else (void)conn.send(count == 1 ? "+PONG\r\n" : arity);
    } else if (is_command(command, "SET")) {
        if (count != 3 && count != 5) {
            (void)conn.send(arity);
            return;
        }
        const auto expiry = count == 5 ? ttl(arg(3), arg(4)) : std::nullopt;
        if (count == 5 && !expiry) {
            (void)conn.send("-ERR invalid expiry in SET\r\n");
            return;
        }
        store.set(arg(1), arg(2), expiry);
        (void)conn.send("+OK\r\n");
    } else if (is_command(command, "GET")) {
        if (count != 2) (void)conn.send(arity);
        else if (const auto value = store.get(arg(1))) bulk(conn, *value);
        else (void)conn.send("$-1\r\n");
    } else if (is_command(command, "INCR")) {
        if (count != 2) (void)conn.send(arity);
        else if (const auto value = store.increment(arg(1)))
            (void)conn.send(":" + std::to_string(*value) + "\r\n");
        else (void)conn.send("-ERR value is not an integer or out of range\r\n");
    } else if (is_command(command, "DEL") || is_command(command, "EXISTS")) {
        if (count < 2) {
            (void)conn.send(arity);
            return;
        }
        std::vector<std::string_view> keys;
        keys.reserve(count - 1);
        for (std::size_t i = 1; i < count; ++i) keys.push_back(arg(i));
        const auto found = store.count_keys(keys, is_command(command, "DEL"));
        (void)conn.send(":" + std::to_string(found) + "\r\n");
    } else {
        (void)conn.send("-ERR unknown command\r\n");
    }
}

void message(TcpConnection& conn, Buffer& input, KvStore& store, std::size_t frame_limit) {
    auto* parser = std::any_cast<RespParser>(&conn.context());
    if (!parser) parser = &conn.context().emplace<RespParser>(frame_limit);
    for (int i = 0; i < 64 && input.readable_bytes(); ++i) {
        const auto bytes = input.peek();
        const auto status = parser->parse(bytes);
        if (status == RespParser::Result::NeedMore) return;
        if (status == RespParser::Result::Invalid) {
            (void)conn.send(protocol_error);
            conn.close_after_flush();
            return;
        }

        const auto started = EventLoop::Clock::now();
        execute(conn, store, *parser, bytes);
        conn.record_request(EventLoop::Clock::now() - started);
        if (!input.consume(parser->frame_size())) std::terminate();
        parser->reset();
        if (!conn.can_process_input()) return;
    }
    if (input.readable_bytes()) conn.continue_input();
}

struct Config {
    std::size_t port = 6380;
    std::size_t shards = 16;
    std::size_t frame_limit = 256 * 1024;
    TcpServer::Options tcp;
};

bool configure(int argc, char** argv, Config& config) {
    for (int i = 1; i < argc; ++i) {
        const std::string_view flag(argv[i]);
        if (flag == "--reuse-port") {
            config.tcp.reuse_port = true;
            continue;
        }
        if (i + 1 == argc) return false;
        const std::string_view text(argv[++i]);
        std::size_t value;
        const auto end = text.data() + text.size();
        const auto parsed = std::from_chars(text.data(), end, value);
        if (parsed.ec != std::errc{} || parsed.ptr != end) return false;
        if (flag == "--port") config.port = value;
        else if (flag == "--workers") config.tcp.workers = value;
        else if (flag == "--shards") config.shards = value;
        else if (flag == "--frame-limit") config.frame_limit = value;
        else if (flag == "--buffer-limit") config.tcp.buffer_limit = value;
        else if (flag == "--max-connections") config.tcp.max_connections = value;
        else if (flag == "--high-water") config.tcp.high_water = value;
        else if (flag == "--low-water") config.tcp.low_water = value;
        else if (flag == "--buffer-budget") config.tcp.buffer_budget = value;
        else if (flag == "--send-buffer" && value <= std::numeric_limits<int>::max())
            config.tcp.socket_send_buffer = static_cast<int>(value);
        else return false;
    }
    return config.port <= 65535 && config.tcp.workers <= 64 &&
           config.shards && config.shards <= 64 && config.frame_limit >= 10 &&
           config.frame_limit <= config.tcp.buffer_limit;
}

void print_histogram(const LatencyHistogram& histogram) {
    std::cout << "{\"samples\":" << histogram.samples();
    for (auto percent : {50, 95, 99}) {
        std::cout << ",\"p" << percent << "_us\":";
        if (const auto value = histogram.percentile(percent)) std::cout << *value;
        else if (histogram.samples()) std::cout << "\">" << LatencyHistogram::kMaxFiniteUs << "\"";
        else std::cout << "null";
    }
    std::cout << '}';
}

void print_snapshot(const MetricsSnapshot& snapshot) {
    std::cout << "{\"connections_opened\":" << snapshot.connections_opened
              << ",\"connections_active\":" << snapshot.connections_active
              << ",\"bytes_read\":" << snapshot.bytes_read
              << ",\"bytes_written\":" << snapshot.bytes_written
              << ",\"read_pauses\":" << snapshot.read_pauses
              << ",\"read_resumes\":" << snapshot.read_resumes
              << ",\"requests\":";
    print_histogram(snapshot.requests);
    std::cout << ",\"loop_lag\":";
    print_histogram(snapshot.loop_lag);
    std::cout << '}';
}

void print_metrics(const TcpServer& server) {
    const auto samples = server.per_loop_metrics();
    MetricsSnapshot global;
    for (const auto& sample : samples) global.merge(sample);
    std::cout << "metrics {\"buffer_bytes\":" << server.buffer_bytes()
              << ",\"allocation_denials\":" << server.allocation_denials()
              << ",\"connection_rejections\":" << server.connection_rejections()
              << ",\"global\":";
    print_snapshot(global);
    std::cout << ",\"loops\":[";
    for (std::size_t i = 0; i < samples.size(); ++i) {
        if (i) std::cout << ',';
        print_snapshot(samples[i]);
    }
    std::cout << "]}" << std::endl;
}
} // namespace

int main(int argc, char** argv) {
    Config config;
    if (!configure(argc, argv, config)) {
        std::cerr << "Usage: observekv [--port PORT] [--workers N] [--reuse-port] [--shards N]"
                     " [--frame-limit BYTES] [--buffer-limit BYTES] [--max-connections N]"
                     " [--high-water BYTES] [--low-water BYTES] [--buffer-budget BYTES] [--send-buffer BYTES]\n";
        return 2;
    }
    sigset_t signals;
    ::sigemptyset(&signals);
    ::sigaddset(&signals, SIGTERM);
    ::sigaddset(&signals, SIGINT);
    ::sigaddset(&signals, SIGUSR1);
    if (const int error = ::pthread_sigmask(SIG_BLOCK, &signals, nullptr)) {
        errno = error;
        std::perror("pthread_sigmask");
        return 1;
    }
    UniqueFd signal_fd(::signalfd(-1, &signals, SFD_NONBLOCK | SFD_CLOEXEC));
    if (!signal_fd.valid()) {
        std::perror("signalfd");
        return 1;
    }

    KvStore store(config.shards);
    EventLoop loop;
    Channel signal_channel(signal_fd.get());
    signal_channel.set_events(EPOLLIN);
    config.tcp.on_eof = [](TcpConnection& connection, Buffer& input) {
        if (input.readable_bytes()) (void)connection.send(protocol_error);
    };
    TcpServer server(loop, [&](TcpConnection& connection, Buffer& input) {
        message(connection, input, store, config.frame_limit);
    }, config.tcp);
    signal_channel.set_callback([&](std::uint32_t) {
        signalfd_siginfo info{};
        if (::read(signal_fd.get(), &info, sizeof(info)) != sizeof(info)) return;
        if (info.ssi_signo == SIGUSR1) print_metrics(server);
        else loop.quit();
    });
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    address.sin_port = htons(static_cast<std::uint16_t>(config.port));
    if (!loop.add_channel(signal_channel) || !server.start(address)) {
        std::perror("ObserveKV startup");
        return 1;
    }

    std::function<void()> expire = [&] {
        store.expire_due(64);
        loop.run_at(EventLoop::Clock::now() + 100ms, expire);
    };
    loop.run_at(EventLoop::Clock::now() + 100ms, expire);
    std::cout << "listening on 127.0.0.1:" << ntohs(server.local_address().sin_port) << std::endl;

    const bool ran = loop.loop();
    const int loop_error = ran ? 0 : errno;
    if (!server.stop() || !loop.remove_channel(signal_channel)) {
        std::perror("ObserveKV shutdown");
        return 1;
    }
    print_metrics(server);
    if (const int error = server.error() ? server.error() : loop_error) {
        errno = error;
        std::perror("ObserveKV");
        return 1;
    }
}
