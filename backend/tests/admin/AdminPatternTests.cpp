#include "../../admin/AdminObservers.hpp"
#include "../../patterns/observer/OrderEventPublisher.hpp"
#include "../../patterns/strategy/QueueStrategy.hpp"

#define CHECK(condition) do { if (!(condition)) throw std::runtime_error(#condition); } while (false)
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
using namespace printora;

Order makeOrder(const std::string& id, int pages, int copies, bool urgent, const std::string& createdAt) {
    Order order{};
    order.id = id;
    order.student_name = "Test student";
    order.title = "Test job";
    order.type = OrderType::Document;
    order.pages = pages;
    order.copies = copies;
    order.urgent = urgent;
    order.status = OrderStatus::Pending;
    order.created_at = createdAt;
    return order;
}

std::vector<std::string> ids(const std::vector<Order>& orders) {
    std::vector<std::string> result;
    for (const auto& order : orders) result.push_back(order.id);
    return result;
}

class CountingObserver final : public IOrderObserver {
public:
    void update(const OrderEvent&) override { ++updates; }
    int updates = 0;
};

class FailingObserver final : public IOrderObserver {
public:
    void update(const OrderEvent&) override { throw std::runtime_error("expected test failure"); }
};

void testStrategies() {
    const std::vector<Order> arrivals = {
        makeOrder("A", 20, 2, false, "2026-12-08T10:00:00Z"),
        makeOrder("B", 10, 1, false, "2026-12-08T10:01:00Z"),
        makeOrder("C", 30, 1, true, "2026-12-08T10:02:00Z")
    };

    QueueContext queue;
    CHECK(ids(queue.schedule(arrivals)) == std::vector<std::string>({"A", "B", "C"}));

    queue.setStrategy(std::make_unique<SJFStrategy>());
    CHECK(ids(queue.schedule(arrivals)) == std::vector<std::string>({"B", "C", "A"}));

    queue.setStrategy(std::make_unique<UrgentFirstStrategy>());
    CHECK(ids(queue.schedule(arrivals)) == std::vector<std::string>({"C", "A", "B"}));

    // Scheduling sorts a copy and never changes the original order vector.
    CHECK(ids(arrivals) == std::vector<std::string>({"A", "B", "C"}));

    const std::vector<Order> sameSecond = {
        makeOrder("ORD-10000", 1, 1, false, "2026-12-08T10:00:00Z"),
        makeOrder("ORD-9999", 1, 1, false, "2026-12-08T10:00:00Z")
    };
    const std::vector<std::string> expected = {"ORD-9999", "ORD-10000"};
    CHECK(ids(queue.schedule(sameSecond)) == expected);
    queue.setStrategy(std::make_unique<FIFOStrategy>());
    CHECK(ids(queue.schedule(sameSecond)) == expected);
    queue.setStrategy(std::make_unique<SJFStrategy>());
    CHECK(ids(queue.schedule(sameSecond)) == expected);
}

void testObservers() {
    OrderEventPublisher publisher;
    DashboardObserver dashboard;
    NotificationObserver notifications;
    CountingObserver detachable;
    FailingObserver failing;

    publisher.attach(dashboard);
    publisher.attach(notifications);
    publisher.attach(detachable);
    publisher.attach(detachable); // Attaching twice registers only once.
    publisher.attach(failing);

    for (int index = 1; index <= 22; ++index) {
        Order order = makeOrder("ORD-" + std::to_string(index), 1, 1, false,
                                "2026-12-08T10:00:00Z");
        order.status = OrderStatus::Printing;
        publisher.publish({EventType::StatusChanged, order});
    }

    CHECK(dashboard.revision() == 22);
    CHECK(detachable.updates == 22);
    const auto latest = notifications.latest();
    CHECK(latest.size() == 20);
    CHECK(latest.front().id == 3);
    CHECK(latest.back().id == 22);

    publisher.detach(detachable);
    Order nextOrder = makeOrder("ORD-23", 1, 1, false, "2026-12-08T10:23:00Z");
    publisher.publish({EventType::Created, nextOrder});
    CHECK(detachable.updates == 22);
    CHECK(dashboard.revision() == 23);
}
} // namespace

int main() {
    testStrategies();
    testObservers();
    std::cout << "Admin Strategy and Observer checks passed.\n";
}

