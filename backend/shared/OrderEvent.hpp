#pragma once
#include "Order.hpp"

namespace printora {

enum class EventType { Created, StatusChanged };

struct OrderEvent {
    EventType type;
    Order order;
};

class IOrderEvents {
public:
    virtual void publish(const OrderEvent& event) = 0;

    virtual ~IOrderEvents() = default;
};

}
