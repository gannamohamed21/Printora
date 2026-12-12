#include "DatabaseTestSupport.hpp"
#include "PrintQueueManager.hpp"

#ifdef PRINTORA_USE_WINSQLITE
#include <winsqlite3.h>
#else
#include <sqlite3.h>
#endif

#include <iostream>
#include <regex>

namespace printora {
namespace {

class RecordingEvents : public IOrderEvents {
public:
    explicit RecordingEvents(const std::string& databasePath) : reader(databasePath) {}

    void publish(const OrderEvent& event) override {
        const auto saved = reader.getOrderById(event.order.id);
        check(saved && saved->status == event.order.status &&
              saved->services == event.order.services &&
              saved->total_piastres == event.order.total_piastres,
              "The event was published before the order data was committed.");
        published.push_back(event);
    }

    std::vector<OrderEvent> published;

private:
    OrderRepository reader;
};

void executeTestSql(const std::string& path, const char* sql) {
    sqlite3* database = nullptr;
    const int opened = sqlite3_open(path.c_str(), &database);
    const std::unique_ptr<sqlite3, decltype(&sqlite3_close)> connection(database, sqlite3_close);
    check(opened == SQLITE_OK, "Could not open the test database for failure injection.");
    if (sqlite3_exec(database, sql, nullptr, nullptr, nullptr) != SQLITE_OK) {
        throw std::runtime_error(sqlite3_errmsg(database));
    }
}

void testQueue(PrintQueueManager& queue, RecordingEvents& events, const std::string& path) {
    check(&queue == &PrintQueueManager::getInstance(), "getInstance returned different objects.");
    const auto services = {PrintService::ColorPrinting, PrintService::Binding, PrintService::Lamination};
    const auto order = queue.createOrder(" Ganna ", " Design Patterns ", OrderType::Document,
                                         10, 2, true, services);
    check(order.total_piastres == 8500 && order.urgent, "The urgent order price is incorrect.");
    check(order.student_name == "Ganna" && order.title == "Design Patterns",
          "The queue did not trim the name and title.");
    check(order.status == OrderStatus::Pending, "New orders should start Pending.");
    const std::regex timestampPattern(R"(\d{4}-\d{2}-\d{2}T\d{2}:\d{2}:\d{2}Z)");
    check(std::regex_match(order.created_at, timestampPattern), "Invalid UTC timestamp format.");
    check(events.published.size() == 1 && events.published.front().type == EventType::Created &&
          events.published.front().order.id == order.id, "Expected one Created event.");

    bool rejectedBlank = false;
    try {
        queue.createOrder(" \t", "Title", OrderType::Document, 1, 1, false, {});
    } catch (const std::invalid_argument&) {
        rejectedBlank = true;
    }
    check(rejectedBlank, "A blank student name was accepted.");

    bool rejectedTitle = false;
    try {
        queue.createOrder("Student", std::string(201, 'x'), OrderType::Document, 1, 1, false, {});
    } catch (const std::invalid_argument&) {
        rejectedTitle = true;
    }
    check(rejectedTitle, "An oversized title was accepted.");

    bool rejectedPages = false;
    try {
        queue.createOrder("Student", "Title", OrderType::Document, 0, 1, false, {});
    } catch (const std::invalid_argument&) {
        rejectedPages = true;
    }
    check(rejectedPages, "Order creation did not reuse pricing validation.");

    check(queue.updateStatus(order.id, OrderStatus::Ready) == StatusResult::InvalidTransition,
          "Skipping a status was accepted.");
    check(queue.updateStatus(order.id, OrderStatus::Pending) == StatusResult::InvalidTransition,
          "A repeated status was accepted.");
    check(queue.updateStatus(order.id, static_cast<OrderStatus>(99)) == StatusResult::InvalidTransition,
          "An invalid status enum was accepted.");
    check(queue.updateStatus("ORD-9999", OrderStatus::Printing) == StatusResult::NotFound,
          "An unknown ID should return NotFound.");
    check(events.published.size() == 1 && queue.listOrders().size() == 1,
          "Invalid operations published an event or saved an order.");

    executeTestSql(path,
        "CREATE TRIGGER reject_service BEFORE INSERT ON order_services "
        "WHEN NEW.position = 1 BEGIN SELECT RAISE(ABORT, 'test insert failure'); END;"
        "CREATE TRIGGER reject_status BEFORE UPDATE OF status ON orders "
        "BEGIN SELECT RAISE(ABORT, 'test update failure'); END;");

    bool insertFailed = false;
    try {
        queue.createOrder("Student", "Failing order", OrderType::Document, 1, 1, false, services);
    } catch (const std::runtime_error& error) {
        insertFailed = std::string(error.what()).find("test insert failure") != std::string::npos;
    }
    check(insertFailed && queue.listOrders().size() == 1,
          "The failed service insert did not report an error and roll back the order.");

    bool updateFailed = false;
    try {
        queue.updateStatus(order.id, OrderStatus::Printing);
    } catch (const std::runtime_error& error) {
        updateFailed = std::string(error.what()).find("test update failure") != std::string::npos;
    }
    const auto unchanged = queue.getOrderById(order.id);
    check(updateFailed && unchanged && unchanged->status == OrderStatus::Pending &&
          events.published.size() == 1, "A failed write changed state or published a success event.");
    executeTestSql(path, "DROP TRIGGER reject_service; DROP TRIGGER reject_status;");

    std::size_t expectedEvents = 1;
    for (const auto next : {OrderStatus::Printing, OrderStatus::Ready, OrderStatus::Completed}) {
        check(queue.updateStatus(order.id, next) == StatusResult::Updated,
              "A valid status transition did not succeed.");
        ++expectedEvents;
        check(events.published.size() == expectedEvents &&
              events.published.back().type == EventType::StatusChanged &&
              events.published.back().order.id == order.id &&
              events.published.back().order.status == next,
              "Expected one StatusChanged event with the new status.");
        if (next == OrderStatus::Printing) {
            check(queue.updateStatus(order.id, OrderStatus::Pending) == StatusResult::InvalidTransition &&
                  events.published.size() == expectedEvents, "Reversing a status was accepted.");
        }
    }

    check(queue.updateStatus(order.id, OrderStatus::Ready) == StatusResult::InvalidTransition &&
          events.published.size() == expectedEvents, "A completed order was changed.");
}

}
}

int main() {
    using namespace printora;
    try {
        TemporaryDatabase temporary;
        const auto path = temporary.path();
        RecordingEvents events(path);
        auto& queue = PrintQueueManager::getInstance();
        queue.initialize(path, events);
        try {
            testQueue(queue, events, path);
        } catch (...) {
            queue.initialize(":memory:", events);
            throw;
        }
        queue.initialize(":memory:", events);
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
