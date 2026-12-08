#ifndef AEGISIO_BUFFER_BUDGET_H
#define AEGISIO_BUFFER_BUDGET_H

#include <atomic>
#include <memory_resource>

// Shared by the server's connection Buffers. Includes retained capacity and
// both allocations during growth. Inline string storage is part of the object.
class BufferBudget final : public std::pmr::memory_resource {
public:
    explicit BufferBudget(std::size_t limit) : limit_(limit) {}
    std::size_t used() const noexcept { return used_.load(std::memory_order_relaxed); }
    std::size_t denied() const noexcept { return denied_.load(std::memory_order_relaxed); }

private:
    void* do_allocate(std::size_t bytes, std::size_t alignment) override;
    void do_deallocate(void* ptr, std::size_t bytes, std::size_t alignment) override;
    bool do_is_equal(const memory_resource& other) const noexcept override { return this == &other; }

    const std::size_t limit_;
    std::atomic_size_t used_{0};
    std::atomic_size_t denied_{0};
};

#endif
