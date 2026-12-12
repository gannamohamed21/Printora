#pragma once

#include "Order.hpp"

#include <optional>

struct sqlite3;

namespace printora {

struct OrderOwner {
    std::int64_t userId;
    std::string campusId, facultyId;
};

class OrderRepository {
public:
    explicit OrderRepository(const std::string& databasePath);
    ~OrderRepository();

    OrderRepository(const OrderRepository&) = delete;
    OrderRepository& operator=(const OrderRepository&) = delete;

    std::string saveOrder(const Order& order, const std::optional<OrderOwner>& owner = {});
    std::vector<Order> listOrders(std::optional<std::int64_t> owner = {}) const;
    std::optional<Order> getOrderById(const std::string& id, std::optional<std::int64_t> owner = {}) const;
    std::string diagnosticCampus(const std::string& id) const noexcept;
    bool updateStatus(const std::string& id, OrderStatus expected, OrderStatus next);

private:
    std::vector<PrintService> loadServices(const std::string& id) const;

    sqlite3* database = nullptr;
};

}
