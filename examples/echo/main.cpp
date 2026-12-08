#include "aegisio/tcp_server.h"

#include <cerrno>
#include <cstdio>
#include <iostream>

int main() {
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(19090);
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);

    EventLoop loop;
    TcpServer server(loop, [](TcpConnection& connection, Buffer& input) {
        if (connection.send(input.peek())) input.clear();
    }, {});
    if (!server.start(address)) {
        std::perror("TcpServer::start");
        return 1;
    }
    std::cout << "listening on 127.0.0.1:19090" << std::endl;

    const bool ran = loop.loop();
    const int loop_error = ran ? 0 : errno;
    if (!server.stop()) {
        std::perror("TcpServer::stop");
        return 1;
    }
    if (const int error = server.error() ? server.error() : loop_error) {
        errno = error;
        std::perror("Echo");
        return 1;
    }
}
