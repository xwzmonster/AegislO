#include "aegisio/buffer.h"
#include "aegisio/buffer_budget.h"

#include <barrier>
#include <cstdlib>
#include <string>
#include <thread>

void require(bool value) {
    if (!value) std::abort();
}

int main() {
    BufferBudget budget(12000);
    const std::string payload(8000, 'x');
    std::barrier synchronization(2);
    const auto use_budget = [&] {
        Buffer buffer(20000, budget);
        try {
            require(buffer.append(payload));
        } catch (const std::bad_alloc&) {}
        synchronization.arrive_and_wait();
        require(budget.used() == payload.size() + 1 && budget.denied() == 1);
        synchronization.arrive_and_wait();
    };
    std::jthread worker(use_budget);
    use_budget();
    worker.join();
    require(budget.used() == 0);
    Buffer buffer(20000, budget);
    require(buffer.append(payload));
    buffer.clear();
    require(budget.used() == 0);
}
