#include "aegisio/tcp_server.h"

#include <algorithm>
#include <cerrno>
#include <exception>
#include <string>
#include <utility>

TcpServer::TcpServer(EventLoop& loop, TcpConnection::MessageCallback message, Options options)
    : loop_(loop), message_(std::move(message)), options_(std::move(options)),
      buffer_budget_(options_.buffer_budget) {}

TcpServer::~TcpServer() {
    if (!stop()) std::terminate(); // Never destroy a still registered Channel.
}

bool TcpServer::start(const sockaddr_in& address) {
    if (!states_.empty()) {
        errno = EALREADY;
        return false;
    }
    const auto high = options_.high_water.value_or(std::max<std::size_t>(1, options_.buffer_limit / 2));
    const auto low = options_.low_water.value_or(high / 2);
    if (!message_ || options_.buffer_limit == 0 || high > options_.buffer_limit || high <= low ||
        options_.socket_send_buffer < 0 ||
        options_.buffer_limit > std::string{}.max_size() ||
        options_.max_connections == 0 || options_.drain_timeout.count() <= 0) {
        errno = EINVAL;
        return false;
    }
    error_ = 0;
    limits_ = {options_.buffer_limit, high, low, options_.drain_timeout};
    stopped_metrics_.assign(options_.workers + 1, {});
    next_worker_ = 0;
    pool_ = std::make_unique<EventLoopThreadPool>(options_.workers);
    for (std::size_t i = 0; i < options_.workers; ++i) {
        states_.push_back(std::make_unique<LoopState>(pool_->at(i)));
    }
    if (states_.empty()) states_.push_back(std::make_unique<LoopState>(loop_));

    const auto rollback = [this] {
        const int error = errno;
        if (!stop()) fail(errno);
        errno = error;
        return false;
    };
    if (options_.reuse_port) {
        local_address_ = address;
        for (auto& state : states_) {
            if (!listen(state->listener, state->loop, local_address_, state.get())) return rollback();
            local_address_ = state->listener->local_address();
        }
    } else {
        if (!listen(acceptor_, loop_, address, nullptr)) return rollback();
        local_address_ = acceptor_->local_address();
    }
    if (!pool_->start([this](int error) { fail(error); })) return rollback();
    return true;
}

bool TcpServer::listen(std::unique_ptr<Acceptor>& listener, EventLoop& loop,
                       const sockaddr_in& address, LoopState* local) {
    auto create = options_.reuse_port ? Acceptor::create_reuse_port : Acceptor::create;
    listener = create(loop, address,
        [this, local](UniqueFd socket, sockaddr_in) { accept(std::move(socket), local); },
        [this](int error) { fail(error); }, options_.backlog);
    return listener && listener->start();
}

bool TcpServer::stop() {
    if (acceptor_) {
        if (!acceptor_->stop()) return false;
        acceptor_.reset();
    }
    if (pool_) pool_->stop();
    for (auto& state : states_) {
        if (state->listener && !state->listener->stop()) return false;
        while (!state->connections.empty()) {
            if (!remove(*state, state->connections.begin()->first)) return false;
        }
    }
    if (!states_.empty()) {
        stopped_metrics_[0] = loop_.metrics().snapshot();
        for (std::size_t i = 0; options_.workers && i < states_.size(); ++i) {
            stopped_metrics_[i + 1] = states_[i]->loop.metrics().snapshot();
        }
    }
    states_.clear();
    pool_.reset();
    local_address_ = {};
    return true;
}

sockaddr_in TcpServer::local_address() const noexcept { return local_address_; }

std::vector<MetricsSnapshot> TcpServer::per_loop_metrics() const {
    if (states_.empty() && !stopped_metrics_.empty()) return stopped_metrics_;
    std::vector<MetricsSnapshot> samples{loop_.metrics().snapshot()};
    for (const auto& state : states_) {
        if (&state->loop != &loop_) samples.push_back(state->loop.metrics().snapshot());
    }
    return samples;
}

void TcpServer::accept(UniqueFd socket, LoopState* local) {
    if (error()) return;
    auto count = connections_.load(std::memory_order_relaxed);
    do {
        if (count >= options_.max_connections) {
            rejected_.fetch_add(1, std::memory_order_relaxed);
            return;
        }
    } while (!connections_.compare_exchange_weak(count, count + 1, std::memory_order_relaxed));

    auto* target = local ? local : states_[next_worker_].get();
    if (!local) next_worker_ = (next_worker_ + 1) % states_.size();
    auto activate = [this, target, pending = std::make_shared<UniqueFd>(std::move(socket))] {
        attach(std::move(*pending), *target);
    };
    const bool queued = local || !options_.workers
        ? target->loop.defer_after_batch(std::move(activate))
        : target->loop.post(std::move(activate));
    if (!queued) {
        connections_.fetch_sub(1, std::memory_order_relaxed);
        if (errno != ECANCELED) fail(errno);
    }
}

void TcpServer::attach(UniqueFd socket, LoopState& target) {
    const int fd = socket.get();
    if (options_.socket_send_buffer && ::setsockopt(fd, SOL_SOCKET, SO_SNDBUF,
            &options_.socket_send_buffer, sizeof(options_.socket_send_buffer)) == -1) {
        const int error = errno;
        connections_.fetch_sub(1, std::memory_order_relaxed);
        fail(error);
        return;
    }
    auto connection = std::unique_ptr<TcpConnection>(new TcpConnection(
        target.loop, std::move(socket), message_, options_.on_eof, [this, &target, fd](int) {
            if (!target.loop.defer_after_batch([this, &target, fd] { (void)remove(target, fd); }))
                fail(errno);
        }, limits_, buffer_budget_));
    auto [it, inserted] = target.connections.try_emplace(fd, std::move(connection));
    if (!inserted || !target.loop.add_channel(it->second->channel_)) {
        const int error = inserted ? errno : EEXIST;
        if (inserted) target.connections.erase(it);
        connections_.fetch_sub(1, std::memory_order_relaxed);
        fail(error);
    } else {
        target.loop.metrics().connections_opened.fetch_add(1, std::memory_order_relaxed);
        target.loop.metrics().connections_active.fetch_add(1, std::memory_order_relaxed);
    }
}

bool TcpServer::remove(LoopState& state, int fd) {
    auto it = state.connections.find(fd);
    if (it == state.connections.end()) return true;
    if (!state.loop.remove_channel(it->second->channel_)) {
        fail(errno);
        return false;
    }
    state.connections.erase(it);
    state.loop.metrics().connections_active.fetch_sub(1, std::memory_order_relaxed);
    connections_.fetch_sub(1, std::memory_order_relaxed);
    return true;
}

void TcpServer::fail(int error) {
    int clean = 0;
    error_.compare_exchange_strong(clean, error);
    loop_.quit();
}
