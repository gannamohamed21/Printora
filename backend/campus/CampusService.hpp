#pragma once
#include "../patterns/observer/IOrderObserver.hpp"
#include "../shared/IOrderService.hpp"
#include <map>

struct sqlite3;
namespace printora {
struct CampusFilter { std::string campus, faculty, status, search; };
struct OrderLocation { std::string campus, faculty; std::int64_t owner; std::string studentId; };
struct StudentNotice {
    std::int64_t id;
    std::string orderId, status, message, createdAt;
    bool read;
};
class CampusService {
public:
    explicit CampusService(const std::string& path);
    ~CampusService();
    CampusService(const CampusService&) = delete;
    CampusService& operator=(const CampusService&) = delete;
    void validate(const CampusFilter& filter) const;
    std::map<std::string,OrderLocation> locations() const;
    std::vector<Order> filterOrders(const IOrderService& service,const CampusFilter& filter) const;
    std::vector<Order> queue(const IOrderService& service,const std::string& campus,const std::string& strategy) const;
    bool hasOwnedOrder(const std::string& id) const;
    std::string strategy(const std::string& campus) const;
    void changeStrategy(const std::string& campus,const std::string& strategy);
    void notify(const OrderEvent& event);
    std::vector<StudentNotice> notifications(std::int64_t user) const;
    void clearNotifications(std::int64_t user, const std::vector<std::int64_t>& ids);
    bool markRead(std::int64_t user,std::int64_t notice);
    int cleanup(const std::string& email,const std::string& backupPath);
private:
    sqlite3* database = nullptr;
};

class StudentNotificationObserver : public IOrderObserver {
public:
    explicit StudentNotificationObserver(CampusService& campus) : campus(campus) {}
    void update(const OrderEvent& event) override;
private:
    CampusService& campus;
};

std::string campusStatus(OrderStatus status);
bool containsSearch(std::string value,std::string search);
}
