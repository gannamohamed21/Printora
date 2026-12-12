#pragma once
#include "UserRepository.hpp"

namespace printora {
class AuthService {
public:
    explicit AuthService(UserRepository& users) : users(users) {}
    bool registerStudent(User user, const std::string& password, const std::string& confirmation);
    bool provisionAdmin(const std::string& password, const std::string& confirmation);
    std::optional<User> login(const std::string& email, const std::string& password) const;

private:
    UserRepository& users;
};
}
