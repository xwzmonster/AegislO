#ifndef OBSERVEKV_KV_STORE_H
#define OBSERVEKV_KV_STORE_H

#include <chrono>
#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

class KvStore {
public:
    using Clock = std::chrono::steady_clock;

    explicit KvStore(std::size_t shards);
    void set(std::string_view key, std::string_view value, std::optional<Clock::time_point> expiry);
    std::shared_ptr<const std::string> get(std::string_view key);
    std::optional<std::int64_t> increment(std::string_view key);
    std::size_t count_keys(std::span<const std::string_view> keys, bool erase);
    std::size_t expire_due(std::size_t per_shard);

private:
    using Expiries = std::multimap<Clock::time_point, std::string>;
    struct Entry {
        std::shared_ptr<const std::string> value;
        std::optional<Expiries::iterator> expiry;
    };
    struct KeyHash {
        using is_transparent = void;
        std::size_t operator()(std::string_view key) const { return std::hash<std::string_view>{}(key); }
    };
    using Entries = std::unordered_map<std::string, Entry, KeyHash, std::equal_to<>>;
    struct Shard {
        mutable std::mutex mutex;
        Entries entries;
        Expiries expiries;
    };

    std::size_t shard_for(std::string_view key) const;
    static Entries::iterator find_live(Shard&, std::string_view, Clock::time_point);
    static void remove(Shard&, Entries::iterator);
    std::vector<std::unique_ptr<Shard>> shards_;
};

#endif
