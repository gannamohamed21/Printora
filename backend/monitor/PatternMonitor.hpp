#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace printora::monitor {

enum class Pattern { FactoryMethod, Decorator, Singleton, Strategy, Observer, Count };
constexpr std::size_t patternCount = static_cast<std::size_t>(Pattern::Count);
constexpr std::size_t historyLimit = 200;

struct Event {
    std::uint64_t id;
    Pattern pattern;
    std::string className, operation, description, timestamp, campus, orderId;
    std::string previousStrategy, strategy;
    int pendingCount;
};

struct Snapshot {
    std::array<std::uint64_t, patternCount> counters{};
    std::vector<Event> events;
};

std::string_view name(Pattern pattern);
void initialize(const std::string& databasePath) noexcept;

// Context is limited to the current synchronous request on this thread.
class Context {
public:
    Context(std::string_view campus, std::string_view pricingOperation = "Price quote") noexcept;
    ~Context() noexcept;
    Context(const Context&) = delete;
    Context& operator=(const Context&) = delete;
private:
    std::string_view previousCampus, previousOperation;
    std::vector<Event>* previousBatch;
    std::vector<Event> batch;
};

void record(Pattern pattern, std::string_view className, std::string_view operation,
            std::string_view description, std::string_view orderId = {}) noexcept;
void pricing(Pattern pattern, std::string_view className, std::string_view description) noexcept;
void strategyChanged(std::string_view campus, std::string_view className, std::string_view previous,
                     std::string_view current, int pendingCount) noexcept;
void queueScheduled(std::string_view campus, std::string_view className, std::string_view strategy,
                    int pendingCount, std::uint64_t signature) noexcept;
Snapshot snapshot(Pattern filter = Pattern::Count);

}
