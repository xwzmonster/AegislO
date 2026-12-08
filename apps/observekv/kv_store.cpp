#include "kv_store.h"

#include <algorithm>
#include <charconv>
#include <limits>
#include <stdexcept>

KvStore::KvStore(std::size_t shards) {
    if (shards == 0) throw std::invalid_argument("KvStore needs at least one shard");
    shards_.reserve(shards);
    for (std::size_t i = 0; i < shards; ++i) shards_.push_back(std::make_unique<Shard>());
}

std::size_t KvStore::shard_for(std::string_view key) const {
    return KeyHash{}(key) % shards_.size();
}

void KvStore::remove(Shard& shard, Entries::iterator it) {
    if (it->second.expiry) shard.expiries.erase(*it->second.expiry);
    shard.entries.erase(it);
}

KvStore::Entries::iterator KvStore::find_live(Shard& shard, std::string_view key, Clock::time_point now) {
    auto it = shard.entries.find(key);
    if (it != shard.entries.end() && it->second.expiry && (*it->second.expiry)->first <= now) {
        remove(shard, it);
        return shard.entries.end();
    }
    return it;
}

void KvStore::set(std::string_view key, std::string_view value, std::optional<Clock::time_point> expiry) {
    auto stored = std::make_shared<const std::string>(value);
    auto& shard = *shards_[shard_for(key)];
    std::lock_guard lock(shard.mutex);
    std::optional<Expiries::iterator> indexed;
    if (expiry) indexed = shard.expiries.emplace(*expiry, key);
    try {
        auto [it, inserted] = shard.entries.try_emplace(std::string(key), Entry{stored, indexed});
        if (!inserted) {
            if (it->second.expiry) shard.expiries.erase(*it->second.expiry);
            it->second = {std::move(stored), indexed};
        }
    } catch (...) {
        if (indexed) shard.expiries.erase(*indexed);
        throw;
    }
}

std::shared_ptr<const std::string> KvStore::get(std::string_view key) {
    auto& shard = *shards_[shard_for(key)];
    std::lock_guard lock(shard.mutex);
    const auto it = find_live(shard, key, Clock::now());
    return it == shard.entries.end() ? nullptr : it->second.value;
}

std::optional<std::int64_t> KvStore::increment(std::string_view key) {
    auto& shard = *shards_[shard_for(key)];
    std::lock_guard lock(shard.mutex);
    auto it = find_live(shard, key, Clock::now());
    if (it == shard.entries.end()) {
        shard.entries.emplace(key, Entry{std::make_shared<const std::string>("1"), std::nullopt});
        return 1;
    }
    const auto& value = *it->second.value;
    std::int64_t integer = 0;
    const auto end = value.data() + value.size();
    const auto parsed = std::from_chars(value.data(), end, integer);
    if (parsed.ec != std::errc{} || parsed.ptr != end || integer == std::numeric_limits<std::int64_t>::max() ||
        (value.size() > 1 && (value[0] == '0' || value.starts_with("-0")))) return std::nullopt;
    ++integer;
    it->second.value = std::make_shared<const std::string>(std::to_string(integer));
    return integer;
}

std::size_t KvStore::count_keys(std::span<const std::string_view> keys, bool erase) {
    std::vector<std::size_t> ids;
    ids.reserve(keys.size());
    for (auto key : keys) ids.push_back(shard_for(key));
    std::sort(ids.begin(), ids.end());
    ids.erase(std::unique(ids.begin(), ids.end()), ids.end());
    std::vector<std::unique_lock<std::mutex>> locks;
    locks.reserve(ids.size());
    for (auto id : ids) locks.emplace_back(shards_[id]->mutex);

    auto now = Clock::now();
    std::size_t count = 0;
    for (auto key : keys) {
        auto& shard = *shards_[shard_for(key)];
        const auto it = find_live(shard, key, now);
        if (it == shard.entries.end()) continue;
        ++count;
        if (erase) remove(shard, it);
    }
    return count;
}

std::size_t KvStore::expire_due(std::size_t per_shard) {
    std::size_t count = 0;
    for (auto& shard : shards_) {
        std::lock_guard lock(shard->mutex);
        const auto now = Clock::now();
        for (std::size_t i = 0; i < per_shard && !shard->expiries.empty(); ++i) {
            const auto timer = shard->expiries.begin();
            if (timer->first > now) break;
            remove(*shard, shard->entries.find(timer->second));
            ++count;
        }
    }
    return count;
}
