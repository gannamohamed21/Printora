#pragma once

#include "IOrderObserver.hpp"
#include "../../shared/OrderEvent.hpp"
#include <mutex>
#include <vector>

namespace printora {
class OrderEventPublisher final : public IOrderEvents {
public:
    void attach(IOrderObserver& observer);
    void detach(IOrderObserver& observer);
    void publish(const OrderEvent& event) override;
private:
    std::mutex mutex_;
    std::vector<IOrderObserver*> observers_;
};
} // namespace printora
