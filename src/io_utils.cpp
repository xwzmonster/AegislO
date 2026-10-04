#include"aegisio/io_utils.h"

#include<cerrno>
#include<unistd.h>
#include<fcntl.h>

bool write_all(int fd, const char* data, std::size_t size) {
    std::size_t written = 0;
    while(written < size) {
        ::ssize_t n = ::write(fd, data + written, size - written);
        if(n < 0) {
            if(errno == EINTR) {
                continue;
            }
            return false;
        }
        if(n == 0) {
            errno = EIO;
            return false;
        }
        written += static_cast<std::size_t>(n);
    }
    return true;
}

bool set_nonblocking(int fd) {
    // fcntl: Control the file descriptor fd
    // F_GETFL: Read existing file status flags
    
    const int flags = ::fcntl(fd, F_GETFL);

    if(flags == -1) {
        return false;
    }
    // F_SETFL: Retain existing flags and add O_NONBLOCK
    return ::fcntl(fd, F_SETFL, flags | O_NONBLOCK) != -1;
}