#pragma once

#include "../../shared/OrderEvent.hpp"

namespace printora {
class IOrderObserver {
public:
    virtual ~IOrderObserver() = default;
    virtual void update(const OrderEvent& event) = 0;
};
} // namespace printora
