#include "admin/AdminModule.hpp"
#include "auth/AdminSetup.hpp"
#include "auth/AuthRoutes.hpp"
#include "campus/CampusRoutes.hpp"
#include "PrintQueueManager.hpp"
#include "PatternMonitor.hpp"
#include "student/StudentRoutes.hpp"

#include <charconv>
#include <filesystem>
#include <stdexcept>
#include <string_view>

namespace printora {
namespace {

namespace fs = std::filesystem;

crow::response frontendFile(const fs::path& root, const std::string& name) {
    // Reject rooted paths, Windows alternate streams, and ambiguous separators.
    if (name.find_first_of("\\:%") != std::string::npos || name.find('\0') != std::string::npos) {
        return crow::response(404);
    }
    const auto relative = fs::u8path(name);
    if (relative.has_root_path()) {
        return crow::response(404);
    }
    for (const auto& component : relative) {
        if (component == ".." || component == ".") {
            return crow::response(404);
        }
    }

    std::error_code error;
    const auto file = fs::canonical(root / relative, error);
    if (error) {
        return crow::response(404);
    }
    const auto inside = file.lexically_relative(root);
    if (inside.empty() || *inside.begin() == ".." || !fs::is_regular_file(file, error) || error) {
        return crow::response(404);
    }

    crow::response response;
    response.set_static_file_info_unsafe(file.string());
    return response;
}

crow::response protectedFile(const fs::path& frontend,const std::string& name,
                             AuthRoutes& auth,const crow::request& request,const char* role) {
    crow::response denied;
    if (auth.require(request,role,denied)) {
        auto response = frontendFile(frontend,name);
        response.set_header("Cache-Control","no-store");
        return response;
    }
    if (denied.code != 401) return denied;
    crow::response redirect(303);
    redirect.set_header("Location","/");
    redirect.set_header("Cache-Control","no-store");
    return redirect;
}

void registerFrontendRoutes(crow::SimpleApp& app, const fs::path& frontend, AuthRoutes& auth) {
    CROW_ROUTE(app, "/")([frontend] { return frontendFile(frontend, "auth/index.html"); });
    CROW_ROUTE(app, "/auth/<path>")([frontend](const std::string& name) {
        return frontendFile(frontend, "auth/" + name);
    });
    CROW_ROUTE(app, "/student/")([frontend,&auth](const crow::request& request) {
        return protectedFile(frontend,"student/index.html",auth,request,"student");
    });
    CROW_ROUTE(app, "/admin/")([frontend,&auth](const crow::request& request) {
        return protectedFile(frontend,"admin/index.html",auth,request,"admin");
    });
    CROW_ROUTE(app, "/student/<path>")([frontend,&auth](const crow::request& request,const std::string& name) {
        return protectedFile(frontend,"student/" + name,auth,request,"student");
    });
    CROW_ROUTE(app, "/admin/<path>")([frontend,&auth](const crow::request& request,const std::string& name) {
        return protectedFile(frontend,"admin/" + name,auth,request,"admin");
    });
    CROW_ROUTE(app, "/shared/<path>")([frontend](const std::string& name) {
        return frontendFile(frontend, "shared/" + name);
    });
    CROW_ROUTE(app, "/css/<path>")([frontend](const std::string& name) {
        return frontendFile(frontend, "css/" + name);
    });
    CROW_ROUTE(app, "/js/<path>")([frontend](const std::string& name) {
        return frontendFile(frontend, "js/" + name);
    });
    CROW_CATCHALL_ROUTE(app)([](const crow::request& request, crow::response& response) {
        if (request.url.compare(0, 5, "/api/") == 0) {
            crow::json::wvalue body;
            body["error"] = "API endpoint not found";
            response.body = body.dump();
            response.set_header("Content-Type", "application/json");
        }
        response.end();
    });
}

int runServer(int argc, char* argv[]) {
    if (argc >= 2 && std::string_view(argv[1]) == "--cleanup-test-student") {
        if (argc < 3 || argc > 4) throw std::invalid_argument("Usage: --cleanup-test-student email [database-path]");
        const auto path = argc == 4 ? fs::absolute(fs::u8path(argv[3])) : fs::u8path(PRINTORA_PROJECT_DIR) / "database/printora.db";
        if (!fs::is_regular_file(path)) throw std::invalid_argument("Select an existing database.");
        CampusService campus(path.u8string());
        return campus.cleanup(argv[2],path.u8string()+".backup-"+newSessionToken().substr(0,12)+".db");
    }
    if (argc > 3) {
        throw std::invalid_argument("Usage: printora_server [database-path] [port]");
    }
    const bool setup = argc >= 2 && std::string_view(argv[1]) == "--provision-admin";
    unsigned int port = 8080;
    if (!setup && argc == 3) {
        const std::string_view argument(argv[2]);
        const auto result = std::from_chars(argument.data(), argument.data() + argument.size(), port);
        if (result.ec != std::errc{} || result.ptr != argument.data() + argument.size() ||
            port == 0 || port > 65535) {
            throw std::invalid_argument("Port must be between 1 and 65535.");
        }
    }

    const auto project = fs::u8path(PRINTORA_PROJECT_DIR);
    const int pathArgument = setup ? 2 : 1;
    const auto database = argc > pathArgument ? fs::absolute(fs::u8path(argv[pathArgument])) : project / "database/printora.db";
    fs::create_directories(database.parent_path());

    if (setup) return setupAdministrator(database.u8string());

    OrderRepository schema(database.u8string());
    UserRepository users(database.u8string());
    monitor::initialize(database.u8string());
    AuthRoutes auth(users,port);
    CampusService campus(database.u8string());
    StudentNotificationObserver studentNotifications(campus);
    AdminModule admin(auth,campus,database.u8string());
    admin.observe(studentNotifications);
    auto& orders = PrintQueueManager::getInstance();
    orders.initialize(database.u8string(), admin.events());

    crow::SimpleApp app;
    auth.registerRoutes(app);
    registerStudentRoutes(app, orders,auth,campus);
    registerCampusRoutes(app,auth,users,campus,orders);
    admin.registerRoutes(app, orders);
    registerFrontendRoutes(app, fs::canonical(project / "frontend"),auth);

    std::cout << "Printora student and admin server\n" << std::flush;
    // Crow counts the acceptor separately from the one request worker.
    app.bindaddr("127.0.0.1").port(static_cast<std::uint16_t>(port)).concurrency(2).run();
    return 0;
}

}
}

int main(int argc, char* argv[]) {
    try {
        return printora::runServer(argc, argv);
    } catch (const std::exception& error) {
        std::cerr << "Could not run Printora: " << error.what() << '\n';
        return 1;
    }
}
