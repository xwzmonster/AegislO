#include "aegisio/buffer_budget.h"

#include <new>

void* BufferBudget::do_allocate(std::size_t bytes, std::size_t alignment) {
    auto used = used_.load(std::memory_order_relaxed);
    do {
        if (bytes > limit_ - used) {
            denied_.fetch_add(1, std::memory_order_relaxed);
            throw std::bad_alloc();
        }
    } while (!used_.compare_exchange_weak(used, used + bytes, std::memory_order_relaxed));
    try {
        return std::pmr::new_delete_resource()->allocate(bytes, alignment);
    } catch (...) {
        used_.fetch_sub(bytes, std::memory_order_relaxed);
        throw;
    }
}

void BufferBudget::do_deallocate(void* ptr, std::size_t bytes, std::size_t alignment) {
    std::pmr::new_delete_resource()->deallocate(ptr, bytes, alignment);
    used_.fetch_sub(bytes, std::memory_order_relaxed);
}
