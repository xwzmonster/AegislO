#include "aegisio/resp_parser.h"

RespParser::Result RespParser::invalid() noexcept {
    phase_ = Phase::Invalid;
    return Result::Invalid;
}

RespParser::Result RespParser::parse(std::string_view input) {
    if (phase_ == Phase::Invalid || input.size() < cursor_) return invalid();
    if (phase_ == Phase::Complete) return Result::Complete;
    while (cursor_ < input.size() && cursor_ < limit_) {
        const char byte = input[cursor_];
        switch (phase_) {
            case Phase::Array:
            case Phase::Bulk:
                if (byte != (phase_ == Phase::Array ? '*' : '$')) return invalid();
                number_ = 0;
                digits_ = false;
                phase_ = Phase::Number;
                ++cursor_;
                break;
            case Phase::Number: {
                if (byte == '\r' && digits_) {
                    phase_ = Phase::Newline;
                } else if (byte >= '0' && byte <= '9') {
                    const auto digit = static_cast<std::size_t>(byte - '0');
                    const auto bound = expected_args_ ? limit_ : kMaxArguments;
                    if (digit > bound || number_ > (bound - digit) / 10) return invalid();
                    number_ = number_ * 10 + digit;
                    digits_ = true;
                } else {
                    return invalid();
                }
                ++cursor_;
                break;
            }
            case Phase::Newline: {
                if (byte != '\n') return invalid();
                ++cursor_;
                const auto remaining = limit_ - cursor_;
                if (!expected_args_) {
                    // Even an empty bulk argument requires "$0\r\n\r\n".
                    if (number_ == 0 || number_ > remaining / 6) return invalid();
                    expected_args_ = number_;
                    phase_ = Phase::Bulk;
                } else {
                    const auto tail = 2 + (expected_args_ - arguments_.size() - 1) * 6;
                    if (tail > remaining || number_ > remaining - tail) return invalid();
                    phase_ = Phase::Data;
                }
                break;
            }
            case Phase::Data:
                if (input.size() - cursor_ < number_ + 2) return Result::NeedMore;
                if (input[cursor_ + number_] != '\r' || input[cursor_ + number_ + 1] != '\n')
                    return invalid();
                arguments_.push_back({cursor_, number_});
                cursor_ += number_ + 2;
                if (arguments_.size() == expected_args_) {
                    phase_ = Phase::Complete;
                    return Result::Complete;
                }
                phase_ = Phase::Bulk;
                break;
            case Phase::Complete:
            case Phase::Invalid:
                return invalid(); // Terminal states return before the loop.
        }
    }
    return cursor_ < limit_ ? Result::NeedMore : invalid();
}

std::string_view RespParser::argument(std::string_view input, std::size_t index) const {
    const auto& range = arguments_.at(index);
    return input.substr(range.offset, range.size);
}

void RespParser::reset() noexcept {
    cursor_ = 0;
    expected_args_ = 0;
    phase_ = Phase::Array;
    arguments_.clear();
}
