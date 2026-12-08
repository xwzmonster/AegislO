#include "aegisio/resp_parser.h"

#include <algorithm>
#include <cstdint>
#include <cstdlib>

extern "C" int LLVMFuzzerTestOneInput(const std::uint8_t* data, std::size_t size) {
    if (size == 0) return 0;
    std::string_view input(reinterpret_cast<const char*>(data), size);
    const auto limit = 10 + data[0] * 16;
    RespParser whole(limit);
    RespParser fragments(limit);
    for (int frame = 0; frame < 8 && !input.empty(); ++frame) {
        const auto expected = whole.parse(input);
        auto observed = RespParser::Result::NeedMore;
        std::size_t available = 0;
        while (observed == RespParser::Result::NeedMore && available < input.size()) {
            available = std::min(input.size(), available + 1 +
                                 static_cast<unsigned char>(input[available]) % 23);
            observed = fragments.parse(input.substr(0, available));
        }
        if (expected != observed) std::abort();
        if (expected != RespParser::Result::Complete) break;
        if (whole.frame_size() != fragments.frame_size() || whole.frame_size() > input.size() ||
            whole.argument_count() != fragments.argument_count() || whole.argument_count() == 0)
            std::abort();
        for (std::size_t i = 0; i < whole.argument_count(); ++i) {
            if (whole.argument(input, i) != fragments.argument(input, i)) std::abort();
        }
        input.remove_prefix(whole.frame_size());
        fragments.reset();
        whole.reset();
    }
    return 0;
}
