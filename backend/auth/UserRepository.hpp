#pragma once
#include "PasswordService.hpp"

#include <cstdint>
#include <optional>
#include <vector>

struct sqlite3;
namespace printora {
struct User {
    std::int64_t id = 0;
    std::string fullName, studentId, username, email, role, campusId, facultyId;
    std::string campus, faculty, createdAt;
    std::int64_t orders = 0;
    bool active = true;
    std::string lastOrderAt;
};

struct CampusFaculty {
    std::string campusId, campus, location, facultyId, faculty;
};

class UserRepository {
public:
    explicit UserRepository(const std::string& path);
    ~UserRepository();
    UserRepository(const UserRepository&) = delete;
    UserRepository& operator=(const UserRepository&) = delete;

    std::vector<CampusFaculty> campuses() const;
    std::vector<User> students() const;
    bool validFaculty(const std::string& campus, const std::string& faculty) const;
    std::string accountConflict(const User& user) const;
    bool setStudentActive(const std::string& studentId, bool active);
    bool addUser(const User& user, const PasswordDigest& digest);
    std::optional<User> findLogin(const std::string& email, PasswordDigest& digest) const;
    void addSession(std::int64_t user, const std::string& digest);
    std::optional<User> sessionUser(const std::string& digest) const;
    void removeSession(const std::string& digest);

private:
    sqlite3* database = nullptr;
};
}
