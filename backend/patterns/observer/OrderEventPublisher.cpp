#include "OrderEventPublisher.hpp"
#include "PatternMonitor.hpp"
#include <algorithm>

namespace printora {
void OrderEventPublisher::attach(IOrderObserver& observer) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (std::find(observers_.begin(), observers_.end(), &observer) == observers_.end())
        observers_.push_back(&observer);
}
void OrderEventPublisher::detach(IOrderObserver& observer) {
    std::lock_guard<std::mutex> lock(mutex_);
    observers_.erase(std::remove(observers_.begin(), observers_.end(), &observer), observers_.end());
}
void OrderEventPublisher::publish(const OrderEvent& event) {
    // Keep detach from returning while an observer is being called. The references
    // are non-owning, so this also protects an observer being destroyed after detach.
    std::lock_guard<std::mutex> lock(mutex_);
    monitor::record(monitor::Pattern::Observer, "OrderEventPublisher", "Publish",
                    event.type == EventType::Created ? "Order Created" : "Order Status Changed", event.order.id);
    for (auto* observer : observers_) {
        if (!observer) continue;
        try { observer->update(event); }
        catch (...) { /* A notification failure must not undo a persisted order change. */ }
    }
}
} // namespace printora
