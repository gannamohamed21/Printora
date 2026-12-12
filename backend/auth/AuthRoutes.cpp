#include "AuthRoutes.hpp"

namespace printora {
namespace {
using Json = crow::json::wvalue;

crow::response reply(int status, const Json& body) {
    crow::response result(status,body.dump());
    result.set_header("Content-Type","application/json; charset=utf-8");
    result.set_header("Cache-Control","no-store");
    return result;
}

crow::response problem(int status, const std::string& message) {
    return reply(status,Json{{"error",message}});
}

std::string sessionToken(const crow::request& request) {
    const std::string& header = request.get_header_value("Cookie");
    std::size_t start = 0;
    while (start < header.size()) {
        const auto end = header.find(';',start);
        const auto first = header.find_first_not_of(" \t",start);
        if (first != std::string::npos && first < end && header.compare(first,17,"printora_session=") == 0) {
            auto token = header.substr(first + 17,end == std::string::npos ? end : end - first - 17);
            if (token.size() == 64 && token.find_first_not_of("0123456789abcdef") == std::string::npos) return token;
            return {};
        }
        if (end == std::string::npos) break;
        start = end + 1;
    }
    return {};
}

crow::json::rvalue readBody(const crow::request& request) {
    if (request.body.size() > 8192 || request.body.find('\0') != std::string::npos)
        throw std::invalid_argument("Expected a JSON object.");
    auto body = crow::json::load(request.body);
    if (!body || body.t() != crow::json::type::Object) throw std::invalid_argument("Expected a JSON object.");
    return body;
}

std::string field(const crow::json::rvalue& body, const char* name) {
    if (!body.has(name) || body[name].t() != crow::json::type::String)
        throw std::invalid_argument(std::string("Expected a string for ") + name + ".");
    return body[name].s();
}

Json profile(const User& user) {
    return Json{{"full_name",user.fullName},{"student_id",user.studentId},{"username",user.username},
        {"email",user.email},{"role",user.role},{"campus_id",user.campusId},{"faculty_id",user.facultyId},
        {"campus",user.campus},{"faculty",user.faculty},{"created_at",user.createdAt}};
}

template<typename Handler>
crow::response safely(Handler handler) {
    try { return handler(); }
    catch (const std::invalid_argument& error) { return problem(400,error.what()); }
    catch (const std::exception&) { return problem(500,"Account service is temporarily unavailable."); }
}
}

AuthRoutes::AuthRoutes(UserRepository& users, unsigned port)
    : users(users), service(users), host(port == 80 ? "localhost" : "localhost:" + std::to_string(port)) {}

bool AuthRoutes::sameOrigin(const crow::request& request) const {
    const auto& origin = request.get_header_value("Origin");
    return request.get_header_value("Host") == host &&
           (origin.empty() || origin == "http://" + host) &&
           request.get_header_value("X-Printora-Request") == "1";
}

std::optional<User> AuthRoutes::currentUser(const crow::request& request) const {
    if (request.get_header_value("Host") != host) return std::nullopt;
    const auto token = sessionToken(request);
    return token.empty() ? std::nullopt : users.sessionUser(sessionHash(token));
}

std::optional<User> AuthRoutes::require(const crow::request& request,const char* role,
                                       crow::response& error,bool mutation) const {
    try {
        const auto user = currentUser(request);
        if (!user) error = problem(401,"Sign in to continue.");
        else if (*role && user->role != role) error = problem(403,"This account cannot access this resource.");
        else if (mutation && !sameOrigin(request)) error = problem(403,"Request origin could not be verified.");
        else return user;
    } catch (const std::exception&) {
        error = problem(500,"Account service is temporarily unavailable.");
    }
    return std::nullopt;
}

void AuthRoutes::registerRoutes(crow::SimpleApp& app) {
    CROW_ROUTE(app,"/api/campuses")([this] {
        return safely([&] {
            Json::list campuses;
            std::string lastCampus;
            for (const auto& item : users.campuses()) {
                if (lastCampus != item.campusId) {
                    lastCampus = item.campusId;
                    campuses.emplace_back(Json{{"id",item.campusId},{"name",item.campus},
                                               {"location",item.location},{"faculties",Json::list{}}});
                }
                auto& faculties = campuses.back()["faculties"];
                faculties[faculties.size()] = Json{{"id",item.facultyId},{"name",item.faculty}};
            }
            return reply(200,Json{{"campuses",std::move(campuses)}});
        });
    });

    CROW_ROUTE(app,"/api/auth/signup").methods(crow::HTTPMethod::POST)([this](const crow::request& request) {
        if (!sameOrigin(request)) return problem(403,"Request origin could not be verified.");
        return safely([&] {
            const auto body = readBody(request);
            if (body.has("role")) return problem(400,"Public registration is for students.");
            User user;
            user.campusId = field(body,"campus_id");
            user.facultyId = field(body,"faculty_id");
            user.fullName = field(body,"full_name");
            user.studentId = field(body,"student_id");
            user.email = field(body,"email");
            user.username = field(body,"username");
            if (!service.registerStudent(user,field(body,"password"),field(body,"confirm_password")))
                return problem(409,users.accountConflict(user));
            return reply(201,Json{{"ok",true}});
        });
    });

    CROW_ROUTE(app,"/api/auth/login").methods(crow::HTTPMethod::POST)([this](const crow::request& request) {
        if (!sameOrigin(request)) return problem(403,"Request origin could not be verified.");
        return safely([&] {
            const auto now = std::chrono::steady_clock::now();
            while (!loginAttempts.empty() && now - loginAttempts.front() >= std::chrono::minutes(1))
                loginAttempts.pop_front();
            if (loginAttempts.size() >= 12) return problem(429,"Too many sign-in attempts. Try again shortly.");
            loginAttempts.push_back(now);
            const auto body = readBody(request);
            const auto user = service.login(field(body,"email"),field(body,"password"));
            if (!user) return problem(401,"Email or password is incorrect.");
            const auto previous = sessionToken(request);
            if (!previous.empty()) users.removeSession(sessionHash(previous));
            const auto token = newSessionToken();
            users.addSession(user->id,sessionHash(token));
            auto response = reply(200,profile(*user));
            response.set_header("Set-Cookie","printora_session=" + token + "; Path=/; HttpOnly; SameSite=Strict; Max-Age=43200");
            return response;
        });
    });

    CROW_ROUTE(app,"/api/auth/logout").methods(crow::HTTPMethod::POST)([this](const crow::request& request) {
        crow::response denied;
        if (!require(request,"",denied,true)) return denied;
        return safely([&] {
            users.removeSession(sessionHash(sessionToken(request)));
            auto response = reply(200,Json{{"ok",true}});
            response.set_header("Set-Cookie","printora_session=; Path=/; HttpOnly; SameSite=Strict; Max-Age=0");
            return response;
        });
    });

    CROW_ROUTE(app,"/api/auth/me")([this](const crow::request& request) {
        crow::response denied;
        const auto user = require(request,"",denied);
        return user ? reply(200,profile(*user)) : std::move(denied);
    });


}
}
