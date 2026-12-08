#ifndef AEGISIO_BUFFER_H
#define AEGISIO_BUFFER_H

#include <cstddef>
#include <memory_resource>
#include <span>
#include<string>
#include <string_view>

class Buffer {
public:
    static constexpr std::size_t kDefaultMaxBytes = 1024 * 1024;
    
    explicit Buffer(std::size_t max_bytes = kDefaultMaxBytes);
    Buffer(std::size_t max_bytes, std::pmr::memory_resource& budget);

    Buffer(const Buffer&) = delete;
    Buffer& operator=(const Buffer&) = delete;
    Buffer(Buffer&&) = delete;
    Buffer& operator=(Buffer&&) = delete;

    std::size_t readable_bytes() const noexcept;
    std::size_t storage_bytes() const noexcept;
    std::size_t capacity() const noexcept;
    std::size_t max_bytes() const noexcept;
    std::string_view peek() const noexcept;

    [[nodiscard]] bool append(std::string_view bytes);
    // Parts must refer to storage outside this Buffer.
    [[nodiscard]] bool append_parts(std::span<const std::string_view> parts);
    [[nodiscard]] bool consume(std::size_t count) noexcept; // logical consumption
    std::string read(std::size_t count);
    void clear() noexcept;
    
private:
    bool prepare_append(std::size_t count);
    void compact();
    std::pmr::string data_;
    std::size_t read_pos_ = 0; // The index of the next readable byte
    std::size_t max_bytes_; // Maximum number of readable bytes allowed to be retained
};

#endif
