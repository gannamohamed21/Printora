#pragma once

#include "../patterns/observer/IOrderObserver.hpp"
#include <cstdint>
#include <cstddef>
#include <mutex>
#include <string>
#include <vector>

struct sqlite3;

namespace printora {
struct AdminNotification { std::uint64_t id; std::string message, orderId, createdAt; bool read = false; };

class DashboardObserver final : public IOrderObserver {
public:
    void update(const OrderEvent& event) override;
    std::uint64_t revision() const;
private:
    mutable std::mutex mutex_;
    std::uint64_t revision_ = 0;
};

class NotificationObserver final : public IOrderObserver {
public:
    explicit NotificationObserver(const std::string& databasePath = ":memory:");
    ~NotificationObserver() override;
    void update(const OrderEvent& event) override;
    void clear(const std::vector<std::int64_t>& ids);
    void markRead(const std::vector<std::int64_t>& ids);
    std::vector<AdminNotification> latest(std::size_t limit = 20) const;
private:
    mutable std::mutex mutex_;
    void apply(const std::vector<std::int64_t>& ids, const char* allSql, const char* singleSql);
    sqlite3* database_ = nullptr;
};
} // namespace printora
