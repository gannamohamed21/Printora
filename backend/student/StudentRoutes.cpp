#include "StudentRoutes.hpp"
#include "PatternMonitor.hpp"
#include "PricingService.hpp"
#include "PrintQueueManager.hpp"
#include "../auth/AuthRoutes.hpp"
#include "../campus/CampusService.hpp"

#include <iostream>
#include <stdexcept>
#include <utility>

namespace printora {
namespace {

using crow::json::rvalue;
using crow::json::type;
using crow::json::wvalue;

struct QuoteInput {
    OrderType type;
    int pages;
    int copies;
    std::vector<PrintService> services;
};

crow::response jsonResponse(int status, const wvalue& value) {
    crow::response response(status, value.dump());
    response.set_header("Content-Type", "application/json");
    return response;
}

crow::response errorResponse(int status, const char* message) {
    wvalue value;
    value["error"] = message;
    return jsonResponse(status, value);
}

template <typename Handler>
crow::response handleRequest(Handler handler) {
    try {
        return handler();
    } catch (const std::invalid_argument& error) {
        return errorResponse(400, error.what());
    } catch (const std::exception& error) {
        std::cerr << "Student API error: " << error.what() << '\n';
        return errorResponse(500, "Internal server error");
    }
}

rvalue parseBody(const crow::request& request) {
    if (request.body.find('\0') != std::string::npos) {
        throw std::invalid_argument("Expected a valid JSON object.");
    }
    auto body = crow::json::load(request.body);
    if (!body || body.t() != type::Object) {
        throw std::invalid_argument("Expected a valid JSON object.");
    }
    return body;
}

const rvalue& required(const rvalue& body, const char* field) {
    if (!body.has(field)) {
        throw std::invalid_argument(std::string("Missing required field: ") + field);
    }
    return body[field];
}

std::string readString(const rvalue& value, const char* field) {
    if (value.t() != type::String) {
        throw std::invalid_argument(std::string(field) + " must be a string.");
    }
    return value.s();
}

int readQuantity(const rvalue& body, const char* field, int maximum) {
    const auto& value = required(body, field);
    if (value.t() != type::Number || value.nt() != crow::json::num_type::Unsigned_integer) {
        throw std::invalid_argument(std::string(field) + " must be a positive whole number.");
    }
    double number = 0;
    try {
        number = value.d();
    } catch (const std::exception&) {
        throw std::invalid_argument(std::string(field) + " is out of range.");
    }
    if (!(number >= 1 && number <= maximum)) {
        throw std::invalid_argument(std::string(field) + " must be between 1 and " +
                                    std::to_string(maximum) + ".");
    }
    return static_cast<int>(number);
}

OrderType readOrderType(const std::string& value) {
    if (value == "document") return OrderType::Document;
    if (value == "presentation") return OrderType::Presentation;
    if (value == "poster") return OrderType::Poster;
    throw std::invalid_argument("Invalid order type.");
}

PrintService readService(const std::string& value) {
    if (value == "color_printing") return PrintService::ColorPrinting;
    if (value == "binding") return PrintService::Binding;
    if (value == "lamination") return PrintService::Lamination;
    throw std::invalid_argument("Invalid printing service.");
}

QuoteInput readQuoteInput(const rvalue& body) {
    QuoteInput input{readOrderType(readString(required(body, "type"), "type")),
                     readQuantity(body, "pages", 1000), readQuantity(body, "copies", 100), {}};
    const auto& services = required(body, "services");
    if (services.t() != type::List) {
        throw std::invalid_argument("services must be an array.");
    }
    for (const auto& service : services) {
        input.services.push_back(readService(readString(service, "Each printing service")));
    }
    return input;
}

const char* jsonName(OrderType value) {
    switch (value) {
    case OrderType::Document: return "document";
    case OrderType::Presentation: return "presentation";
    case OrderType::Poster: return "poster";
    }
    throw std::logic_error("Cannot serialize order type.");
}

const char* jsonName(PrintService value) {
    switch (value) {
    case PrintService::ColorPrinting: return "color_printing";
    case PrintService::Binding: return "binding";
    case PrintService::Lamination: return "lamination";
    }
    throw std::logic_error("Cannot serialize printing service.");
}

const char* jsonName(OrderStatus value) {
    switch (value) {
    case OrderStatus::Pending: return "pending";
    case OrderStatus::Printing: return "printing";
    case OrderStatus::Ready: return "ready";
    case OrderStatus::Completed: return "completed";
    }
    throw std::logic_error("Cannot serialize order status.");
}

wvalue orderJson(const Order& order) {
    wvalue::list services;
    for (const auto service : order.services) {
        services.emplace_back(jsonName(service));
    }

    wvalue result;
    result["id"] = order.id;
    result["student_name"] = order.student_name;
    result["title"] = order.title;
    result["type"] = jsonName(order.type);
    result["pages"] = order.pages;
    result["copies"] = order.copies;
    result["urgent"] = order.urgent;
    result["services"] = std::move(services);
    result["total_piastres"] = order.total_piastres;
    result["status"] = jsonName(order.status);
    result["created_at"] = order.created_at;
    return result;
}

}

void registerStudentRoutes(crow::SimpleApp& app, PrintQueueManager& orders, AuthRoutes& auth, CampusService& campus) {
    CROW_ROUTE(app, "/api/orders/quote").methods(crow::HTTPMethod::Post)
    ([&auth](const crow::request& request) {
        crow::response denied;
        const auto user = auth.require(request,"student",denied,true);
        if (!user) return denied;
        return handleRequest([&] {
            const auto input = readQuoteInput(parseBody(request));
            const monitor::Context diagnostics(user->campusId);
            const auto quote = PricingService{}.quote(input.type, input.pages, input.copies, input.services);
            wvalue result;
            result["total_piastres"] = quote.total_piastres;
            result["description"] = quote.description;
            result["base_piastres"] = quote.base_piastres;
            wvalue::list breakdown;
            for (std::size_t index = 0; index < input.services.size(); ++index) {
                wvalue line;
                line["service"] = jsonName(input.services[index]);
                line["cost_piastres"] = quote.service_piastres[index];
                breakdown.push_back(std::move(line));
            }
            result["service_costs"] = std::move(breakdown);
            return jsonResponse(200, result);
        });
    });

    CROW_ROUTE(app, "/api/orders").methods(crow::HTTPMethod::Post)
    ([&orders,&auth](const crow::request& request) {
        crow::response denied;
        const auto user = auth.require(request,"student",denied,true);
        if (!user) return denied;
        return handleRequest([&] {
            const auto body = parseBody(request);
            const auto input = readQuoteInput(body);
            const auto title = readString(required(body, "title"), "title");
            const auto& urgent = required(body, "urgent");
            if (urgent.t() != type::True && urgent.t() != type::False) {
                throw std::invalid_argument("urgent must be a boolean.");
            }

            const auto order = orders.createOrder(user->fullName, title, input.type, input.pages,
                input.copies, urgent.b(), input.services, OrderOwner{user->id,user->campusId,user->facultyId});
            return jsonResponse(201, orderJson(order));
        });
    });

    CROW_ROUTE(app, "/api/orders/<string>")
    ([&orders,&auth,&campus](const crow::request& request, const std::string& id) {
        crow::response denied;
        const auto user = auth.require(request,"student",denied);
        if (!user) return denied;
        return handleRequest([&] {
            const auto order = orders.getStudentOrder(id,user->id);
            if (!order) {
                return errorResponse(404, "Order not found");
            }
            auto result = orderJson(*order);
            if (order->status == OrderStatus::Pending) {
                const auto location = campus.locations().at(id).campus;
                const auto queue = campus.queue(orders,location,campus.strategy(location));
                for (std::size_t i = 0; i < queue.size(); ++i) {
                    if (queue[i].id == id) {
                        result["queue_position"] = static_cast<int>(i + 1);
                        break;
                    }
                }
            }
            return jsonResponse(200, result);
        });
    });
    CROW_ROUTE(app, "/api/student/orders")([&orders,&auth](const crow::request& request) {
        crow::response denied;
        const auto user = auth.require(request,"student",denied);
        if (!user) return denied;
        return handleRequest([&] {
            wvalue::list result;
            for (const auto& order : orders.listStudentOrders(user->id)) result.push_back(orderJson(order));
            return jsonResponse(200,wvalue{{"orders",std::move(result)}});
        });
    });
}

}
