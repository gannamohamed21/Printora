#pragma once

#include "AdminObservers.hpp"
#include "../patterns/observer/OrderEventPublisher.hpp"
#include "../shared/IOrderService.hpp"
#include <crow.h>
#include <mutex>
#include <string>

namespace printora {
class AuthRoutes;
class CampusService;
class AdminModule {
public:
    explicit AdminModule(const std::string& databasePath = ":memory:");
    AdminModule(AuthRoutes& auth, CampusService& campus, const std::string& databasePath);
    void observe(IOrderObserver& observer) { publisher_.attach(observer); }
    IOrderEvents& events();
    void registerRoutes(crow::SimpleApp& app, IOrderService& orders);

private:
    AuthRoutes* auth_ = nullptr;
    CampusService* campus_ = nullptr;
    OrderEventPublisher publisher_;
    DashboardObserver dashboard_observer_;
    NotificationObserver notification_observer_;
};
} // namespace printora
