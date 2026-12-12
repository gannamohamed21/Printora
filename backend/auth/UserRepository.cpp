#include "UserRepository.hpp"
#include "AuthSchema.hpp"
#include "../database/Sqlite.hpp"

namespace printora {
namespace {
using db::Statement;
using db::execute;
const std::string fields =
    "SELECT u.id,u.full_name,coalesce(u.student_id,''),u.username,u.email,u.role,"
    "coalesce(u.campus_id,''),coalesce(u.faculty_id,''),coalesce(c.name,''),coalesce(f.name,''),u.created_at,u.active,";
const std::string users =
    " FROM users u LEFT JOIN campuses c ON c.id=u.campus_id LEFT JOIN faculties f ON f.id=u.faculty_id ";

User readUser(const Statement& row) {
    return {row.number(0),row.text(1),row.text(2),row.text(3),row.text(4),row.text(5),
            row.text(6),row.text(7),row.text(8),row.text(9),row.text(10),row.number(12),row.integer(11) != 0};
}
}

UserRepository::UserRepository(const std::string& path) {
    try {
        if (sqlite3_open(path.c_str(), &database) != SQLITE_OK) throw db::databaseError(database, "Open account database");
        execute(database, "PRAGMA foreign_keys=ON");
        execute(database, "BEGIN IMMEDIATE");
        int version;
        {
            Statement row(database, "PRAGMA user_version");
            if (!row.next()) throw std::runtime_error("Missing SQLite schema version.");
            version = row.integer(0);
        }
        if (version < 0 || version > 3) throw std::runtime_error("Unsupported Printora database version.");
        if (version == 0) execute(database, authMigration);
        if (version <= 1) execute(database, campusMigration);
        if (version <= 2) execute(database, monitorMigration);
        execute(database, "COMMIT");
    } catch (...) {
        sqlite3_close(database);
        throw;
    }
}

UserRepository::~UserRepository() { sqlite3_close(database); }

std::vector<CampusFaculty> UserRepository::campuses() const {
    Statement rows(database, "SELECT c.id,c.name,c.location,f.id,f.name FROM campuses c JOIN faculties f "
                             "ON f.campus_id=c.id ORDER BY c.id,f.name");
    std::vector<CampusFaculty> result;
    while (rows.next()) result.push_back({rows.text(0),rows.text(1),rows.text(2),rows.text(3),rows.text(4)});
    return result;
}

std::vector<User> UserRepository::students() const {
    const auto sql = fields + "(SELECT COUNT(*) FROM orders o WHERE o.student_user_id=u.id),"
                     "coalesce((SELECT MAX(o.created_at) FROM orders o WHERE o.student_user_id=u.id),'')" +
                     users + "WHERE u.role='student' ORDER BY u.created_at DESC,u.id DESC";
    Statement rows(database, sql.c_str());
    std::vector<User> result;
    while (rows.next()) {
        auto user = readUser(rows);
        user.lastOrderAt = rows.text(13);
        result.push_back(user);
    }
    return result;
}

bool UserRepository::validFaculty(const std::string& campus, const std::string& faculty) const {
    Statement row(database, "SELECT 1 FROM faculties WHERE campus_id=? AND id=?");
    row.bindText(1, campus);
    row.bindText(2, faculty);
    return row.next();
}

bool UserRepository::addUser(const User& user, const PasswordDigest& digest) {
    Statement insert(database,
        "INSERT INTO users(full_name,student_id,username,email,role,campus_id,faculty_id,"
        "password_hash,password_salt,password_iterations) VALUES (?,nullif(?,''),?,?,?,nullif(?,''),nullif(?,''),?,?,?) "
        "ON CONFLICT DO NOTHING");
    insert.bindText(1,user.fullName);
    insert.bindText(2,user.studentId);
    insert.bindText(3,user.username);
    insert.bindText(4,user.email);
    insert.bindText(5,user.role);
    insert.bindText(6,user.campusId);
    insert.bindText(7,user.facultyId);
    insert.bindText(8,digest.hash);
    insert.bindText(9,digest.salt);
    insert.bindNumber(10,digest.iterations);
    insert.next();
    return sqlite3_changes(database) == 1;
}

std::string UserRepository::accountConflict(const User& user) const {
    Statement row(database,"SELECT EXISTS(SELECT 1 FROM users WHERE student_id=?),"
                           "EXISTS(SELECT 1 FROM users WHERE username=?),EXISTS(SELECT 1 FROM users WHERE email=?)");
    row.bindText(1,user.studentId);
    row.bindText(2,user.username);
    row.bindText(3,user.email);
    row.next();
    if (row.integer(0)) return "Student ID is already registered.";
    if (row.integer(1)) return "Username is already in use.";
    if (row.integer(2)) return "Email is already registered.";
    return "Student ID, username or email is already in use.";
}

bool UserRepository::setStudentActive(const std::string& studentId, bool active) {
    execute(database,"BEGIN IMMEDIATE");
    try {
        Statement change(database,"UPDATE users SET active=? WHERE student_id=? AND role='student'");
        change.bindNumber(1,active);
        change.bindText(2,studentId);
        change.next();
        const bool found = sqlite3_changes(database) == 1;
        if (found && !active) {
            Statement revoke(database,"DELETE FROM sessions WHERE user_id=(SELECT id FROM users WHERE student_id=? AND role='student')");
            revoke.bindText(1,studentId);
            revoke.next();
        }
        execute(database,"COMMIT");
        return found;
    } catch (...) {
        sqlite3_exec(database,"ROLLBACK",nullptr,nullptr,nullptr);
        throw;
    }
}

std::optional<User> UserRepository::findLogin(const std::string& email, PasswordDigest& digest) const {
    const auto sql = fields + "0,u.password_hash,u.password_salt,u.password_iterations" + users + "WHERE u.email=?";
    Statement row(database, sql.c_str());
    row.bindText(1,email);
    if (!row.next()) return std::nullopt;
    digest = {row.text(13), row.text(14), row.integer(15)};
    return readUser(row);
}

void UserRepository::addSession(std::int64_t user, const std::string& digest) {
    execute(database, "BEGIN IMMEDIATE");
    try {
        execute(database, "DELETE FROM sessions WHERE expires_at <= CAST(strftime('%s','now') AS INTEGER)");
        Statement row(database, "INSERT INTO sessions VALUES (?, ?, CAST(strftime('%s','now') AS INTEGER) + 43200)");
        row.bindText(1,digest);
        row.bindNumber(2,user);
        row.next();
        execute(database, "COMMIT");
    } catch (...) {
        sqlite3_exec(database, "ROLLBACK", nullptr, nullptr, nullptr);
        throw;
    }
}

std::optional<User> UserRepository::sessionUser(const std::string& digest) const {
    const auto sql = fields + "0" + users +
        "JOIN sessions s ON s.user_id=u.id WHERE u.active=1 AND s.token_hash=? AND s.expires_at > CAST(strftime('%s','now') AS INTEGER)";
    Statement row(database, sql.c_str());
    row.bindText(1,digest);
    if (!row.next()) return std::nullopt;
    return readUser(row);
}

void UserRepository::removeSession(const std::string& digest) {
    Statement row(database, "DELETE FROM sessions WHERE token_hash=?");
    row.bindText(1,digest);
    row.next();
}
}
