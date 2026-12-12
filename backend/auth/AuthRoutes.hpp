#pragma once
#include "AuthService.hpp"
#include <crow.h>
#include <chrono>
#include <deque>

namespace printora {
class AuthRoutes {
public:
    AuthRoutes(UserRepository& users, unsigned port);
    void registerRoutes(crow::SimpleApp& app);
    std::optional<User> currentUser(const crow::request& request) const;
    std::optional<User> require(const crow::request& request, const char* role,
                                crow::response& error, bool mutation = false) const;

private:
    bool sameOrigin(const crow::request& request) const;
    UserRepository& users;
    AuthService service;
    std::string host;
    std::deque<std::chrono::steady_clock::time_point> loginAttempts;
};
}
