
#include "aegisio/buffer.h"

#include <cstdlib>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <string_view>
#include <type_traits>

namespace {

// 测试辅助函数：条件不满足时输出错误并退出
// 不使用 assert，确保 Debug 和 Release 都能执行检查
void require(bool condition, std::string_view description) {
    if (!condition) {
        std::cerr << "[FAIL] " << description << '\n';
        std::exit(EXIT_FAILURE);
    }
}

// 测试 1：空 Buffer 与零字节操作
void test_empty_and_zero_operations() {
    Buffer b;

    require(b.max_bytes() == Buffer::kDefaultMaxBytes, "default limit");

    require(b.readable_bytes() == 0, "initial readable bytes");

    require(b.storage_bytes() == 0, "initial storage size");

    require(b.peek().empty(), "initial empty view");

    require(b.append(std::string_view{}), "empty append");

    require(b.consume(0), "empty consume");

    require(b.read(0).empty(), "read zero");

    require(b.read(100).empty(), "read too many from empty buffer");

    require(b.storage_bytes() == 0, "empty operations do not change storage");
}

// 测试 2：read()、追加与 Buffer 复用
void test_legacy_read_and_reuse() {
    Buffer b(64);

    require(b.append("abc"), "append abc");
    require(b.read(2) == "ab", "read ab");

    require(b.append("def"), "append def");
    require(b.read(3) == "cde", "read cde");

    require(b.read(100) == "f", "read remaining f");

    require(b.readable_bytes() == 0, "after read all: zero readable");

    require(b.storage_bytes() == 0, "after read all: storage reset");

    require(b.append("z"), "reuse after reading all");

    require(b.peek() == "z", "reused data is z");

    b.clear();

    require(b.readable_bytes() == 0, "clear zero readable");

    require(b.storage_bytes() == 0, "clear zero storage");

    require(b.max_bytes() == 64, "clear preserves limit");

    require(b.append("ok"), "reuse after clear");

    require(b.read(2) == "ok", "read after clear");
}

// 测试 3：二进制数据与 string_view
void test_binary_and_view() {
    Buffer b(16);

    // 显式指定长度，确保中间的 '\0' 也被保存
    const std::string_view payload{"A\0B", 3};

    require(b.append(payload), "append bytes containing nul");

    require(b.readable_bytes() == 3, "binary length is three");

    require(b.peek() == payload, "binary bytes are equal");

    // 多次 peek 不应该消费数据
    require(b.peek() == payload, "repeated peek does not consume");

    require(b.consume(1), "consume first byte");

    require(b.readable_bytes() == 2, "two binary bytes left");

    require(b.peek() == std::string_view{"\0B", 2}, "nul byte is preserved");

    require(b.read(2) == std::string("\0B", 2), "read binary suffix");

    require(b.readable_bytes() == 0, "binary completely consumed");

    require(b.storage_bytes() == 0, "binary storage reset");
}

// 测试 4：consume() 边界条件
void test_consume_boundaries() {
    Buffer b(16);

    require(b.append("HELLO"),
            "append HELLO");

    // 复制独立快照，避免保存可能失效的 string_view
    const std::string saved(b.peek());

    const auto stored = b.storage_bytes();
    const auto capacity = b.capacity();

    // 超量消费必须失败
    require(!b.consume(6), "reject consume greater than readable");

    // 极大数值不能导致无符号整数溢出
    require(!b.consume(std::numeric_limits<std::size_t>::max()), "reject SIZE_MAX consume");

    // 消费失败不能修改 Buffer
    require(b.peek() == saved, "rejected consume keeps bytes unchanged");

    require(b.storage_bytes() == stored, "rejected consume keeps storage size");

    require(b.capacity() == capacity, "rejected consume keeps capacity");

    // 消费 0 字节
    require(b.consume(0), "consume zero on nonempty buffer");

    require(b.peek() == "HELLO", "consume zero does not change content");

    // 模拟网络短写：只成功发送 HE
    require(b.consume(2), "consume HE");

    require(b.peek() == "LLO", "short write leaves LLO");

    // 消费剩余所有字节
    require(b.consume(3), "consume all remaining bytes");

    require(b.readable_bytes() == 0 && b.storage_bytes() == 0, "exact consume resets storage and cursor");
}

// 测试 5：最大容量限制与 compact()
void test_limits_and_compaction() {
    Buffer b(8);

    // 恰好达到最大限制
    require(b.append("abcdefgh"), "append exactly max bytes");

    const std::string saved(b.peek());
    const auto stored = b.storage_bytes();
    const auto capacity = b.capacity();

    // 已达到上限，再追加 1 字节应当失败
    require(!b.append("X"), "reject one byte beyond max");

    require(b.peek() == saved && 
            b.storage_bytes() == stored && 
            b.capacity() == capacity, 
            "reject append without side effects");

    // 消费前两个字节
    require(b.consume(2), "consume two bytes before compacting");

    require(b.peek() == "cdefgh", "remaining bytes before compact");

    const std::string before_reject(b.peek());
    const auto stored_before_reject = b.storage_bytes();
    const auto capacity_before_reject = b.capacity();

    // 当前可读 6 字节，追加 3 字节超限
    require(!b.append("XYZ"), 
            "reject oversize append even with consumed prefix");

    require(b.peek() == before_reject && b.storage_bytes() == stored_before_reject &&
            b.capacity() == capacity_before_reject,
            "reject before compacting or allocating");

    // 当前可读 6 字节，追加 2 字节合法
    // 应当回收已消费前缀，再追加 IJ
    require(b.append("IJ"), "append within readable limit after consume");

    require(b.peek() == "cdefghIJ", "compaction keeps content order");

    require(b.readable_bytes() == 8, "reached readable limit again");

    require(b.storage_bytes() <= b.max_bytes(), "storage within max limit");

    // 再测试更大规模的前缀回收
    Buffer many(128);

    require(many.append(std::string(96, 'A')), "append 96 A");

    require(many.consume(80), "consume 80 A");

    require(many.append(std::string(100, 'B')), "append 100 B");

    require(many.peek() == std::string(16, 'A') + std::string(100, 'B'),
        "compaction keeps 16 A plus 100 B"
    );

    require(many.storage_bytes() == 116,
            "compaction shrinks stored size to 116");
}

// 测试 6：std::string 实际容量增长
void test_capacity_growth() {
    Buffer b;

    require(b.append("abc"), "append abc before growth");

    const auto before_capacity = b.capacity();
    const auto before_storage = b.storage_bytes();

    require(before_capacity >= before_storage, "capacity >= size");

    // 不假设不同编译器的初始 capacity 相同
    require(before_capacity < b.max_bytes(), "test precondition: capacity under max");

    // 计算一个能触发扩容、又不会超过限制的追加长度
    const auto count = before_capacity - before_storage + 1;

    require(count <= b.max_bytes() - b.readable_bytes(),
            "growth within buffer limit");

    require(b.append(std::string(count, 'Z')),
            "append that must grow storage");

    require(b.capacity() > before_capacity,
            "string capacity really grew");

    require(b.peek() == std::string("abc") + std::string(count, 'Z'),
        "capacity growth keeps prefix and suffix"
    );
}

// 测试 7：大量交错追加与消费
void test_long_running_mixed_operations() {
    Buffer b(64);

    require(b.append("x"), "append initial x");

    for (int i = 0; i < 10000; ++i) {
        require(b.append("y"), "append y in loop");

        require(b.consume(1), "consume one in loop");

        require(b.peek() == "y", "loop must retain one y");

        require(b.readable_bytes() == 1, "loop always retains one byte");

        // 验证已消费的历史内容不会无限堆积
        require(b.storage_bytes() <= 64, "loop cannot retain unbounded history");
    }

    require(b.consume(1), "consume final y");

    require(b.readable_bytes() == 0 && b.storage_bytes() == 0,
            "long-running buffer can be fully emptied");
}

// 测试 8：零限额与非法限额
void test_zero_and_invalid_limits() {
    Buffer zero(0);

    require(zero.append(""), "zero limit allows empty append");

    require(!zero.append("x"), "zero limit rejects nonempty append");

    require(zero.consume(0), "zero limit allows consume zero");

    require(zero.readable_bytes() == 0 && zero.storage_bytes() == 0,
            "zero limit stays empty");

    const auto string_max = std::string{}.max_size();

    if (string_max < std::numeric_limits<std::size_t>::max()) {
        bool threw = false;

        try {
            Buffer invalid(string_max + 1);
            (void)invalid;
        } catch (const std::length_error&) {
            threw = true;
        }

        require(threw,
                "reject limit beyond string max_size");
    }
}

} // namespace

// 编译期验证：Buffer 禁止复制与移动
static_assert(!std::is_copy_constructible_v<Buffer>);
static_assert(!std::is_copy_assignable_v<Buffer>);
static_assert(!std::is_move_constructible_v<Buffer>);
static_assert(!std::is_move_assignable_v<Buffer>);

int main() {
    test_empty_and_zero_operations();
    test_legacy_read_and_reuse();
    test_binary_and_view();
    test_consume_boundaries();
    test_limits_and_compaction();
    test_capacity_growth();
    test_long_running_mixed_operations();
    test_zero_and_invalid_limits();

    std::cout << "buffer checks passed\n";

    return 0;
}
