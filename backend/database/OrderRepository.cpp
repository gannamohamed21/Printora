#include "OrderRepository.hpp"
#include "OrderSchema.hpp"

#include "Sqlite.hpp"
#include <utility>
namespace printora { namespace {
using db::Statement; using db::execute;
const char* databaseValue(OrderType type) {
    switch (type) {
    case OrderType::Document: return "document";
    case OrderType::Presentation: return "presentation";
    case OrderType::Poster: return "poster";
    }
    throw std::invalid_argument("Invalid order type.");
}

const char* databaseValue(OrderStatus status) {
    switch (status) {
    case OrderStatus::Pending: return "pending";
    case OrderStatus::Printing: return "printing";
    case OrderStatus::Ready: return "ready";
    case OrderStatus::Completed: return "completed";
    }
    throw std::invalid_argument("Invalid order status.");
}

const char* databaseValue(PrintService service) {
    switch (service) {
    case PrintService::ColorPrinting: return "color_printing";
    case PrintService::Binding: return "binding";
    case PrintService::Lamination: return "lamination";
    }
    throw std::invalid_argument("Invalid printing service.");
}

OrderType readType(const std::string& value) {
    if (value == "document") return OrderType::Document;
    if (value == "presentation") return OrderType::Presentation;
    if (value == "poster") return OrderType::Poster;
    throw std::runtime_error("Unknown order type in database: " + value);
}

OrderStatus readStatus(const std::string& value) {
    if (value == "pending") return OrderStatus::Pending;
    if (value == "printing") return OrderStatus::Printing;
    if (value == "ready") return OrderStatus::Ready;
    if (value == "completed") return OrderStatus::Completed;
    throw std::runtime_error("Unknown order status in database: " + value);
}

PrintService readService(const std::string& value) {
    if (value == "color_printing") return PrintService::ColorPrinting;
    if (value == "binding") return PrintService::Binding;
    if (value == "lamination") return PrintService::Lamination;
    throw std::runtime_error("Unknown printing service in database: " + value);
}

Order readOrder(const Statement& row) {
    return {row.text(0), row.text(1), row.text(2), readType(row.text(3)),
            row.integer(4), row.integer(5), row.integer(6) != 0, {},
            row.number(7), readStatus(row.text(8)), row.text(9)};
}

}

OrderRepository::OrderRepository(const std::string& databasePath) {
    try {
        if (sqlite3_open(databasePath.c_str(), &database) != SQLITE_OK) {
            throw std::runtime_error("Could not open SQLite database '" + databasePath +
                                     "': " + sqlite3_errmsg(database));
        }
        execute(database, "PRAGMA foreign_keys = ON");
        execute(database, "BEGIN");
        execute(database, orderSchema);
        execute(database, "COMMIT");
    } catch (...) {
        sqlite3_close(database);
        throw;
    }
}

OrderRepository::~OrderRepository() {
    sqlite3_close(database);
}

std::string OrderRepository::saveOrder(const Order& order, const std::optional<OrderOwner>& owner) {
    execute(database, "BEGIN IMMEDIATE");
    try {
        Statement insert(database,
            "INSERT INTO orders (student_name, title, type, pages, copies, urgent, "
            "total_piastres, status, created_at) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?) RETURNING id");
        insert.bindText(1, order.student_name);
        insert.bindText(2, order.title);
        insert.bindText(3, databaseValue(order.type));
        insert.bindNumber(4, order.pages);
        insert.bindNumber(5, order.copies);
        insert.bindNumber(6, order.urgent);
        insert.bindNumber(7, order.total_piastres);
        insert.bindText(8, databaseValue(order.status));
        insert.bindText(9, order.created_at);
        if (!insert.next()) {
            throw std::runtime_error("SQLite did not return an ID for the new order.");
        }
        std::string id = insert.text(0);
        insert.next();
        if (owner) {
            Statement snapshot(database, "UPDATE orders SET student_user_id=?,campus_id=?,faculty_id=? WHERE id=?");
            snapshot.bindNumber(1,owner->userId);
            snapshot.bindText(2,owner->campusId);
            snapshot.bindText(3,owner->facultyId);
            snapshot.bindText(4,id);
            snapshot.next();
        }
        for (std::size_t position = 0; position < order.services.size(); ++position) {
            Statement service(database,
                "INSERT INTO order_services (order_id, position, service) VALUES (?, ?, ?)");
            service.bindText(1, id);
            service.bindNumber(2, static_cast<std::int64_t>(position));
            service.bindText(3, databaseValue(order.services[position]));
            service.next();
        }

        execute(database, "COMMIT");
        return id;
    } catch (...) {
        sqlite3_exec(database, "ROLLBACK", nullptr, nullptr, nullptr);
        throw;
    }
}

std::vector<Order> OrderRepository::listOrders(std::optional<std::int64_t> owner) const {
    std::string sql = "SELECT id, student_name, title, type, pages, copies, urgent, total_piastres, status, created_at FROM orders";
    if (owner) sql += " WHERE student_user_id = ? ORDER BY sequence DESC";
    Statement rows(database,sql.c_str());
    if (owner) rows.bindNumber(1,*owner);
    std::vector<Order> orders;
    while (rows.next()) {
        Order order = readOrder(rows);
        order.services = loadServices(order.id);
        orders.push_back(std::move(order));
    }
    return orders;
}

std::optional<Order> OrderRepository::getOrderById(const std::string& id, std::optional<std::int64_t> owner) const {
    std::string sql = "SELECT id, student_name, title, type, pages, copies, urgent, total_piastres, status, created_at FROM orders WHERE id = ?";
    if (owner) sql += " AND student_user_id = ?";
    Statement row(database,sql.c_str());
    row.bindText(1, id);
    if (owner) row.bindNumber(2,*owner);
    if (!row.next()) {
        return std::nullopt;
    }

    Order order = readOrder(row);
    order.services = loadServices(order.id);
    return order;
}

std::string OrderRepository::diagnosticCampus(const std::string& id) const noexcept {
    try {
        Statement row(database, "SELECT coalesce(campus_id,'') FROM orders WHERE id=?");
        row.bindText(1, id);
        if (row.next()) return row.text(0);
    } catch (...) { /* Campus metadata is optional in diagnostics. */ }
    return {};
}

bool OrderRepository::updateStatus(const std::string& id, OrderStatus expected, OrderStatus next) {
    Statement update(database, "UPDATE orders SET status = ? WHERE id = ? AND status = ?");
    update.bindText(1, databaseValue(next));
    update.bindText(2, id);
    update.bindText(3, databaseValue(expected));
    update.next();
    return sqlite3_changes(database) == 1;
}

std::vector<PrintService> OrderRepository::loadServices(const std::string& id) const {
    Statement rows(database, "SELECT service FROM order_services WHERE order_id = ? ORDER BY position");
    rows.bindText(1, id);
    std::vector<PrintService> services;
    while (rows.next()) {
        services.push_back(readService(rows.text(0)));
    }
    return services;
}

}

