#include "aegisio/metrics.h"

#include <bit>
#include <numeric>

std::uint64_t LatencyHistogram::samples() const noexcept {
    return std::accumulate(counts.begin(), counts.end(), std::uint64_t{0});
}

std::optional<std::uint64_t> LatencyHistogram::percentile(unsigned percent) const noexcept {
    const auto total = samples();
    if (!total || percent == 0 || percent > 100) return std::nullopt;
    auto rank = total / 100 * percent + (total % 100 * percent + 99) / 100;
    for (std::size_t i = 0; i + 1 < counts.size(); ++i) {
        if (rank <= counts[i]) return 1ULL << i;
        rank -= counts[i];
    }
    return std::nullopt;
}

void LatencyHistogram::merge(const LatencyHistogram& other) noexcept {
    for (std::size_t i = 0; i < counts.size(); ++i) counts[i] += other.counts[i];
}

void LatencyRecorder::record(std::chrono::steady_clock::duration duration) noexcept {
    const auto micros = std::chrono::ceil<std::chrono::microseconds>(duration).count();
    const std::size_t slot = micros <= 1 ? 0 : static_cast<std::uint64_t>(micros) > LatencyHistogram::kMaxFiniteUs
        ? counts_.size() - 1 : std::bit_width(static_cast<std::uint64_t>(micros - 1));
    counts_[slot].fetch_add(1, std::memory_order_relaxed);
}

LatencyHistogram LatencyRecorder::snapshot() const noexcept {
    LatencyHistogram result;
    for (std::size_t i = 0; i < counts_.size(); ++i) {
        result.counts[i] = counts_[i].load(std::memory_order_relaxed);
    }
    return result;
}

void MetricsSnapshot::merge(const MetricsSnapshot& other) noexcept {
    connections_opened += other.connections_opened;
    connections_active += other.connections_active;
    bytes_read += other.bytes_read;
    bytes_written += other.bytes_written;
    read_pauses += other.read_pauses;
    read_resumes += other.read_resumes;
    loop_lag.merge(other.loop_lag);
    requests.merge(other.requests);
}

MetricsSnapshot LoopMetrics::snapshot() const noexcept {
    return {connections_opened.load(std::memory_order_relaxed),
            connections_active.load(std::memory_order_relaxed),
            bytes_read.load(std::memory_order_relaxed),
            bytes_written.load(std::memory_order_relaxed),
            read_pauses.load(std::memory_order_relaxed),
            read_resumes.load(std::memory_order_relaxed),
            loop_lag.snapshot(), requests.snapshot()};
}
