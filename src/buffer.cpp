#include "aegisio/buffer.h"

#include<algorithm>
#include<stdexcept>

Buffer::Buffer(std::size_t max_bytes) : Buffer(max_bytes, *std::pmr::new_delete_resource()) {}

Buffer::Buffer(std::size_t max_bytes, std::pmr::memory_resource& budget)
    : data_(&budget), max_bytes_(max_bytes) {
    if(this->max_bytes_ > data_.max_size()) {
        throw std::length_error("Buffer limit exceeds string::max_size");
    }
}

std::size_t Buffer::readable_bytes() const noexcept {
    return this->data_.size() - this->read_pos_;
}

std::size_t Buffer::storage_bytes() const noexcept {
    return this->data_.size();
}

std::size_t Buffer::capacity() const noexcept {
    return this->data_.capacity();
}

std::size_t Buffer::max_bytes() const noexcept {
    return max_bytes_;
}

// view currently unconsumed data
std::string_view Buffer::peek() const noexcept {
    /*
        string_view(char* str, size_t len)
        从字符str开始, 把连续 len 个字节视为一个字符串片段
    */
    return std::string_view(data_.data() + this->read_pos_, readable_bytes());
}

bool Buffer::consume(std::size_t count) noexcept {
    const std::size_t unread = this->readable_bytes();
    if(count > unread) {
        return false;
    }

    if(count == 0) {
        return true;
    }

    if(count == unread) {
        this->clear();
        return true;
    }

    this->read_pos_ += count;
    return true;
}

bool Buffer::append(std::string_view bytes) {
    if (!prepare_append(bytes.size())) return false;
    if (!bytes.empty()) data_.append(bytes);
    return true;
}

bool Buffer::append_parts(std::span<const std::string_view> parts) {
    std::size_t count = 0;
    const auto room = max_bytes_ - readable_bytes();
    for (const auto part : parts) {
        if (part.size() > room - count) return false;
        count += part.size();
    }
    if (!prepare_append(count)) return false;
    data_.reserve(data_.size() + count);
    for (const auto part : parts) {
        if (!part.empty()) data_.append(part);
    }
    return true;
}

bool Buffer::prepare_append(std::size_t count) {
    const std::size_t unread = this->readable_bytes();

    // Step 1: Check whether the number of readable bytes exceeds the limit
    if(count > this->max_bytes_ - unread) {
        return false;
    }

    // step 2:
    if(count == 0) {
        return true;
    }

    const std::size_t stored = this->data_.size();
    const std::size_t allocated = this->data_.capacity();
    // step 3: Reclaim consumed prefix data
    if(this->read_pos_ > 0 && (count  > allocated - stored || count > max_bytes_ - stored)) {
        // count > allocated - stored: 当前字符串尾部已分配的剩余容量不够
        // count > max_bytes_ - stored: 如果不回收前缀, 追加会让字符串存储长度超出配置上限
        this->compact();
    }

    return true;
}

std::string Buffer::read(std::size_t count) {
    const auto actual = std::min(count, this->readable_bytes());
    if(actual == 0) {
        return {};
    }
    std::string result(this->peek().substr(0, actual));
    if(!this->consume(actual)) {
        throw std::logic_error("Buffer internal consume invariant failed");
    }
    return result;
}

void Buffer::clear() noexcept {
    this->data_.clear();
    this->read_pos_ = 0;
    auto* resource = data_.get_allocator().resource();
    if (resource != std::pmr::new_delete_resource() && data_.capacity() > 4096) {
        std::pmr::string empty(resource);
        data_.swap(empty);
    }
}

void Buffer::compact() {
    if(read_pos_ == 0) {
        return ;
    }

    this->data_.erase(0, read_pos_);
    this->read_pos_ = 0;
}

