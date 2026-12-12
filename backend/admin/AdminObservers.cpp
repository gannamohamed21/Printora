#include "AdminObservers.hpp"
#include "PatternMonitor.hpp"
#include "../database/Sqlite.hpp"
#include <ctime>

namespace printora {
namespace {
std::string eventMessage(const OrderEvent& event) {
    const std::string id = event.order.id;
    if (event.type == EventType::Created) return id + " was added to the queue";
    const char* status = "updated";
    switch (event.order.status) {
        case OrderStatus::Pending: status = "pending"; break;
        case OrderStatus::Printing: status = "printing"; break;
        case OrderStatus::Ready: status = "ready"; break;
        case OrderStatus::Completed: status = "completed"; break;
    }
    return id + " is " + status;
}

std::string notificationTime() {
    const auto now = std::time(nullptr);
    const auto* utc = std::gmtime(&now);
    char buffer[21]{};
    return utc && std::strftime(buffer,sizeof buffer,"%Y-%m-%dT%H:%M:%SZ",utc) ? buffer : "";
}
}
void DashboardObserver::update(const OrderEvent& event) {
    std::lock_guard<std::mutex> lock(mutex_);
    ++revision_;
    monitor::record(monitor::Pattern::Observer, "DashboardObserver", "Deliver",
                    event.type == EventType::Created ? "Order Created" : "Order Status Changed", event.order.id);
}
std::uint64_t DashboardObserver::revision() const {
    std::lock_guard<std::mutex> lock(mutex_);
    return revision_;
}
NotificationObserver::NotificationObserver(const std::string& databasePath) {
    try {
        if (sqlite3_open(databasePath.c_str(), &database_) != SQLITE_OK)
            throw db::databaseError(database_, "Open admin notifications");
        db::execute(database_,
            "CREATE TABLE IF NOT EXISTS admin_notifications ("
            "id INTEGER PRIMARY KEY AUTOINCREMENT, message TEXT NOT NULL, order_id TEXT NOT NULL, "
            "created_at TEXT NOT NULL, read INTEGER NOT NULL DEFAULT 0 CHECK(read IN (0,1)))");
    } catch (...) { sqlite3_close(database_); throw; }
}

NotificationObserver::~NotificationObserver() { sqlite3_close(database_); }

void NotificationObserver::update(const OrderEvent& event) {
    std::lock_guard<std::mutex> lock(mutex_);
    db::execute(database_, "BEGIN IMMEDIATE");
    try {
        db::Statement insert(database_, "INSERT INTO admin_notifications(message,order_id,created_at) VALUES (?,?,?)");
        insert.bindText(1, eventMessage(event));
        insert.bindText(2, event.order.id);
        insert.bindText(3, notificationTime());
        insert.next();
        db::execute(database_, "DELETE FROM admin_notifications WHERE id IN "
            "(SELECT id FROM admin_notifications ORDER BY id DESC LIMIT -1 OFFSET 20)");
        db::execute(database_, "COMMIT");
    } catch (...) {
        sqlite3_exec(database_, "ROLLBACK", nullptr, nullptr, nullptr);
        throw;
    }
    monitor::record(monitor::Pattern::Observer, "NotificationObserver", "Deliver",
                    event.type == EventType::Created ? "Order Created" : "Order Status Changed", event.order.id);
}

void NotificationObserver::apply(const std::vector<std::int64_t>& ids, const char* allSql, const char* singleSql) {
    std::lock_guard<std::mutex> lock(mutex_);
    if (ids.empty()) {
        db::execute(database_, allSql);
        return;
    }
    db::execute(database_, "BEGIN IMMEDIATE");
    try {
        for (const auto id : ids) {
            db::Statement row(database_, singleSql);
            row.bindNumber(1, id);
            row.next();
        }
        db::execute(database_, "COMMIT");
    } catch (...) {
        sqlite3_exec(database_, "ROLLBACK", nullptr, nullptr, nullptr);
        throw;
    }
}

void NotificationObserver::clear(const std::vector<std::int64_t>& ids) {
    apply(ids, "DELETE FROM admin_notifications", "DELETE FROM admin_notifications WHERE id=?");
}

void NotificationObserver::markRead(const std::vector<std::int64_t>& ids) {
    apply(ids, "UPDATE admin_notifications SET read=1", "UPDATE admin_notifications SET read=1 WHERE id=?");
}

std::vector<AdminNotification> NotificationObserver::latest(std::size_t limit) const {
    std::lock_guard<std::mutex> lock(mutex_);
    db::Statement rows(database_, "SELECT id,message,order_id,created_at,read FROM "
        "(SELECT * FROM admin_notifications ORDER BY id DESC LIMIT ?) ORDER BY id");
    rows.bindNumber(1, static_cast<std::int64_t>(limit));
    std::vector<AdminNotification> result;
    while (rows.next()) result.push_back({static_cast<std::uint64_t>(rows.number(0)),
        rows.text(1), rows.text(2), rows.text(3), rows.integer(4) != 0});
    return result;
}

} // namespace printora
