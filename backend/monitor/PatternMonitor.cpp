#include "PatternMonitor.hpp"
#include "../database/Sqlite.hpp"

#include <ctime>
#include <map>
#include <memory>
#include <mutex>
#include <utility>

namespace printora::monitor {
namespace {

constexpr std::array<std::string_view, patternCount> names{
    "Factory Method", "Decorator", "Singleton", "Strategy", "Observer"
};
using QueueKey = std::pair<std::string, std::string>;
using QueueState = std::pair<int, std::string>;
using db::Statement;
using db::execute;

thread_local std::string_view campusContext;
thread_local std::string_view operationContext = "Price quote";
thread_local std::vector<Event>* activeBatch = nullptr;

std::mutex storageMutex;
std::unique_ptr<sqlite3, decltype(&sqlite3_close)> database(nullptr, sqlite3_close);
std::map<QueueKey, QueueState> queues;

std::string timestamp() {
    const auto now = std::time(nullptr);
    std::tm utc{};
#ifdef _WIN32
    if (gmtime_s(&utc, &now) != 0) return {};
#else
    if (!gmtime_r(&now, &utc)) return {};
#endif
    char buffer[21]{};
    return std::strftime(buffer, sizeof buffer, "%Y-%m-%dT%H:%M:%SZ", &utc) ? buffer : "";
}

Event makeEvent(Pattern pattern, std::string_view className, std::string_view operation,
                std::string_view description, std::string_view campus, std::string_view orderId = {},
                std::string_view previous = {}, std::string_view strategy = {}, int pending = -1) {
    return {0, pattern, std::string(className), std::string(operation), std::string(description),
            timestamp(), std::string(campus), std::string(orderId), std::string(previous),
            std::string(strategy), pending};
}

// Caller holds storageMutex. Queue state and its event commit together.
void persist(const std::vector<Event>& events, const QueueKey* key = nullptr,
             const QueueState* state = nullptr) {
    if (!database || events.empty()) return;
    auto* connection = database.get();
    execute(connection, "BEGIN IMMEDIATE");
    try {
        std::array<std::int64_t, patternCount> increments{};
        for (const auto& event : events) {
            Statement insert(connection, "INSERT INTO pattern_monitor_events "
                "(pattern,class_name,operation,description,timestamp,campus_id,order_id,previous_strategy,strategy,pending_count) "
                "VALUES (?,?,?,?,?,?,?,?,?,?)");
            const auto pattern = static_cast<std::size_t>(event.pattern);
            insert.bindNumber(1, static_cast<std::int64_t>(pattern));
            insert.bindText(2, event.className);
            insert.bindText(3, event.operation);
            insert.bindText(4, event.description);
            insert.bindText(5, event.timestamp);
            insert.bindText(6, event.campus);
            insert.bindText(7, event.orderId);
            insert.bindText(8, event.previousStrategy);
            insert.bindText(9, event.strategy);
            insert.bindNumber(10, event.pendingCount);
            insert.next();
            ++increments.at(pattern);
        }
        for (std::size_t i = 0; i < increments.size(); ++i) {
            if (!increments[i]) continue;
            Statement counter(connection, "UPDATE pattern_monitor_counters SET executions=executions+? WHERE pattern=?");
            counter.bindNumber(1, increments[i]);
            counter.bindNumber(2, static_cast<std::int64_t>(i));
            counter.next();
        }
        Statement prune(connection, "DELETE FROM pattern_monitor_events WHERE id <= "
            "(SELECT id FROM pattern_monitor_events ORDER BY id DESC LIMIT 1 OFFSET ?)");
        prune.bindNumber(1, historyLimit);
        prune.next();
        if (key) {
            Statement queue(connection, state
                ? "INSERT INTO pattern_monitor_queue_state(campus_id,strategy,pending_count,signature) VALUES(?,?,?,?) "
                  "ON CONFLICT(campus_id,strategy) DO UPDATE SET pending_count=excluded.pending_count,signature=excluded.signature"
                : "DELETE FROM pattern_monitor_queue_state WHERE campus_id=? AND strategy=?");
            queue.bindText(1, key->first);
            queue.bindText(2, key->second);
            if (state) {
                queue.bindNumber(3, state->first);
                queue.bindText(4, state->second);
            }
            queue.next();
        }
        execute(connection, "COMMIT");
    } catch (...) {
        sqlite3_exec(connection, "ROLLBACK", nullptr, nullptr, nullptr);
        throw;
    }
}

void flush(const std::vector<Event>& events) noexcept {
    if (events.empty()) return;
    try {
        std::lock_guard<std::mutex> lock(storageMutex);
        persist(events);
    } catch (...) { /* Diagnostics must not interrupt the application. */ }
}

}

void initialize(const std::string& databasePath) noexcept {
    try {
        std::lock_guard<std::mutex> lock(storageMutex);
        sqlite3* connection = nullptr;
        const auto status = sqlite3_open_v2(databasePath.c_str(), &connection, SQLITE_OPEN_READWRITE, nullptr);
        std::unique_ptr<sqlite3, decltype(&sqlite3_close)> opened(connection, sqlite3_close);
        if (status != SQLITE_OK) return;
        execute(connection, "PRAGMA foreign_keys=ON");
        Statement rows(connection, "SELECT campus_id,strategy,pending_count,signature FROM pattern_monitor_queue_state");
        std::map<QueueKey, QueueState> storedQueues;
        while (rows.next()) storedQueues.emplace(QueueKey{rows.text(0),rows.text(1)}, QueueState{rows.integer(2),rows.text(3)});
        queues = std::move(storedQueues);
        database = std::move(opened);
    } catch (...) {}
}

std::string_view name(Pattern pattern) {
    return names[static_cast<std::size_t>(pattern)];
}

Context::Context(std::string_view campus, std::string_view pricingOperation) noexcept
    : previousCampus(campusContext), previousOperation(operationContext), previousBatch(activeBatch) {
    campusContext = campus;
    operationContext = pricingOperation;
    if (!previousBatch) activeBatch = &batch;
}

Context::~Context() noexcept {
    campusContext = previousCampus;
    operationContext = previousOperation;
    activeBatch = previousBatch;
    flush(batch);
}

void record(Pattern pattern, std::string_view className, std::string_view operation,
            std::string_view description, std::string_view orderId) noexcept {
    try {
        auto event = makeEvent(pattern, className, operation, description, campusContext, orderId);
        if (activeBatch) activeBatch->push_back(std::move(event));
        else flush({std::move(event)});
    } catch (...) {}
}

void pricing(Pattern pattern, std::string_view className, std::string_view description) noexcept {
    record(pattern, className, operationContext, description);
}

void strategyChanged(std::string_view campus, std::string_view className, std::string_view previous,
                     std::string_view current, int pendingCount) noexcept {
    try {
        std::lock_guard<std::mutex> lock(storageMutex);
        if (!database) return;
        const QueueKey key{campus, current};
        persist({makeEvent(Pattern::Strategy, className, "Change strategy", "Saved the campus strategy.",
                           campus, {}, previous, current, pendingCount)}, &key);
        queues.erase(key);
    } catch (...) {}
}

void queueScheduled(std::string_view campus, std::string_view className, std::string_view strategy,
                    int pendingCount, std::uint64_t signature) noexcept {
    if (pendingCount == 0) return;
    try {
        std::lock_guard<std::mutex> lock(storageMutex);
        if (!database) return;
        const QueueKey key{campus, strategy};
        const QueueState state{pendingCount, std::to_string(signature)};
        const auto previous = queues.find(key);
        if (previous != queues.end() && previous->second == state) return;
        persist({makeEvent(Pattern::Strategy, className, "Schedule queue", "Sorted pending orders.",
                           campus, {}, {}, strategy, pendingCount)}, &key, &state);
        queues.insert_or_assign(key, state);
    } catch (...) {}
}

Snapshot snapshot(Pattern filter) {
    std::lock_guard<std::mutex> lock(storageMutex);
    if (!database) throw std::runtime_error("Pattern monitor storage is unavailable.");
    Snapshot result;
    Statement counts(database.get(), "SELECT pattern, executions FROM pattern_monitor_counters");
    while (counts.next()) result.counters.at(counts.integer(0)) = static_cast<std::uint64_t>(counts.number(1));
    const auto select = "SELECT id,pattern,class_name,operation,description,timestamp,campus_id,order_id,"
                        "previous_strategy,strategy,pending_count FROM pattern_monitor_events ";
    const auto sql = std::string(select) + (filter == Pattern::Count ? "" : "WHERE pattern=? ") + "ORDER BY id DESC LIMIT ?";
    Statement events(database.get(), sql.c_str());
    if (filter != Pattern::Count) events.bindNumber(1, static_cast<int>(filter));
    events.bindNumber(filter == Pattern::Count ? 1 : 2, historyLimit);
    while (events.next()) {
        result.events.push_back({static_cast<std::uint64_t>(events.number(0)), static_cast<Pattern>(events.integer(1)),
            events.text(2), events.text(3), events.text(4), events.text(5), events.text(6), events.text(7),
            events.text(8), events.text(9), events.integer(10)});
    }
    return result;
}

}

