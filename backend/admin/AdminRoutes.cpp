#include "AdminModule.hpp"
#include "PatternMonitor.hpp"
#include "../auth/AuthRoutes.hpp"
#include "../campus/CampusRoutes.hpp"
#include <algorithm>
#include <cstdint>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace printora {
namespace {
using json = crow::json::wvalue;
std::string typeName(OrderType value) {
    switch (value) {
        case OrderType::Document: return "document";
        case OrderType::Presentation: return "presentation";
        case OrderType::Poster: return "poster";
    }
    return "document";
}
std::string statusName(OrderStatus value) {
    switch (value) {
        case OrderStatus::Pending: return "pending";
        case OrderStatus::Printing: return "printing";
        case OrderStatus::Ready: return "ready";
        case OrderStatus::Completed: return "completed";
    }
    return "pending";
}
OrderStatus parseStatus(const std::string& value) {
    if (value == "pending") return OrderStatus::Pending;
    if (value == "printing") return OrderStatus::Printing;
    if (value == "ready") return OrderStatus::Ready;
    if (value == "completed") return OrderStatus::Completed;
    throw std::invalid_argument("status must be pending, printing, ready, or completed");
}
std::string strategyName(const std::string& value) {
    if (value == "fifo" || value == "sjf" || value == "urgent_first") {
        return value;
    }
    throw std::invalid_argument("strategy must be fifo, sjf, or urgent_first");
}
json orderJson(const Order& order) {
    json item;
    item["id"] = order.id;
    item["student_name"] = order.student_name;
    item["title"] = order.title;
    item["type"] = typeName(order.type);
    item["pages"] = order.pages;
    item["copies"] = order.copies;
    item["urgent"] = order.urgent;
    json::list services;
    for (const auto service : order.services) {
        switch (service) {
            case PrintService::ColorPrinting:
                services.emplace_back("color_printing");
                break;
            case PrintService::Binding:
                services.emplace_back("binding");
                break;
            case PrintService::Lamination:
                services.emplace_back("lamination");
                break;
        }
    }
    item["services"] = std::move(services);
    item["total_piastres"] = static_cast<std::int64_t>(order.total_piastres);
    item["status"] = statusName(order.status);
    item["created_at"] = order.created_at;
    return item;
}
crow::response jsonResponse(int code, json body) {
    crow::response response(code, body.dump());
    response.set_header("Content-Type", "application/json; charset=utf-8");
    return response;
}
crow::response error(int code, const std::string& message) {
    json body;
    body["error"] = message;
    return jsonResponse(code, std::move(body));
}

} // namespace

void AdminModule::registerRoutes(crow::SimpleApp& app, IOrderService& service) {
    if (!auth_ || !campus_) throw std::logic_error("Admin authentication must be configured.");
    CROW_ROUTE(app, "/api/admin/pattern-events")([this](const crow::request& request) {
        crow::response denied;
        if (!auth_->require(request,"admin",denied)) return denied;
        auto filter = monitor::Pattern::Count;
        if (const char* query = request.url_params.get("pattern")) {
            for (std::size_t i = 0; i < monitor::patternCount; ++i) {
                const auto pattern = static_cast<monitor::Pattern>(i);
                if (monitor::name(pattern) == query) filter = pattern;
            }
            if (filter == monitor::Pattern::Count) return error(400, "Unknown design pattern");
        }

        monitor::Snapshot history;
        try { history = monitor::snapshot(filter); }
        catch (const std::exception&) { return error(503, "Pattern history is temporarily unavailable"); }
        json body;
        body["scope"] = "persistent";
        body["history_limit"] = static_cast<unsigned>(monitor::historyLimit);
        for (std::size_t i = 0; i < monitor::patternCount; ++i) {
            body["counters"][std::string(monitor::name(static_cast<monitor::Pattern>(i)))] = history.counters[i];
        }
        json::list events;
        for (const auto& event : history.events) {
            json item;
            item["id"] = event.id;
            item["pattern"] = std::string(monitor::name(event.pattern));
            item["class_name"] = event.className;
            item["operation"] = event.operation;
            item["description"] = event.description;
            item["timestamp"] = event.timestamp;
            if (!event.campus.empty()) item["campus_id"] = event.campus;
            if (!event.orderId.empty()) item["order_id"] = event.orderId;
            if (!event.previousStrategy.empty()) item["previous_strategy"] = event.previousStrategy;
            if (!event.strategy.empty()) item["strategy"] = event.strategy;
            if (event.pendingCount >= 0) item["pending_count"] = event.pendingCount;
            events.push_back(std::move(item));
        }
        body["events"] = std::move(events);
        auto response = jsonResponse(200, std::move(body));
        response.set_header("Cache-Control", "no-store");
        return response;
    });

    // Full order history, newest order first.
    CROW_ROUTE(app, "/api/admin/orders").methods(crow::HTTPMethod::GET)([this, &service](const crow::request& request) {
        crow::response denied;
        if (!auth_->require(request,"admin",denied)) return denied;
        std::vector<Order> orders;
        try { orders = campus_->filterOrders(service,readCampusFilter(request)); }
        catch (const std::invalid_argument& e) { return error(400,e.what()); }
        catch (const std::exception&) { return error(500, "Unexpected storage failure"); }
        catch (...) { return error(500, "Unexpected storage failure"); }
        std::stable_sort(orders.begin(), orders.end(), [](const Order& a, const Order& b) {
            if (a.created_at != b.created_at) return a.created_at > b.created_at;
            if (a.id.size() != b.id.size()) return a.id.size() > b.id.size();
            return a.id > b.id;
        });
        json::list orderValues;
        const auto locations = campus_->locations();
        for (const auto& order : orders) {
            auto item = orderJson(order);
            const auto& location = locations.at(order.id);
            item["campus_id"] = location.campus;
            item["faculty_id"] = location.faculty;
            item["student_id"] = location.studentId;
            orderValues.push_back(std::move(item));
        }
        json body;
        body["orders"] = std::move(orderValues);
        return jsonResponse(200, std::move(body));
    });

    // Pending orders only; the strategy object does the actual sorting.
    CROW_ROUTE(app, "/api/admin/queue").methods(crow::HTTPMethod::GET)
        ([this, &service](const crow::request& request) {
            crow::response denied;
            if (!auth_->require(request,"admin",denied)) return denied;
            try {
                auto filter = readCampusFilter(request);
                if (filter.campus.empty()) filter.campus = "heliopolis";
                campus_->validate(filter);
                std::string name = campus_->strategy(filter.campus);
                if (const char* query = request.url_params.get("strategy")) name = strategyName(query);
                auto scheduled = campus_->queue(service,filter.campus,name);
                json::list orderValues;
                for (const auto& order : scheduled) orderValues.emplace_back(orderJson(order));
                json body;
                body["strategy"] = name;
                body["campus_id"] = filter.campus;
                body["orders"] = std::move(orderValues);
                return jsonResponse(200, std::move(body));
            } catch (const std::invalid_argument& e) { return error(400,e.what()); }
              catch (const std::exception&) { return error(500, "Unexpected storage failure"); }
        });

    // Each campus owns its persisted strategy choice.
    CROW_ROUTE(app, "/api/admin/strategy").methods(crow::HTTPMethod::PUT)
        ([this](const crow::request& request) {
            crow::response denied;
            if (!auth_->require(request,"admin",denied,true)) return denied;
            auto body = request.body.find('\0') == std::string::npos ? crow::json::load(request.body) : crow::json::rvalue{};
            if (!body || body.t() != crow::json::type::Object || !body.has("strategy") || body["strategy"].t() != crow::json::type::String)
                return error(400, "Expected JSON body with a strategy string");
            if (!body.has("campus_id") || body["campus_id"].t() != crow::json::type::String)
                return error(400,"Select an ECU campus.");
            std::string name;
            try {
                name = strategyName(body["strategy"].s());
                campus_->changeStrategy(body["campus_id"].s(),name);
            } catch (const std::invalid_argument& e) { return error(400,e.what()); }
              catch (const std::exception&) { return error(500,"Unexpected storage failure"); }
            json response;
            response["strategy"] = name;
            return jsonResponse(200, std::move(response));
        });

    // The service validates the allowed status transition and publishes its event after saving.
    CROW_ROUTE(app, "/api/admin/orders/<string>/status").methods(crow::HTTPMethod::PATCH)
        ([this, &service](const crow::request& request, const std::string& id) {
            crow::response denied;
            if (!auth_->require(request,"admin",denied,true)) return denied;
            auto body = request.body.find('\0') == std::string::npos ? crow::json::load(request.body) : crow::json::rvalue{};
            if (!body || body.t() != crow::json::type::Object || !body.has("status") || body["status"].t() != crow::json::type::String)
                return error(400, "Expected JSON body with a status string");
            OrderStatus next;
            try { next = parseStatus(body["status"].s()); }
            catch (const std::invalid_argument& e) { return error(400, e.what()); }
            StatusResult result;
            try {
                if (!campus_->hasOwnedOrder(id)) return error(404, "Order not found");
                result = service.updateStatus(id, next);
            }
            catch (const std::exception&) { return error(500, "Unexpected storage failure"); }
            catch (...) { return error(500, "Unexpected storage failure"); }
            switch (result) {
                case StatusResult::Updated: {
                    json response;
                    response["ok"] = true;
                    return jsonResponse(200, std::move(response));
                }
                case StatusResult::NotFound: return error(404, "Order not found");
                case StatusResult::InvalidTransition: return error(409, "Invalid order status transition");
            }
            return error(500, "Unexpected status result");
        });

    // Revenue includes completed orders only.
    CROW_ROUTE(app, "/api/admin/stats").methods(crow::HTTPMethod::GET)([this, &service](const crow::request& request) {
        crow::response denied;
        if (!auth_->require(request,"admin",denied)) return denied;
        std::int64_t total = 0, pending = 0, printing = 0, ready = 0, completed = 0, revenue = 0;
        try {
            for (const auto& order : campus_->filterOrders(service,readCampusFilter(request))) {
                ++total;
                switch (order.status) {
                    case OrderStatus::Pending: ++pending; break;
                    case OrderStatus::Printing: ++printing; break;
                    case OrderStatus::Ready: ++ready; break;
                    case OrderStatus::Completed: ++completed; revenue += order.total_piastres; break;
                }
            }
        } catch (const std::invalid_argument& e) { return error(400,e.what()); }
        catch (const std::exception&) { return error(500,"Unexpected storage failure"); }
        catch (...) { return error(500, "Unexpected storage failure"); }
        json body;
        body["total_orders"] = total;
        body["pending"] = pending;
        body["printing"] = printing;
        body["ready"] = ready;
        body["completed"] = completed;
        body["revenue_piastres"] = revenue;
        body["completed_value_piastres"] = revenue;
        return jsonResponse(200, std::move(body));
    });

    CROW_ROUTE(app, "/api/admin/notifications/<string>").methods(crow::HTTPMethod::POST)
        ([this](const crow::request& request, const std::string& action) {
            crow::response denied;
            if (!auth_->require(request,"admin",denied,true)) return denied;
            if (action != "clear" && action != "read") return error(404,"Unknown notification action");
            try {
                const auto ids = readNotificationClear(request);
                if (action == "clear") notification_observer_.clear(ids);
                else notification_observer_.markRead(ids);
            } catch (const std::invalid_argument& e) { return error(400,e.what()); }
              catch (const std::exception&) { return error(500,"Unexpected notification storage failure"); }
            json body;
            body["ok"] = true;
            return jsonResponse(200,std::move(body));
        });

    // Frontend polling reads observer state; it does not fabricate events.
    CROW_ROUTE(app, "/api/admin/updates").methods(crow::HTTPMethod::GET)([this](const crow::request& request) {
        crow::response denied;
        if (!auth_->require(request,"admin",denied)) return denied;
        json body;
        body["revision"] = static_cast<std::int64_t>(dashboard_observer_.revision());
        json::list notifications;
        int unread = 0;
        for (const auto& notification : notification_observer_.latest()) {
            if (!notification.read) ++unread;
            json item;
            item["id"] = static_cast<std::int64_t>(notification.id);
            item["message"] = notification.message;
            item["order_id"] = notification.orderId;
            item["created_at"] = notification.createdAt;
            item["read"] = notification.read;
            notifications.emplace_back(std::move(item));
        }
        body["notifications"] = std::move(notifications);
        body["unread_count"] = unread;
        auto response = jsonResponse(200,std::move(body));
        response.set_header("Cache-Control","no-store");
        return response;
    });
}
} // namespace printora


