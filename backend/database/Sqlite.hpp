#pragma once
#ifdef PRINTORA_USE_WINSQLITE
#include <winsqlite3.h>
#else
#include <sqlite3.h>
#endif

#include <stdexcept>
#include <string>
#include <cstdint>

namespace printora::db {


inline std::runtime_error databaseError(sqlite3* database, const char* operation) {
    return std::runtime_error(std::string(operation) + ": " + sqlite3_errmsg(database));
}

inline void execute(sqlite3* database, const char* sql) {
    if (sqlite3_exec(database, sql, nullptr, nullptr, nullptr) != SQLITE_OK) {
        throw databaseError(database, "Could not execute SQLite command");
    }
}

class Statement {
public:
    Statement(sqlite3* database, const char* sql) : database(database) {
        if (sqlite3_prepare_v2(database, sql, -1, &statement, nullptr) != SQLITE_OK) {
            throw databaseError(database, "Could not prepare SQLite statement");
        }
    }

    ~Statement() {
        sqlite3_finalize(statement);
    }

    Statement(const Statement&) = delete;
    Statement& operator=(const Statement&) = delete;

    void bindText(int index, const std::string& value) {
        if (sqlite3_bind_text64(statement, index, value.data(), value.size(),
                                SQLITE_TRANSIENT, SQLITE_UTF8) != SQLITE_OK) {
            throw databaseError(database, "Could not bind SQLite text");
        }
    }

    void bindNumber(int index, std::int64_t value) {
        if (sqlite3_bind_int64(statement, index, value) != SQLITE_OK) {
            throw databaseError(database, "Could not bind SQLite integer");
        }
    }

    bool next() {
        const int result = sqlite3_step(statement);
        if (result == SQLITE_ROW) {
            return true;
        }
        if (result != SQLITE_DONE) {
            throw databaseError(database, "Could not execute SQLite statement");
        }
        return false;
    }

    std::string text(int column) const {
        const auto* value = sqlite3_column_text(statement, column);
        if (!value) {
            throw databaseError(database, "Could not read required SQLite text");
        }
        return std::string(reinterpret_cast<const char*>(value),
                           sqlite3_column_bytes(statement, column));
    }

    int integer(int column) const {
        return sqlite3_column_int(statement, column);
    }

    std::int64_t number(int column) const {
        return sqlite3_column_int64(statement, column);
    }

private:
    sqlite3* database;
    sqlite3_stmt* statement = nullptr;
};

}
