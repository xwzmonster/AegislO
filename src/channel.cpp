#include "aegisio/channel.h"

#include <utility>

Channel::Channel(int fd) noexcept : fd_(fd){

}

int Channel::fd() const noexcept {
    return this->fd_;
}

std::uint32_t Channel::events() const noexcept {
    return this->events_;
}

void Channel::set_events(std::uint32_t events) noexcept {
    this->events_ = events;
}

void Channel::set_callback(EventCallback callback) {
    this->callback_ = std::move(callback);
}

void Channel::handle_event(std::uint32_t received_events) {
    if(callback_) {
        callback_(received_events);
    }
}





