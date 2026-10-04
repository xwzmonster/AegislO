#include"aegisio/unique_fd.h"
#include<unistd.h>

UniqueFd::UniqueFd(int fd) noexcept : fd_(fd) {

}

UniqueFd::~UniqueFd() {
    if(valid()) {
        ::close(fd_);
    }
}

UniqueFd::UniqueFd(UniqueFd&& other) noexcept : fd_(other.fd_) {
    other.fd_ = -1;
}
UniqueFd& UniqueFd::operator=(UniqueFd&& other) noexcept {
    if(this == &other) {
        return *this;
    }
    if(this->valid()) {
        ::close(this->fd_);
    }
    this->fd_ = other.fd_;
    other.fd_ = -1;
    return *this;
}

int UniqueFd::get() const noexcept {
    return this->fd_;
}

bool UniqueFd::valid() const noexcept{
    return fd_ >= 0 ? true : false;
}


