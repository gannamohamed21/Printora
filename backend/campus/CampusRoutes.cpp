#include "CampusRoutes.hpp"
#include "../patterns/singleton/PrintQueueManager.hpp"
#include <algorithm>
#include <charconv>

namespace printora {
namespace {
using Json = crow::json::wvalue;
crow::response reply(int status,const Json& body) {
    crow::response response(status,body.dump());
    response.set_header("Content-Type","application/json; charset=utf-8");
    response.set_header("Cache-Control","no-store");
    return response;
}
crow::response error(int status,const std::string& message) { return reply(status,Json{{"error",message}}); }
template<typename Handler>
crow::response safely(Handler handler) {
    try { return handler(); }
    catch (const std::invalid_argument& e) { return error(400,e.what()); }
    catch (const std::exception&) { return error(500,"Campus service is temporarily unavailable."); }
}
bool matchingStudent(const User& user,const CampusFilter& filter) {
    return (filter.campus.empty() || user.campusId == filter.campus) &&
           (filter.faculty.empty() || user.facultyId == filter.faculty) &&
           containsSearch(user.fullName+" "+user.studentId+" "+user.username+" "+user.email,filter.search);
}
}

std::vector<std::int64_t> readNotificationClear(const crow::request& request) {
    const auto body = crow::json::load(request.body);
    const auto invalid = std::invalid_argument("Supply notification IDs or select all.");
    if (!body || body.t() != crow::json::type::Object) throw invalid;
    if (body.has("all") && !body.has("ids") && body["all"].t() == crow::json::type::True) return {};
    if (body.has("all") || !body.has("ids") || body["ids"].t() != crow::json::type::List || !body["ids"].size())
        throw invalid;
    std::vector<std::int64_t> ids;
    for (const auto& value : body["ids"]) {
        if (value.t() != crow::json::type::Number || value.nt() != crow::json::num_type::Unsigned_integer)
            throw invalid;
        std::int64_t id;
        try { id = value.i(); } catch (const std::exception&) { throw invalid; }
        if (id <= 0) throw invalid;
        ids.push_back(id);
    }
    return ids;
}

CampusFilter readCampusFilter(const crow::request& request) {
    auto parameter = [&](const char* key) -> std::string {
        const auto value = request.url_params.get(key);
        return value ? value : "";
    };
    return {parameter("campus_id"),parameter("faculty_id"),parameter("status"),parameter("search")};
}

void registerCampusRoutes(crow::SimpleApp& app,AuthRoutes& auth,UserRepository& users,
                          CampusService& campus,PrintQueueManager& orders) {
    CROW_ROUTE(app,"/api/admin/students")([&](const crow::request& request) {
        crow::response denied;
        if (!auth.require(request,"admin",denied)) return denied;
        return safely([&] {
            const auto filter = readCampusFilter(request);
            campus.validate(filter);
            Json::list result;
            for (const auto& user : users.students()) {
                if (!matchingStudent(user,filter)) continue;
                Json lastOrderAt;
                if (!user.lastOrderAt.empty()) lastOrderAt = user.lastOrderAt;
                result.emplace_back(Json{{"full_name",user.fullName},{"student_id",user.studentId},
                    {"username",user.username},{"email",user.email},{"role",user.role},{"campus",user.campus},{"faculty",user.faculty},
                    {"campus_id",user.campusId},{"faculty_id",user.facultyId},{"created_at",user.createdAt},
                    {"order_count",user.orders},{"last_order_at",std::move(lastOrderAt)},{"active",user.active}});
            }
            return reply(200,Json{{"students",std::move(result)}});
        });
    });
    CROW_ROUTE(app,"/api/admin/students/<string>/status").methods(crow::HTTPMethod::PATCH)
    ([&](const crow::request& request,const std::string& studentId) {
        crow::response denied;
        if (!auth.require(request,"admin",denied,true)) return denied;
        return safely([&] {
            auto body = crow::json::load(request.body);
            if (!body || body.t() != crow::json::type::Object || !body.has("active") ||
                (body["active"].t() != crow::json::type::True && body["active"].t() != crow::json::type::False))
                return error(400,"Expected a boolean active field.");
            if (!users.setStudentActive(studentId,body["active"].b())) return error(404,"Student account not found.");
            return reply(200,Json{{"ok",true}});
        });
    });
    CROW_ROUTE(app,"/api/admin/students/<string>/orders")([&](const crow::request& request,const std::string& studentId) {
        crow::response denied;
        if (!auth.require(request,"admin",denied)) return denied;
        return safely([&] {
            for (const auto& student : users.students()) {
                if (student.studentId != studentId) continue;
                Json::list result;
                for (const auto& order : orders.listStudentOrders(student.id))
                    result.emplace_back(Json{{"id",order.id},{"title",order.title},{"status",campusStatus(order.status)},
                                             {"total_piastres",order.total_piastres},{"created_at",order.created_at}});
                return reply(200,Json{{"orders",std::move(result)}});
            }
            return error(404,"Student account not found.");
        });
    });
    CROW_ROUTE(app,"/api/student/notifications")([&](const crow::request& request) {
        crow::response denied;
        const auto user = auth.require(request,"student",denied);
        if (!user) return denied;
        return safely([&] {
            Json::list result;
            int unread = 0;
            for (const auto& notice : campus.notifications(user->id)) {
                if (!notice.read) ++unread;
                result.emplace_back(Json{{"id",notice.id},{"order_id",notice.orderId},{"status",notice.status},
                    {"message",notice.message},{"created_at",notice.createdAt},{"read",notice.read}});
            }
            return reply(200,Json{{"notifications",std::move(result)},{"unread_count",unread}});
        });
    });
    CROW_ROUTE(app,"/api/student/notifications/clear").methods(crow::HTTPMethod::POST)
    ([&](const crow::request& request) {
        crow::response denied;
        const auto user = auth.require(request,"student",denied,true);
        if (!user) return denied;
        return safely([&] {
            campus.clearNotifications(user->id,readNotificationClear(request));
            return reply(200,Json{{"ok",true}});
        });
    });
    CROW_ROUTE(app,"/api/student/notifications/<string>/read").methods(crow::HTTPMethod::PATCH)
    ([&](const crow::request& request,const std::string& id) {
        crow::response denied;
        const auto user = auth.require(request,"student",denied,true);
        if (!user) return denied;
        return safely([&] {
            std::int64_t number = 0;
            if (id != "all") {
                const auto parsed = std::from_chars(id.data(),id.data()+id.size(),number);
                if (parsed.ec != std::errc{} || parsed.ptr != id.data()+id.size() || number <= 0) return error(404,"Notification not found.");
            }
            if (!campus.markRead(user->id,number)) return error(404,"Notification not found.");
            return reply(200,Json{{"ok",true}});
        });
    });
    CROW_ROUTE(app,"/api/admin/analytics")([&](const crow::request& request) {
        crow::response denied;
        if (!auth.require(request,"admin",denied)) return denied;
        return safely([&] {
            const auto filter = readCampusFilter(request);
            const auto selected = campus.filterOrders(orders,filter);
            const auto locations = campus.locations();
            const auto students = users.students();
            std::map<std::string,std::string> campuses;
            for (const auto& item : users.campuses()) campuses[item.campusId] = item.campus;
            Json::list result;
            for (const auto& [id,name] : campuses) {
                if (!filter.campus.empty() && filter.campus != id) continue;
                int registered = 0, total = 0, pending = 0, completed = 0;
                std::int64_t value = 0;
                std::map<std::string,int> faculties,types,services;
                for (const auto& student : students) if (student.campusId == id && matchingStudent(student,filter)) ++registered;
                for (const auto& order : selected) {
                    const auto& location = locations.at(order.id);
                    if (location.campus != id) continue;
                    ++total;
                    if (order.status == OrderStatus::Pending) ++pending;
                    if (order.status == OrderStatus::Completed) { ++completed; value += order.total_piastres; }
                    if (!location.faculty.empty()) ++faculties[location.faculty];
                    ++types[order.type == OrderType::Document ? "document" : order.type == OrderType::Poster ? "poster" : "presentation"];
                    for (const auto service : order.services)
                        ++services[service == PrintService::ColorPrinting ? "color_printing" : service == PrintService::Binding ? "binding" : "lamination"];
                }
                auto counts = [](const std::map<std::string,int>& entries) {
                    Json data = Json::object{};
                    for (const auto& [key,count] : entries) data[key] = count;
                    return data;
                };
                std::vector<std::pair<std::string,int>> ranked(services.begin(),services.end());
                std::stable_sort(ranked.begin(),ranked.end(),[](const auto& a,const auto& b) {
                    return a.second > b.second;
                });
                Json::list mostRequested;
                for (const auto& [service,count] : ranked)
                    mostRequested.emplace_back(Json{{"service",service},{"count",count}});
                result.emplace_back(Json{{"campus_id",id},{"campus",name},{"registered_students",registered},
                    {"total_orders",total},{"pending_orders",pending},{"completed_orders",completed},
                    {"completed_value_piastres",value},{"orders_per_faculty",counts(faculties)},
                    {"print_types",counts(types)},{"services",counts(services)},
                    {"most_requested_services",std::move(mostRequested)}});
            }
            return reply(200,Json{{"campuses",std::move(result)}});
        });
    });
}
}
