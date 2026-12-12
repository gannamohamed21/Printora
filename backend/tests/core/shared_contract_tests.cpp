#include "IOrderService.hpp"
#include "OrderEvent.hpp"

#include <iostream>

namespace {

using namespace printora;

class TestOrderService : public IOrderService {
public:
    explicit TestOrderService(const Order& order) : order(order) {}

    std::vector<Order> listOrders() const override {
        return {order};
    }

    StatusResult updateStatus(const std::string& id, OrderStatus next) override {
        if (id != order.id) {
            return StatusResult::NotFound;
        }
        order.status = next;
        return StatusResult::Updated;
    }

private:
    Order order;
};

class TestOrderEvents : public IOrderEvents {
public:
    OrderEvent lastEvent{};

    void publish(const OrderEvent& event) override {
        lastEvent = event;
    }
};

}

int main() {
    Order order{};
    order.id = "order-1";
    order.student_name = "Ganna";
    order.title = "Design Patterns";
    order.type = OrderType::Document;
    order.pages = 12;
    order.copies = 2;
    order.urgent = true;
    order.services = {PrintService::ColorPrinting, PrintService::Binding};
    order.total_piastres = 3500;
    order.status = OrderStatus::Pending;
    order.created_at = "2026-12-09T10:30:00Z";

    const OrderEvent created{EventType::Created, order};
    TestOrderEvents eventRecorder;
    IOrderEvents& events = eventRecorder;
    events.publish(created);

    const Order& published = eventRecorder.lastEvent.order;
    if (eventRecorder.lastEvent.type != EventType::Created ||
        published.id != "order-1" || published.student_name != "Ganna" ||
        published.title != "Design Patterns" || published.type != OrderType::Document ||
        published.pages != 12 || published.copies != 2 || !published.urgent ||
        published.services != order.services || published.total_piastres != 3500 ||
        published.status != OrderStatus::Pending ||
        published.created_at != "2026-12-09T10:30:00Z") {
        std::cerr << "The published event did not preserve the order fields.\n";
        return 1;
    }

    TestOrderService testService(order);
    IOrderService& service = testService;
    const auto orders = service.listOrders();
    if (orders.size() != 1 || orders.front().id != order.id ||
        orders.front().status != OrderStatus::Pending) {
        std::cerr << "The service did not list the expected order.\n";
        return 1;
    }

    if (service.updateStatus(order.id, OrderStatus::Printing) != StatusResult::Updated ||
        service.updateStatus("missing", OrderStatus::Ready) != StatusResult::NotFound ||
        service.listOrders().front().status != OrderStatus::Printing) {
        std::cerr << "The service did not return the expected update results.\n";
        return 1;
    }

    return 0;
}
