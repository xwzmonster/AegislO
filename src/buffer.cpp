#include "aegisio/buffer.h"

#include<algorithm>
#include<stdexcept>

Buffer::Buffer(std::size_t max_bytes) : max_bytes_(max_bytes){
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

std::string_view Buffer::peek() const noexcept {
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
    }

    this->read_pos_ += count;
    return true;
}

// 疑问: string 和 string_view 区别, 为啥不用string&, 如果stirng_view只是表示某个数据的引用？
bool Buffer::append(std::string_view bytes) {
    const std::size_t unread = this->readable_bytes();
    const std::size_t count = bytes.size();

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

    // step 4
    this->data_.append(bytes.data(), count);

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
}

void Buffer::compact() {
    if(read_pos_ == 0) {
        return ;
    }

    this->data_.erase(0, read_pos_);
    this->read_pos_ = 0;
}

