#include "CampusService.hpp"
#include "PatternMonitor.hpp"
#include "../patterns/strategy/QueueStrategy.hpp"
#include "../database/Sqlite.hpp"
#include <algorithm>
#include <iostream>
#include <tuple>

namespace printora {
using db::Statement;
using db::execute;

std::string campusStatus(OrderStatus status) {
    switch (status) {
    case OrderStatus::Pending: return "pending";
    case OrderStatus::Printing: return "printing";
    case OrderStatus::Ready: return "ready";
    case OrderStatus::Completed: return "completed";
    }
    throw std::logic_error("Unknown order status.");
}

bool containsSearch(std::string value,std::string search) {
    auto lower = [](char& ch) { if (ch >= 'A' && ch <= 'Z') ch += 'a' - 'A'; };
    for (auto& ch : value) lower(ch);
    for (auto& ch : search) lower(ch);
    return value.find(search) != std::string::npos;
}

CampusService::CampusService(const std::string& path) {
    try {
        if (sqlite3_open(path.c_str(),&database) != SQLITE_OK) throw db::databaseError(database,"Open campus database");
        execute(database,"PRAGMA foreign_keys=ON");
    } catch (...) { sqlite3_close(database); throw; }
}
CampusService::~CampusService() { sqlite3_close(database); }

void CampusService::validate(const CampusFilter& filter) const {
    if (!filter.campus.empty()) {
        Statement row(database,"SELECT 1 FROM campuses WHERE id=?");
        row.bindText(1,filter.campus);
        if (!row.next()) throw std::invalid_argument("Unknown campus.");
    }
    if (!filter.faculty.empty()) {
        Statement row(database,"SELECT 1 FROM faculties WHERE id=? AND (?='' OR campus_id=?)");
        row.bindText(1,filter.faculty);
        row.bindText(2,filter.campus);
        row.bindText(3,filter.campus);
        if (!row.next()) throw std::invalid_argument("Unknown faculty for the selected campus.");
    }
    if (!filter.status.empty() && filter.status != "pending" && filter.status != "printing" &&
        filter.status != "ready" && filter.status != "completed") throw std::invalid_argument("Unknown order status.");
    if (filter.search.size() > 200) throw std::invalid_argument("Search is too long.");
}

std::map<std::string,OrderLocation> CampusService::locations() const {
    Statement rows(database,"SELECT o.id,coalesce(o.campus_id,''),coalesce(o.faculty_id,''),"
                            "coalesce(o.student_user_id,0),coalesce(u.student_id,'') "
                            "FROM orders o LEFT JOIN users u ON u.id=o.student_user_id");
    std::map<std::string,OrderLocation> result;
    while (rows.next()) result.emplace(rows.text(0),OrderLocation{rows.text(1),rows.text(2),rows.number(3),rows.text(4)});
    return result;
}

std::vector<Order> CampusService::filterOrders(const IOrderService& service,const CampusFilter& filter) const {
    validate(filter);
    auto orders = service.listOrders();
    const auto snapshots = locations();
    orders.erase(std::remove_if(orders.begin(),orders.end(),[&](const Order& order) {
        const auto& location = snapshots.at(order.id);
        return location.owner == 0 || (!filter.campus.empty() && location.campus != filter.campus) ||
            (!filter.faculty.empty() && location.faculty != filter.faculty) ||
            (!filter.status.empty() && campusStatus(order.status) != filter.status) ||
            !containsSearch(order.id + " " + order.student_name + " " + order.title,filter.search);
    }),orders.end());
    return orders;
}

bool CampusService::hasOwnedOrder(const std::string& id) const {
    Statement row(database, "SELECT 1 FROM orders WHERE id=? AND student_user_id IS NOT NULL");
    row.bindText(1, id);
    return row.next();
}

std::string CampusService::strategy(const std::string& campus) const {
    validate({campus,{},{},{}});
    Statement row(database,"SELECT strategy FROM campus_strategies WHERE campus_id=?");
    row.bindText(1,campus);
    return row.next() ? row.text(0) : "fifo";
}

namespace {
const char* strategyClass(std::string_view strategy) {
    if (strategy == "sjf") return "SJFStrategy";
    if (strategy == "urgent_first") return "UrgentFirstStrategy";
    return "FIFOStrategy";
}
}

void CampusService::changeStrategy(const std::string& campus,const std::string& value) {
    if (campus.empty()) throw std::invalid_argument("Select an ECU campus.");
    validate({campus,{},{},{}});
    if (value != "fifo" && value != "sjf" && value != "urgent_first") throw std::invalid_argument("Unknown strategy.");
    std::string previous;
    try { previous = strategy(campus); } catch (...) {}
    Statement row(database,"INSERT INTO campus_strategies VALUES (?,?) ON CONFLICT(campus_id) DO UPDATE SET strategy=excluded.strategy");
    row.bindText(1,campus);
    row.bindText(2,value);
    row.next();
    if (!previous.empty() && previous != value) {
        int count = -1;
        try {
            Statement pending(database, "SELECT count(*) FROM orders WHERE campus_id=? AND status='pending'");
            pending.bindText(1,campus);
            if (pending.next()) count = pending.integer(0);
        } catch (...) {}
        monitor::strategyChanged(campus, strategyClass(value), previous, value, count);
    }
}

std::vector<Order> CampusService::queue(const IOrderService& service,const std::string& campus,const std::string& selected) const {
    auto pending = filterOrders(service,{campus,{},"pending",{}});
    QueueContext context;
    if (selected == "sjf") context.setStrategy(std::make_unique<SJFStrategy>());
    else if (selected == "urgent_first") context.setStrategy(std::make_unique<UrgentFirstStrategy>());
    auto scheduled = context.schedule(std::move(pending));
    // Stable fingerprint of the ordered IDs, including a separator between IDs.
    std::uint64_t signature = 14695981039346656037ULL;
    for (const auto& order : scheduled) {
        for (const unsigned char ch : order.id) signature = (signature ^ ch) * 1099511628211ULL;
        signature *= 1099511628211ULL;
    }
    monitor::queueScheduled(campus, strategyClass(selected), selected, static_cast<int>(scheduled.size()), signature);
    return scheduled;
}

void CampusService::notify(const OrderEvent& event) {
    const auto status = campusStatus(event.order.status);
    const auto message = event.order.id + (event.type == EventType::Created ? " was created." :
         status == "ready" ? " is ready for pickup." : " is now " + status + ".");
    Statement insert(database,"INSERT INTO student_notifications(user_id,order_id,status,message) "
                              "SELECT student_user_id,id,?,? FROM orders WHERE id=? AND student_user_id IS NOT NULL "
                              "ON CONFLICT(order_id,status) DO NOTHING");
    insert.bindText(1,status);
    insert.bindText(2,message);
    insert.bindText(3,event.order.id);
    insert.next();
}

void StudentNotificationObserver::update(const OrderEvent& event) {
    campus.notify(event);
    monitor::record(monitor::Pattern::Observer, "StudentNotificationObserver", "Deliver",
                    event.type == EventType::Created ? "Order Created" : "Order Status Changed", event.order.id);
}

std::vector<StudentNotice> CampusService::notifications(std::int64_t user) const {
    Statement rows(database,"SELECT id,order_id,status,message,created_at,read FROM student_notifications WHERE user_id=? ORDER BY id DESC");
    rows.bindNumber(1,user);
    std::vector<StudentNotice> result;
    while (rows.next()) result.push_back({rows.number(0),rows.text(1),rows.text(2),rows.text(3),rows.text(4),rows.integer(5) != 0});
    return result;
}

void CampusService::clearNotifications(std::int64_t user, const std::vector<std::int64_t>& ids) {
    if (ids.empty()) {
        Statement row(database,"DELETE FROM student_notifications WHERE user_id=?");
        row.bindNumber(1,user);
        row.next();
        return;
    }
    execute(database,"BEGIN IMMEDIATE");
    try {
        for (const auto id : ids) {
            Statement row(database,"DELETE FROM student_notifications WHERE user_id=? AND id=?");
            row.bindNumber(1,user);
            row.bindNumber(2,id);
            row.next();
        }
        execute(database,"COMMIT");
    } catch (...) {
        sqlite3_exec(database,"ROLLBACK",nullptr,nullptr,nullptr);
        throw;
    }
}

bool CampusService::markRead(std::int64_t user,std::int64_t notice) {
    Statement row(database,"UPDATE student_notifications SET read=1 WHERE user_id=? AND (?=0 OR id=?)");
    row.bindNumber(1,user);
    row.bindNumber(2,notice);
    row.bindNumber(3,notice);
    row.next();
    return notice == 0 || sqlite3_changes(database) == 1;
}

int CampusService::cleanup(const std::string& email,const std::string& backupPath) {
    auto find = [&] {
        Statement row(database,"SELECT id,full_name,email,student_id,(SELECT count(*) FROM orders WHERE student_user_id=u.id),"
                               "(SELECT count(*) FROM student_notifications WHERE user_id=u.id) "
                               "FROM users u WHERE email=? AND role='student'");
        row.bindText(1,email);
        if (!row.next()) throw std::invalid_argument("No student account matches that email.");
        return std::make_tuple(row.number(0),row.text(1),row.text(2),row.text(3),row.number(4),row.number(5));
    };
    const auto account = find();
    const auto& [id,name,address,studentId,orders,notices] = account;
    std::cout << name << " | " << address << " | " << studentId << "\nOrders: " << orders
              << "\nNotifications: " << notices << "\nType DELETE " << address << " to confirm this test account: " << std::flush;
    std::string answer;
    if (!std::getline(std::cin,answer) || answer != "DELETE " + address) return 1;
    {
        Statement backup(database,"VACUUM INTO ?");
        backup.bindText(1,backupPath);
        backup.next();
    }
    execute(database,"BEGIN IMMEDIATE");
    try {
        if (find() != account) throw std::runtime_error("Account changed after confirmation.");
        Statement deleteOrders(database,"DELETE FROM orders WHERE student_user_id=?");
        deleteOrders.bindNumber(1,id);
        deleteOrders.next();
        Statement deleteStudent(database,"DELETE FROM users WHERE id=? AND role='student'");
        deleteStudent.bindNumber(1,id);
        deleteStudent.next();
        execute(database,"COMMIT");
    } catch (...) { sqlite3_exec(database,"ROLLBACK",nullptr,nullptr,nullptr); throw; }
    std::cout << "Selected account removed. Backup: " << backupPath << '\n';
    return 0;
}
}
