#pragma once

#include <memory>
#include <mutex>
#include <vector>
#include "../../shared/Order.hpp"

namespace printora {

class QueueStrategy {
public:
    virtual ~QueueStrategy() = default;
    virtual void sort(std::vector<Order>& orders) const = 0;
};

class FIFOStrategy final : public QueueStrategy {
public:
    void sort(std::vector<Order>& orders) const override;
};

class SJFStrategy final : public QueueStrategy {
public:
    void sort(std::vector<Order>& orders) const override;
};

class UrgentFirstStrategy final : public QueueStrategy {
public:
    void sort(std::vector<Order>& orders) const override;
};

class QueueContext {
public:
    QueueContext();
    explicit QueueContext(std::unique_ptr<QueueStrategy> strategy);
    void setStrategy(std::unique_ptr<QueueStrategy> strategy);
    std::vector<Order> schedule(std::vector<Order> pending) const;

private:
    std::unique_ptr<QueueStrategy> strategy_;
    mutable std::mutex mutex_;
};

} // namespace printora
