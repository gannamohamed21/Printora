#include "AuthService.hpp"
#include <algorithm>
#include <regex>
#include <stdexcept>

namespace printora {
namespace {
bool validText(const std::string& value, std::size_t limit) {
    return value.size() <= limit && value.find_first_not_of(" \t\r\n") != std::string::npos &&
           std::none_of(value.begin(), value.end(), [](unsigned char ch) { return ch < 32 || ch == 127; });
}
}

bool AuthService::registerStudent(User user, const std::string& password, const std::string& confirmation) {
    static const std::regex email(R"([A-Za-z0-9_+%-]+(?:\.[A-Za-z0-9_+%-]+)*@[A-Za-z0-9]+(?:[.-][A-Za-z0-9]+)*\.[A-Za-z]{2,})");
    static const std::regex username("[A-Za-z0-9_.-]{3,40}");
    static const std::regex studentId("[0-9]{1,32}");
    if (!validText(user.fullName,100)) throw std::invalid_argument("Enter a full name of at most 100 bytes without control characters.");
    if (user.studentId.size() > 32 || !std::regex_match(user.studentId,studentId))
        throw std::invalid_argument("Student ID must contain 1 to 32 digits.");
    if (user.username.size() > 40 || !std::regex_match(user.username,username))
        throw std::invalid_argument("Username must be 3 to 40 characters: letters A-Z, digits, underscores, periods or hyphens. Spaces are not allowed.");
    if (user.email.size() > 254 || !std::regex_match(user.email,email))
        throw std::invalid_argument("Enter a valid email address.");
    auto lower = [](std::string value) {
        for (char& ch : value) if (ch >= 'A' && ch <= 'Z') ch += 'a' - 'A';
        return value;
    };
    if (lower(user.username) == "admin") throw std::invalid_argument("Username is reserved.");
    if (lower(user.email) == "admin@printora.test") throw std::invalid_argument("Email is reserved.");
    if (!validText(user.campusId,40) || !validText(user.facultyId,40) ||
        !users.validFaculty(user.campusId,user.facultyId)) {
        throw std::invalid_argument("Choose a faculty at the selected campus.");
    }
    if (password != confirmation) throw std::invalid_argument("Passwords do not match.");
    user.role = "student";
    return users.addUser(user, hashPassword(password));
}

bool AuthService::provisionAdmin(const std::string& password, const std::string& confirmation) {
    if (password != confirmation) throw std::invalid_argument("Passwords do not match.");
    User admin;
    admin.fullName = "Printora Administrator";
    admin.email = "admin@printora.test";
    admin.username = "admin";
    admin.role = "admin";
    return users.addUser(admin,hashPassword(password));
}

std::optional<User> AuthService::login(const std::string& email, const std::string& password) const {
    if (!validText(email,254) || password.empty() || password.size() > 512) return std::nullopt;
    PasswordDigest digest{std::string(64,'0'),std::string(32,'0'),600000};
    auto user = users.findLogin(email,digest);
    const bool matched = matchesPassword(password,digest);
    return matched && user && user->active ? user : std::nullopt;
}
}
