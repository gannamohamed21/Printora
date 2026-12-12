#pragma once
#include "Order.hpp"

namespace printora {

enum class StatusResult {
    Updated, NotFound, InvalidTransition
};

class IOrderService {
public:
    virtual std::vector<Order> listOrders() const = 0;

    virtual StatusResult updateStatus(
        const std::string& id,
        OrderStatus next) = 0;

    virtual ~IOrderService() = default;
};

}
