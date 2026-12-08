#include "aegisio/event_loop.h"

#include <cstdlib>
#include <thread>

using namespace std::chrono_literals;

void require(bool value) {
    if (!value) std::abort();
}

int main() {
    LatencyRecorder first;
    LatencyRecorder second;
    first.record(0ns);
    first.record(1001ns);
    second.record(9us);
    second.record(std::chrono::hours(1));
    auto merged = first.snapshot();
    merged.merge(second.snapshot());
    require(merged.samples() == 4);
    require(merged.percentile(50) == 2);
    require(merged.percentile(75) == 16);
    require(!merged.percentile(99) && !LatencyHistogram{}.percentile(99));

    EventLoop loop;
    require(loop.post([] { std::this_thread::sleep_for(160ms); }));
    loop.run_at(EventLoop::Clock::now() + 175ms, [&] { loop.quit(); });
    require(loop.loop());
    const auto lag = loop.metrics().snapshot().loop_lag;
    require(lag.samples() >= 1 && lag.percentile(99).value_or(0) >= 32768);
}
