#include "aegisio/io_utils.h"
#include "aegisio/unique_fd.h"
#include "aegisio/epoll_poller.h"

#include<cerrno>
#include<csignal>
#include<cstdio>
#include<iostream>
#include<netinet/in.h>
#include<sys/socket.h>
#include<unistd.h>
#include<string.h>
#include<unordered_map>
#include<vector>
#include<sys/epoll.h>
#include<string>

// The struct represents the state object maintained by the server for this client connection
struct Client {
    UniqueFd fd;
    std::string output; // data waiting echo
    std::size_t sent = 0; // The number of bytes successfully written to the socket in the output
    bool is_read_EOF = false;
};

std::unordered_map<int, Client> clients;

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
        std::perror("set_nonblokcing");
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
    std::cout << "listening on 127.0.0.1:19090" << std::endl;

    // /*
    // The function of EPOLL_CLOEXEC: It automatically closes the file descriptor (fd) when executing functions in the `exec` family, 
    // thereby preventing fd leakage.
    // */
    // UniqueFd epoll_fd(::epoll_create1(EPOLL_CLOEXEC));
    // if(!epoll_fd.valid()) {
    //     perror("epoll_create1");
    //     return 1;
    // }
    EPollPoller epollpoller;
    if(!epollpoller.valid()) {
        std::perror("epoll_create1");
        return 1;
    }
    // struct epoll_event listener_event{};
    // listener_event.events = EPOLLIN;
    // listener_event.data.fd = listener.get();

    // if(::epoll_ctl(epoll_fd.get(), EPOLL_CTL_ADD, listener.get(), &listener_event) == -1) {
    //     std::perror("epoll_ctl add listener");
    //     return 1;
    // }
    if(!epollpoller.add(listener.get(), EPOLLIN)) {
        std::perror("epoll_ctl add listener");
        return 1;
    }

    std::vector<ActiveEvent>active;
    while(1) {
        // epoll_event ready_events[64];
        int n;
        do{
            n = epollpoller.wait(active, -1);
        }while(n == -1 && errno == EINTR);

        // if(ready == -1) {
        //     std::perror("epoll_wait");
        //     return 1;
        // }
        if(n == -1) {
            std::perror("epoll_wait");
            return 1;
        }

        for(int i = 0; i < n; i++) {
            const int fd = active[i].fd;
            const uint32_t events = active[i].events; 

            // listener
            if(fd == listener.get()) {
                while(1) {
                    struct sockaddr_in client_addr;
                    socklen_t len = sizeof(client_addr);
                    int acceptfd = ::accept(listener.get(), (struct sockaddr*)& client_addr, &len);
                    
                    if(acceptfd >= 0) {
                        UniqueFd connection(acceptfd);
                        if(!set_nonblocking(connection.get())) {
                            std::perror("set_nonblocking client");
                            continue;
                        }

                        Client client;
                        client.fd = std::move(connection);
                        clients.emplace(acceptfd, std::move(client));
                        
                        // epoll_event client_event{};
                        // client_event.events = EPOLLIN;
                        // client_event.data.fd = acceptfd;

                        // if(::epoll_ctl(epoll_fd.get(), EPOLL_CTL_ADD, acceptfd, &client_event) == -1) {
                        //     std::perror("epoll_ctl add client");
                        //     clients.erase(acceptfd);
                        //     continue;
                        // }
                        if(!epollpoller.add(acceptfd, EPOLLIN)) {
                            std::perror("epoll_ctl add client");
                            clients.erase(acceptfd);
                            continue;
                        }

                        std::cout << "client connectioned: fd = " << acceptfd << '\n';
                        continue;
                    }
                    if(errno == EINTR) {
                        continue;
                    }
                    if(errno == EAGAIN || errno == EWOULDBLOCK) {
                        break;
                    }
                    std::perror("accept");
                    break; 
                }
                continue;
            }

            // client
            std::unordered_map<int, Client>::iterator it = clients.find(fd);
            if(it == clients.end()) {
                continue;
            }
            Client& client = it->second;
            bool close_client = false;

            if(events & EPOLLERR) {
                std::cerr << "client error: fd = " << fd << '\n';
                close_client = true;
            }
            
            if(!close_client && (events & (EPOLLIN | EPOLLHUP))) {
                if(!read_from_client(client)) {
                    close_client = true;
                }
            }

            if(!close_client && (events & EPOLLOUT)) {
                if(!write_to_client(client)) {
                    close_client = true;
                }
            }

            // close client
            if(client.is_read_EOF && (client.sent == client.output.size())) {
                close_client = true;
            }

            if(close_client) {
                // if(::epoll_ctl(epoll_fd.get(), EPOLL_CTL_DEL, fd, nullptr) == -1) {
                //     std::perror("epoll_ctl del client");
                // }
                if(!epollpoller.remove(fd)) {
                    std::perror("epoll_ctl del client");
                }
                std::cout << "client disconnected: fd " << fd << '\n';
                clients.erase(fd);
                continue;
            }

            // // Recalculate follow events
            // epoll_event interest{};
            // interest.data.fd = fd;
            uint32_t wanted_events = 0;

            if(!client.is_read_EOF) {
                wanted_events |= EPOLLIN;
            }

            if(client.sent < client.output.size()) {
                wanted_events |= EPOLLOUT;
            }

            // if(::epoll_ctl(epoll_fd.get(), EPOLL_CTL_MOD, fd, &interest) == -1) {
            //     std::perror("epoll_ctl mod client");
            //     ::epoll_ctl(epoll_fd.get(), EPOLL_CTL_DEL, fd, nullptr);
            //     clients.erase(it);
            //     continue;
            // }
            if(!epollpoller.modify(fd, wanted_events)) {
                std::perror("epoll_ctl mod client");
                epollpoller.remove(fd);
                clients.erase(it);
                continue;
            }
        }
    }

    return 0;
}