#include "../../auth/AuthService.hpp"
#include "../../database/OrderRepository.hpp"
#include "../../database/Sqlite.hpp"
#include "DatabaseTestSupport.hpp"
#include <iostream>

namespace printora {
namespace {
Order legacyOrder() {
    return {"","Legacy Student","Legacy print",OrderType::Document,1,1,false,{},50,
            OrderStatus::Pending,"2026-12-11T00:00:00Z"};
}

void testAccounts() {
    TemporaryDatabase temporary;
    const auto path = temporary.path();
    OrderRepository orders(path);
    const auto legacy = orders.saveOrder(legacyOrder());
    const auto password = newSessionToken() + " \xC3\xA9";
    User student;
    student.fullName = "Test Student";
    student.studentId = "001";
    student.username = "student";
    student.email = "student@example.test";
    student.campusId = "heliopolis";
    student.facultyId = "engineering";
    {
        UserRepository users(path);
        AuthService auth(users);
        check(auth.registerStudent(student,password,password),"Could not register a Unicode password.");
        PasswordDigest digest;
        auto user = users.findLogin("STUDENT@example.test",digest);
        check(user && user->studentId == "001" && user->role == "student","Student identity did not persist.");
        check(digest.hash.size() == 64 && digest.hash != password && digest.salt.size() == 32 &&
              digest.iterations >= 600000,"Invalid stored password digest.");
        check(hashPassword(password).salt != digest.salt,"Password salts must be unique.");
        check(auth.login(student.email,password).has_value() && !auth.login(student.email,"wrong password"),
              "Password verification failed.");
        check(orders.getOrderById(legacy).has_value() && !orders.getOrderById(legacy,user->id),"Legacy ownership changed.");
        const auto owned = orders.saveOrder(legacyOrder(),OrderOwner{user->id,user->campusId,user->facultyId});
        check(orders.getOrderById(owned,user->id).has_value(),"Owned order not accessible to its owner.");
        const auto token = newSessionToken();
        const auto hashed = sessionHash(token);
        users.addSession(user->id,hashed);
        check(users.sessionUser(hashed).has_value() && !users.sessionUser(token),"Session token was not hashed.");
        sqlite3* raw = nullptr;
        const int opened = sqlite3_open(path.c_str(),&raw);
        const std::unique_ptr<sqlite3,decltype(&sqlite3_close)> db(raw,sqlite3_close);
        check(opened == SQLITE_OK,"Could not open test database.");
        db::execute(raw,"UPDATE sessions SET expires_at=0");
        check(!users.sessionUser(hashed),"Expired session was accepted.");
        db::Statement snapshot(raw,"SELECT campus_id,faculty_id FROM orders WHERE student_user_id IS NOT NULL");
        check(snapshot.next() && snapshot.text(0) == student.campusId && snapshot.text(1) == student.facultyId,
              "Campus and faculty snapshots were not persisted.");
    }
    UserRepository repeated(path);
    check(repeated.students().size() == 1 && repeated.campuses().size() == 11 &&
          orders.listOrders().size() == 2,"Repeated migration changed data.");
}
}
}

int main(int argc,char* argv[]) {
    using namespace printora;
    try {
        const std::string option = argc > 1 ? argv[1] : "";
        if (argc == 3 && (option == "--expire-fixture" || option == "--monitor-v2" ||
                          option == "--monitor-failure" || option == "--monitor-recover" ||
                          option == "--monitor-check")) {
            sqlite3* raw = nullptr;
            const int opened = sqlite3_open(argv[2],&raw);
            const std::unique_ptr<sqlite3,decltype(&sqlite3_close)> db(raw,sqlite3_close);
            check(opened == SQLITE_OK,"Could not open fixture database.");
            if (option == "--expire-fixture") {
                db::execute(raw,"UPDATE sessions SET expires_at=0");
            } else if (option == "--monitor-v2") {
                db::execute(raw,"BEGIN; DROP TABLE pattern_monitor_queue_state; DROP TABLE pattern_monitor_events; "
                                "DROP TABLE pattern_monitor_counters; PRAGMA user_version=2; COMMIT;");
            } else if (option == "--monitor-failure") {
                db::execute(raw,"CREATE TRIGGER fail_monitor_counter BEFORE UPDATE ON pattern_monitor_counters "
                                "BEGIN SELECT RAISE(ABORT,'Simulated monitor write failure'); END;");
            } else if (option == "--monitor-recover") {
                db::execute(raw,"DROP TRIGGER fail_monitor_counter;");
            } else {
                db::Statement totals(raw,"SELECT (SELECT count(*) FROM pattern_monitor_events), "
                                         "(SELECT count(*) FROM pattern_monitor_counters), "
                                         "(SELECT max(executions) FROM pattern_monitor_counters)");
                check(totals.next() && totals.integer(0) == 200 && totals.integer(1) == 5 &&
                      totals.integer(2) > 200,"Stored monitor history or counters are incorrect.");
            }
            return 0;
        }
        // Only invoked by HTTP tests with a temporary database and a generated fixture password.
        if (argc == 3 && (std::string(argv[1]) == "--fixture" || std::string(argv[1]) == "--legacy-fixture")) {
            OrderRepository schema(argv[2]);
            if (std::string(argv[1]) == "--legacy-fixture") schema.saveOrder(legacyOrder());
            UserRepository users(argv[2]);
            std::string password;
            std::getline(std::cin,password);
            return AuthService(users).provisionAdmin(password,password) ? 0 : 1;
        }
        testAccounts();
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
