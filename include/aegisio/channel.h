#ifndef AEGISIO_CHANNEL_H
#define AEGISIO_CHANNEL_H

#include<cstdint>
#include<functional>

class Channel {
public:
    using EventCallback = std::function<void(std::uint32_t)>;
    explicit Channel(int fd) noexcept;

    Channel(const Channel&) = delete;
    Channel& operator=(const Channel&) = delete;

    int fd() const noexcept;
    std::uint32_t events() const noexcept;

    void set_events(std::uint32_t events) noexcept;
    void set_callback(EventCallback callback);


    void handle_event(std::uint32_t received_events);

private:
    int fd_;
    std::uint32_t events_ = 0; // events of interest
    EventCallback callback_; // Actions to take after an incident occurs 
};

#endif