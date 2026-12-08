#include "aegisio/resp_parser.h"

#include <cstdlib>
#include <iostream>
#include <string>

using Result = RespParser::Result;
using namespace std::string_literals;

void require(bool value, const char* message) {
    if (!value) {
        std::cerr << message << '\n';
        std::exit(1);
    }
}

int main() {
    const auto first = "*3\r\n$3\r\nSET\r\n$0\r\n\r\n$4\r\n\0\r\nx\r\n"s;
    const auto second = "*1\r\n$4\r\nPING\r\n"s;
    const auto pipeline = first + second;
    for (std::size_t split = 0; split < first.size(); ++split) {
        RespParser parser(first.size());
        require(parser.parse(std::string_view(pipeline).substr(0, split)) == Result::NeedMore, "arbitrary cut");
        require(parser.parse(pipeline) == Result::Complete, "first completes with pipelined suffix");
        require(parser.frame_size() == first.size() && parser.argument_count() == 3, "exact frame boundary");
        require(parser.argument(pipeline, 1).empty() && parser.argument(pipeline, 2) == "\0\r\nx"s, "binary arguments");
        parser.reset();
        require(parser.parse(second) == Result::Complete, "second completes");
    }
    RespParser one_byte(first.size());
    for (std::size_t i = 1; i < first.size(); ++i)
        require(one_byte.parse(std::string_view(first).substr(0, i)) == Result::NeedMore, "byte by byte");
    require(one_byte.parse(first) == Result::Complete, "byte-by-byte completion");
    for (auto invalid : {"PING\r\n", "*0\r\n", "*1025\r\n", "*-1\r\n", "*1\r\n$-1\r\n",
                         "*1\r\n$99999999999999\r\n", "*1\r\n$200\r\n", "*1\r\n$1\r\nx\n\n",
                         "*1\rz", "*1\r\n$+1\r\n"}) {
        RespParser parser(64);
        require(parser.parse(invalid) == Result::Invalid, "reject invalid request");
        require(parser.parse(invalid) == Result::Invalid, "terminal error remains until reset");
    }
    RespParser small(first.size() - 1);
    require(small.parse(first) == Result::Invalid, "one byte over frame limit");
}
