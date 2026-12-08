#include "aegisio/event_loop_thread_pool.h"

#include <atomic>
#include <cerrno>
#include <cstdlib>
#include <future>
#include <iostream>
#include <vector>

using namespace std::chrono_literals;
using Clock = EventLoop::Clock;

void require(bool value, const char* what) {
    if (!value) {
        std::cerr << what << '\n';
        std::abort();
    }
}

int main() {
    EventLoopThreadPool pool(2);
    require(pool.start([](int) { std::abort(); }), "workers start");
    std::promise<std::thread::id> second_worker;
    auto second_id = second_worker.get_future();
    require(pool.at(1).post([&] { second_worker.set_value(std::this_thread::get_id()); }), "post to worker 1");
    require(second_id.wait_for(2s) == std::future_status::ready, "wake worker 1");

    auto& loop = pool.at(0);
    std::promise<std::thread::id> timer_result;
    auto timer_id = timer_result.get_future();
    const auto due = Clock::now() + 20ms;
    require(loop.post([&] {
        auto cancelled = std::make_shared<EventLoop::TimerId>();
        loop.run_at(due, [&, cancelled] {
            require(Clock::now() >= due, "timer did not fire early");
            require(loop.cancel_timer(*cancelled), "cancel a due peer timer from callback");
            loop.run_at(Clock::time_point::min(), [&] {
                timer_result.set_value(std::this_thread::get_id());
            });
        });
        *cancelled = loop.run_at(due, [] { std::abort(); });
    }), "schedule timer");
    require(timer_id.wait_for(2s) == std::future_status::ready, "timer, cancellation and reentry");
    require(timer_id.get() != second_id.get(), "distinct per-loop thread ownership");

    std::atomic_int admitted{0};
    std::atomic_int executed{0};
    std::vector<std::jthread> producers;
    for (int i = 0; i < 4; ++i) {
        producers.emplace_back([&] {
            for (int j = 0; j < 500; ++j) {
                if (!loop.post([&] { ++executed; })) {
                    require(errno == ECANCELED, "post rejected during stop");
                    return;
                }
                ++admitted;
            }
        });
    }
    loop.quit();
    producers.clear();
    pool.stop();
    require(admitted == executed, "all accepted work drained before join");
    require(!loop.post([] {}) && errno == ECANCELED, "post after stop");
}
