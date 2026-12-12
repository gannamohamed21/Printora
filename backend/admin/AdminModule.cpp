#include "AdminModule.hpp"

namespace printora {

// Register the two admin observers once; the core service publishes after a successful write.
AdminModule::AdminModule(const std::string& databasePath) : notification_observer_(databasePath) {
    publisher_.attach(dashboard_observer_);
    publisher_.attach(notification_observer_);
}

IOrderEvents& AdminModule::events() {
    return publisher_;
}

AdminModule::AdminModule(AuthRoutes& auth, CampusService& campus, const std::string& databasePath)
    : AdminModule(databasePath) {
    auth_ = &auth;
    campus_ = &campus;
}

} // namespace printora
