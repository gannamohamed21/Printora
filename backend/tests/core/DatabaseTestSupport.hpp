#pragma once

#include <chrono>
#include <filesystem>
#include <stdexcept>
#include <string>

namespace printora {

inline void check(bool condition, const char* message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

class TemporaryDatabase {
public:
    TemporaryDatabase() {
        const auto stamp = std::chrono::steady_clock::now().time_since_epoch().count();
        for (int attempt = 0; attempt < 100; ++attempt) {
            directory = std::filesystem::temp_directory_path() /
                        ("printora-test-" + std::to_string(stamp) + "-" + std::to_string(attempt));
            if (std::filesystem::create_directory(directory)) {
                return;
            }
        }
        throw std::runtime_error("Could not create a temporary database directory.");
    }

    ~TemporaryDatabase() {
        std::error_code ignored;
        std::filesystem::remove(directory / "orders.db", ignored);
        std::filesystem::remove(directory, ignored);
    }

    TemporaryDatabase(const TemporaryDatabase&) = delete;
    TemporaryDatabase& operator=(const TemporaryDatabase&) = delete;

    std::string path() const {
        return (directory / "orders.db").u8string();
    }

private:
    std::filesystem::path directory;
};

}
