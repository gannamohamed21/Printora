#include "QueueStrategy.hpp"

#include <algorithm>
#include <cstdint>
#include <stdexcept>
#include <tuple>
#include <utility>

namespace printora {
namespace {
bool earlier(const Order& a, const Order& b) {
    if (a.created_at != b.created_at) return a.created_at < b.created_at;
    // Generated ORD IDs have an unpadded numeric suffix.
    if (a.id.size() != b.id.size()) return a.id.size() < b.id.size();
    return a.id < b.id;
}
std::int64_t workload(const Order& order) {
    return static_cast<std::int64_t>(order.pages) * order.copies;
}
} // namespace

void FIFOStrategy::sort(std::vector<Order>& orders) const {
    std::stable_sort(orders.begin(), orders.end(), earlier);
}

void SJFStrategy::sort(std::vector<Order>& orders) const {
    std::stable_sort(orders.begin(), orders.end(), [](const Order& a, const Order& b) {
        if (workload(a) != workload(b)) return workload(a) < workload(b);
        return earlier(a, b);
    });
}

void UrgentFirstStrategy::sort(std::vector<Order>& orders) const {
    std::stable_sort(orders.begin(), orders.end(), [](const Order& a, const Order& b) {
        if (a.urgent != b.urgent) return a.urgent;
        return earlier(a, b);
    });
}

QueueContext::QueueContext() : strategy_(std::make_unique<FIFOStrategy>()) {}
QueueContext::QueueContext(std::unique_ptr<QueueStrategy> strategy) { setStrategy(std::move(strategy)); }

void QueueContext::setStrategy(std::unique_ptr<QueueStrategy> strategy) {
    if (!strategy) throw std::invalid_argument("Queue strategy cannot be null");
    std::lock_guard<std::mutex> lock(mutex_);
    strategy_ = std::move(strategy);
}

std::vector<Order> QueueContext::schedule(std::vector<Order> pending) const {
    std::lock_guard<std::mutex> lock(mutex_);
    strategy_->sort(pending);
    return pending;
}

} // namespace printora
