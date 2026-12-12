#include "PrintQueueManager.hpp"
#include "PricingService.hpp"
#include "PatternMonitor.hpp"

#include <ctime>
#include <stdexcept>

namespace printora {
namespace {

std::string validatedText(const std::string& value, const char* field, std::size_t maxLength) {
    const char* whitespace = " \t\n\r\f\v";
    const auto first = value.find_first_not_of(whitespace);
    if (first == std::string::npos) {
        throw std::invalid_argument(std::string(field) + " must not be blank.");
    }
    const auto length = value.find_last_not_of(whitespace) - first + 1;
    if (length > maxLength) {
        throw std::invalid_argument(std::string(field) + " must be at most " +
                                    std::to_string(maxLength) + " bytes.");
    }
    return value.substr(first, length);
}

std::string utcTimestamp() {
    const std::time_t now = std::time(nullptr);
    const std::tm* utc = std::gmtime(&now);
    char timestamp[21];
    if (!utc || std::strftime(timestamp, sizeof timestamp, "%Y-%m-%dT%H:%M:%SZ", utc) != 20) {
        throw std::runtime_error("Could not generate a UTC order timestamp.");
    }
    return timestamp;
}

bool validTransition(OrderStatus current, OrderStatus next) {
    return (current == OrderStatus::Pending && next == OrderStatus::Printing) ||
           (current == OrderStatus::Printing && next == OrderStatus::Ready) ||
           (current == OrderStatus::Ready && next == OrderStatus::Completed);
}

}

PrintQueueManager& PrintQueueManager::getInstance() {
    static PrintQueueManager manager;
    return manager;
}

void PrintQueueManager::initialize(const std::string& databasePath, IOrderEvents& events) {
    repository = std::make_unique<OrderRepository>(databasePath);
    this->events = &events;
}

OrderRepository& PrintQueueManager::getRepository() {
    if (!repository) {
        throw std::logic_error("PrintQueueManager must be initialized before use.");
    }
    return *repository;
}

const OrderRepository& PrintQueueManager::getRepository() const {
    if (!repository) {
        throw std::logic_error("PrintQueueManager must be initialized before use.");
    }
    return *repository;
}

Order PrintQueueManager::createOrder(
    const std::string& studentName,
    const std::string& title,
    OrderType type,
    int pages,
    int copies,
    bool urgent,
    const std::vector<PrintService>& services,
    const std::optional<OrderOwner>& owner
) {
    auto& orders = getRepository();
    Order order{};
    order.student_name = validatedText(studentName, "Student name", 100);
    order.title = validatedText(title, "Order title", 200);
    const monitor::Context diagnostics(owner ? std::string_view(owner->campusId) : std::string_view{}, "Order creation");
    order.total_piastres = PricingService{}.quote(type, pages, copies, services).total_piastres;
    order.type = type;
    order.pages = pages;
    order.copies = copies;
    order.urgent = urgent;
    order.services = services;
    order.status = OrderStatus::Pending;
    order.created_at = utcTimestamp();
    order.id = orders.saveOrder(order,owner);
    monitor::record(monitor::Pattern::Singleton, "PrintQueueManager", "Create order",
                    "The shared queue manager saved the order.", order.id);

    events->publish({EventType::Created, order});
    return order;
}

std::optional<Order> PrintQueueManager::getOrderById(const std::string& id) const {
    return getRepository().getOrderById(id);
}

std::optional<Order> PrintQueueManager::getStudentOrder(const std::string& id, std::int64_t owner) const {
    return getRepository().getOrderById(id,owner);
}

std::vector<Order> PrintQueueManager::listStudentOrders(std::int64_t owner) const {
    return getRepository().listOrders(owner);
}

std::vector<Order> PrintQueueManager::listOrders() const {
    return getRepository().listOrders();
}

StatusResult PrintQueueManager::updateStatus(const std::string& id, OrderStatus next) {
    auto& orders = getRepository();
    auto order = orders.getOrderById(id);
    if (!order) {
        return StatusResult::NotFound;
    }
    if (!validTransition(order->status, next)) {
        return StatusResult::InvalidTransition;
    }
    if (!orders.updateStatus(id, order->status, next)) {
        throw std::runtime_error("SQLite did not update the status for order " + id + ".");
    }

    const auto campus = orders.diagnosticCampus(id);
    const monitor::Context diagnostics(campus);
    monitor::record(monitor::Pattern::Singleton, "PrintQueueManager", "Update status",
                    "The shared queue manager persisted the status transition.", id);
    order->status = next;
    events->publish({EventType::StatusChanged, *order});
    return StatusResult::Updated;
}

}
