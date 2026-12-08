#include "kv_store.h"

#include <array>
#include <cstdlib>
#include <thread>
#include <vector>

void require(bool value) {
    if (!value) std::abort();
}

int main() {
    using namespace std::chrono_literals;
    KvStore store(16);
    std::vector<std::jthread> writers;
    for (int i = 0; i < 8; ++i) {
        writers.emplace_back([&] {
            for (int j = 0; j < 2000; ++j) require(store.increment("one").has_value());
        });
    }
    writers.clear();
    auto value = store.get("one");
    require(value && *value == "16000");
    store.set("one", "9223372036854775807", {});
    require(!store.increment("one") && *value == "16000");
    store.set("lazy", "0", KvStore::Clock::now() - 1ms);
    require(!store.get("lazy"));
    store.set("active", "v", KvStore::Clock::now() - 1ms);
    require(store.expire_due(1) == 1);
    require(!store.get("active"));
    store.set("extended", "old", KvStore::Clock::now() - 1ms);
    store.set("extended", "new", {});
    require(store.expire_due(1) == 0 && *store.get("extended") == "new");
    store.set("a", "v", {});
    store.set("b", "v", {});
    const std::array<std::string_view, 3> keys{"b", "a", "b"};
    require(store.count_keys(keys, false) == 3 && store.count_keys(keys, true) == 2);
}
