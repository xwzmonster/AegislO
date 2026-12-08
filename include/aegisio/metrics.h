#ifndef AEGISIO_METRICS_H
#define AEGISIO_METRICS_H

#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <optional>

struct LatencyHistogram {
    // Finite buckets have inclusive upper bounds 1, 2, 4, ... microseconds.
    static constexpr std::size_t kBuckets = 32;
    static constexpr std::uint64_t kMaxFiniteUs = 1ULL << (kBuckets - 2);
    std::array<std::uint64_t, kBuckets> counts{};

    std::uint64_t samples() const noexcept;
    std::optional<std::uint64_t> percentile(unsigned percent) const noexcept;
    void merge(const LatencyHistogram& other) noexcept;
};

class LatencyRecorder {
public:
    void record(std::chrono::steady_clock::duration duration) noexcept;
    LatencyHistogram snapshot() const noexcept;

private:
    std::array<std::atomic_uint64_t, LatencyHistogram::kBuckets> counts_{};
};

struct MetricsSnapshot {
    std::uint64_t connections_opened = 0;
    std::uint64_t connections_active = 0;
    std::uint64_t bytes_read = 0;
    std::uint64_t bytes_written = 0;
    std::uint64_t read_pauses = 0;
    std::uint64_t read_resumes = 0;
    LatencyHistogram loop_lag;
    LatencyHistogram requests;

    void merge(const MetricsSnapshot& other) noexcept;
};

// Updates are owner-thread only; relaxed atomic snapshots are safe to read
// concurrently. Individual fields can represent slightly different instants.
struct LoopMetrics {
    std::atomic_uint64_t connections_opened{0};
    std::atomic_uint64_t connections_active{0};
    std::atomic_uint64_t bytes_read{0};
    std::atomic_uint64_t bytes_written{0};
    std::atomic_uint64_t read_pauses{0};
    std::atomic_uint64_t read_resumes{0};
    LatencyRecorder loop_lag;
    LatencyRecorder requests;

    MetricsSnapshot snapshot() const noexcept;
};

#endif
