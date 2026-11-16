#include "aegisio/unique_fd.h"
#include "aegisio/channel.h"
#include "aegisio/event_loop.h"
#include "aegisio/acceptor.h"

#include<cerrno>
#include<csignal>
#include<cstdio>
#include<iostream>
#include<netinet/in.h>
#include<sys/socket.h>
#include<unistd.h>
#include<cstring>
#include<unordered_map>
#include<sys/epoll.h>
#include<string>
#include<memory>
#include <utility> // std::move

// The struct represents the state object maintained by the server for this client connection
struct Client {
    explicit Client(UniqueFd connection) : fd(std::move(connection)), channel(fd.get()) {

    }

    UniqueFd fd;
    Channel channel;
    std::string output; // data waiting echo
    std::size_t sent = 0; // The number of bytes successfully written to the socket in the output
    bool is_read_EOF = false;
    bool closing = false;
};

using ClientMap = std::unordered_map<int, std::unique_ptr<Client>>;

// std::unordered_map<int, std::unique_ptr<Client>> clients;

bool read_from_client(Client& client) {
    while(1) {
        char buffer[1024];
        ssize_t n = ::read(client.fd.get(), buffer, sizeof(buffer));
        if(n > 0) {
            client.output.append(buffer, static_cast<size_t>(n));
            continue;
        }
        if(n == 0) {
            client.is_read_EOF = true;
            return true;
        }
        if(errno == EINTR) {
            continue;
        }
        if(errno == EAGAIN || errno == EWOULDBLOCK) {
            return true;
        }

        std::perror("read");
        return false;
    }
} 

bool write_to_client(Client& client) {
    while(client.sent < client.output.size()) {
        ssize_t n = ::write(client.fd.get(), client.output.data() + client.sent, client.output.size() - client.sent);
        if(n > 0) {
            client.sent += static_cast<size_t>(n);
            continue;
        }
        if(n == 0) {
            std::cerr << "write returned 0\n";
            return false;
        }
        if(errno == EINTR) {
            continue;
        }
        if(errno == EAGAIN || errno == EWOULDBLOCK) {
            return true;
        }
        std::perror("write");
        return false;
    }
    client.output.clear();
    client.sent = 0;
    return true;
}

// Request to close a client after the current event batch.
void request_close(EventLoop& loop, ClientMap& clients, int fd, bool& server_failed) {
    // find fd
    auto it = clients.find(fd);
    if(it == clients.end()) {
        return;
    }

    if(it->second->closing) {
        return;
    }

    it->second->closing = true;
    // Request to close a client after the current event batch
    if(!loop.defer_after_batch([&loop, &clients, &server_failed, fd]() {
        // Look up the client again when cleanup runs
        auto pos = clients.find(fd);
        if(pos == clients.end()) {
            return;
        }

        // Remove its Channel from EventLoop first
        if(!loop.remove_channel(pos->second->channel)) {
            std::perror("remove_channel");
            server_failed = true;
            loop.quit();
            return;
        }

        // Destroy Client only after removal succeeds.
        clients.erase(pos);
    })) {
        // handle failure to enqueue cleanup
        std::perror("defer_after_batch");
        server_failed = true;
        loop.quit();
    }
}

int main() {
    if(std::signal(SIGPIPE, SIG_IGN) == SIG_ERR) {
        std::perror("signal");
        return 1;
    }
    
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(19090);
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);

    ClientMap clients;
    std::unique_ptr<Acceptor> acceptor;
    bool server_failed = false;
    EventLoop loop;

    auto on_client_event = [&](int fd, std::uint32_t events) {
        // 1. 找到对应客户端
        auto it = clients.find(fd);

        if(it == clients.end()) {
            return;
        }

        Client& client = *it->second;

        // 2. 已决定关闭, 跳过后续业务
        if(client.closing) {
            return;
        }

        // 3. 处理错误事件
        if(events & EPOLLERR) {
            std::cerr << "client error: fd = " << fd << '\n';
            request_close(loop, clients, fd, server_failed);
            return;
        }

        // 4. 处理可读或挂断事件
        if((events & (EPOLLIN | EPOLLHUP)) && !client.is_read_EOF) {
            if(!read_from_client(client)) {
                request_close(loop, clients, fd, server_failed);
                return;
            }
        }

        // 5. 处理可写事件
        if(events & EPOLLOUT) {
            if(!write_to_client(client)) {
                request_close(loop, clients, fd, server_failed);
                return;
            }
        }

        // 6. 对方不再发送，而且回复已经发完
        if(client.is_read_EOF && client.sent == client.output.size()) {
            request_close(loop, clients, fd, server_failed);
            return;
        }

        // 7. 重新计算需要关注的事件
        std::uint32_t wanted_events = 0;

        if(!client.is_read_EOF) {
            wanted_events |= EPOLLIN;
        }

        if(client.sent < client.output.size()) {
            wanted_events |= EPOLLOUT;
        }

        // 8. 将关注事件同步给EventLoop
        client.channel.set_events(wanted_events);

        if(!loop.update_channel(client.channel)) {
            std::perror("update_channel client");
            request_close(loop, clients, fd, server_failed);
        }
    };

    if(!loop.valid()) {
        std::perror("EventLoop");
        return 1;
    }

    acceptor = Acceptor::create(loop, address, [&](UniqueFd connection, sockaddr_in peer) {
        (void)peer;
        if(server_failed) {
            return;
        }

        // 1. 保存新连接的 fd
        const int accepted_fd = connection.get();

        // 2. 把连接所有权交给 Client
        auto client = std::make_unique<Client>(std::move(connection));

        // 3. 为新客户端准备 Channel
        client->channel.set_events(EPOLLIN);
        client->channel.set_callback([&, accepted_fd](std::uint32_t events) {
            on_client_event(accepted_fd, events);
        });

        // 4. 将 Client 放进拥有者容器
        auto [it, inserted] = clients.emplace(accepted_fd, std::move(client));

        if(!inserted) {
            std::cerr << "duplicate client fd\n";
            server_failed = true;
            loop.quit();
            return;
        }

        // 5. 延迟到当前事件批次结束后登记
        if(!loop.defer_after_batch([&, accepted_fd]() {
            auto pos = clients.find(accepted_fd);

            if(pos == clients.end()) {
                return;
            }

            // Client 尚未登记, 可直接释放
            if(server_failed || pos->second->closing) {
                clients.erase(pos);
                return;
            }

            if(!loop.add_channel(pos->second->channel)) {
                std::perror("add_channel client");
                clients.erase(pos);
                server_failed = true;
                loop.quit();
                return;
            }

            std::cout << "client connected fd = " << accepted_fd << '\n'; 
        })) {
            std::perror("defer add_channel");
            clients.erase(it);
            server_failed = true;
            loop.quit();
        }
    }, 

        // Acceptor 遇到致命错误时执行
        [&](int error) {
            std::cerr << "acceptor: " << std::strerror(error) << '\n';
            server_failed = true;
        }
    );

    // 检查 Acceptor 创建结果
    if (!acceptor) {
        std::perror("Acceptor::create");
        return 1;
    }

    // 注册监听 Channel
    if (!acceptor->start()) {
        std::perror("Acceptor::start");
        return 1;
    }
    std::cout << "listening on 127.0.0.1:19090" << std::endl;

    // 由 EventLoop 开始处理事件
    const bool loop_ok = loop.loop();
    
    // 保存Loop的错误码
    const int loop_errno = loop_ok ? 0: errno;

    // Loop 结束后移除监听 Channel
    const bool stop_ok = acceptor->stop();
    const int stop_errno = stop_ok ? 0 : errno;

    if (!loop_ok) {
        errno = loop_errno;
        std::perror("EventLoop::loop");
    }

    if (!stop_ok) {
        errno = stop_errno;
        std::perror("Acceptor::stop");
    }

    if (!loop_ok || !stop_ok || server_failed) {
        return 1;
    }

    return 0;
}