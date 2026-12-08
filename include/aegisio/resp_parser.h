#ifndef AEGISIO_RESP_PARSER_H
#define AEGISIO_RESP_PARSER_H

#include <cstddef>
#include <string_view>
#include <vector>

// Parses RESP2 requests (nonempty arrays of non-null bulk strings).
// Until reset(), pass the same unconsumed prefix, possibly with more bytes.
class RespParser {
public:
    enum class Result { NeedMore, Complete, Invalid };
    static constexpr std::size_t kMaxArguments = 1024;

    explicit RespParser(std::size_t max_frame) : limit_(max_frame) {}
    Result parse(std::string_view input);
    void reset() noexcept;
    std::size_t frame_size() const noexcept { return cursor_; }
    std::size_t argument_count() const noexcept { return arguments_.size(); }
    std::string_view argument(std::string_view input, std::size_t index) const;

private:
    enum class Phase { Array, Bulk, Number, Newline, Data, Complete, Invalid };
    struct Range { std::size_t offset; std::size_t size; };

    Result invalid() noexcept;
    std::size_t limit_;
    std::size_t cursor_ = 0;
    std::size_t number_ = 0;
    std::size_t expected_args_ = 0;
    bool digits_ = false;
    Phase phase_ = Phase::Array;
    std::vector<Range> arguments_;
};

#endif
