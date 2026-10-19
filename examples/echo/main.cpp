#include "aegisio/io_utils.h"
#include "aegisio/unique_fd.h"
#include "aegisio/channel.h"
#include "aegisio/event_loop.h"

#include<cerrno>
#include<csignal>
#include<cstdio>
#include<iostream>
#include<netinet/in.h>
#include<sys/socket.h>
#include<unistd.h>
#include<string.h>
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
    UniqueFd listener(::socket(AF_INET, SOCK_STREAM, 0));
    if(!listener.valid()) {
        std::perror("socket");
        return 1;
    }
    if(!set_nonblocking(listener.get())) {
        std::perror("set_nonblocking");
        return 1;
    }

    int reuse = 1;
    if(::setsockopt(listener.get(), SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse)) == -1) {
        std::perror("setsockopt");
        return 1;
    }

    struct sockaddr_in address;
    memset(&address, 0, sizeof(address));
    address.sin_family = AF_INET;
    address.sin_port = htons(19090);
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);

    if(::bind(listener.get(), (struct sockaddr*)&address, sizeof(address)) < 0) {
        std::perror("bind");
        return 1;
    }

    if(::listen(listener.get(), 16) == -1) {
        perror("listen");
        return 1;
    }

    ClientMap clients;
    Channel listener_channel(listener.get());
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

    listener_channel.set_events(EPOLLIN);

    listener_channel.set_callback([&](std::uint32_t events) {
        if(events & (EPOLLERR | EPOLLHUP)) {
            std::cerr << "listener error\n";
            server_failed = true;
            loop.quit();
            return;
        }

        if(!(events & EPOLLIN)) {
            return;
        }

        while(true) {
            sockaddr_in client_addr{};
            socklen_t len = sizeof(client_addr);

            int acceptfd = ::accept(listener.get(), reinterpret_cast<sockaddr*>(&client_addr), &len);

            if(acceptfd >= 0) {
                UniqueFd connection(acceptfd);

                if(!set_nonblocking(connection.get())) {
                    std::perror("set_nonblocking client");
                    continue;
                }

                auto client = std::make_unique<Client>(std::move(connection));

                client->channel.set_events(EPOLLIN);

                client->channel.set_callback([&, acceptfd](std::uint32_t client_events) {
                    on_client_event(acceptfd, client_events);
                });

                auto [it, inserted] = clients.emplace(acceptfd, std::move(client));

                if(!inserted) {
                    std::cerr << "duplicate client fd\n";
                    server_failed = true;
                    loop.quit();
                    return;
                }

                if(!loop.defer_after_batch([&, acceptfd]() {
                    auto pos = clients.find(acceptfd);
                    if(pos == clients.end() || pos->second->closing) {
                        return;
                    }
                    if(!loop.add_channel(pos->second->channel)) {
                        std::perror("add_channel client");
                        clients.erase(pos);
                        server_failed = true;
                        loop.quit();
                        return;
                    }

                    std::cout << "client connected fd = " << acceptfd << '\n';
                })) {
                    std::perror("defer add_channel");
                    clients.erase(it);
                    server_failed = true;
                    loop.quit();
                    return;
                }
                continue;
            }
            if(errno == EINTR) {
                continue;
            }
            if(errno == EAGAIN || errno == EWOULDBLOCK) {
                break;
            }
            std::perror("accept");
            server_failed = true;
            loop.quit();
            return;
        }
    });

    // 检查 EventLoop 是否有效
    if (!loop.valid()) {
        std::perror("EventLoop");
        return 1;
    }

    // 先登记监听 Channel
    if (!loop.add_channel(listener_channel)) {
        std::perror("add_channel listener");
        return 1;
    }
    std::cout << "listening on 127.0.0.1:19090" << std::endl;

    // 由 EventLoop 统一驱动服务器
    if (!loop.loop()) {
        std::perror("loop");
        return 1;
    }
    if(server_failed) {
        return 1;
    }
    return 0;
}