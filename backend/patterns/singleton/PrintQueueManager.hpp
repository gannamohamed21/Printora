#pragma once

#include "IOrderService.hpp"
#include "OrderEvent.hpp"
#include "OrderRepository.hpp"

#include <memory>

namespace printora {

class PrintQueueManager : public IOrderService {
public:
    static PrintQueueManager& getInstance();

    PrintQueueManager(const PrintQueueManager&) = delete;
    PrintQueueManager& operator=(const PrintQueueManager&) = delete;

    // Opens the database and borrows the publisher, which must outlive calls using it.
    void initialize(const std::string& databasePath, IOrderEvents& events);

    // Trims surrounding whitespace and limits names to 100 bytes and titles to 200 bytes.
    Order createOrder(
        const std::string& studentName,
        const std::string& title,
        OrderType type,
        int pages,
        int copies,
        bool urgent,
        const std::vector<PrintService>& services,
        const std::optional<OrderOwner>& owner = {});

    std::optional<Order> getOrderById(const std::string& id) const;
    std::optional<Order> getStudentOrder(const std::string& id, std::int64_t owner) const;
    std::vector<Order> listStudentOrders(std::int64_t owner) const;
    std::vector<Order> listOrders() const override;
    StatusResult updateStatus(const std::string& id, OrderStatus next) override;

private:
    PrintQueueManager() = default;
    ~PrintQueueManager() override = default;

    OrderRepository& getRepository();
    const OrderRepository& getRepository() const;

    std::unique_ptr<OrderRepository> repository;
    IOrderEvents* events = nullptr;
};

}
