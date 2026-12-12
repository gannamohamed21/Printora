cmake_minimum_required(VERSION 3.16)
project(Printora LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

enable_testing()

add_executable(shared_contract_tests backend/tests/core/shared_contract_tests.cpp)
target_include_directories(shared_contract_tests PRIVATE backend/shared)
add_test(NAME shared_contract_tests COMMAND shared_contract_tests)

add_library(printora_monitor STATIC backend/monitor/PatternMonitor.cpp)
target_include_directories(printora_monitor PUBLIC backend/monitor)

add_library(printora_pricing STATIC
    backend/patterns/factory/PrintProduct.cpp
    backend/patterns/factory/PrintCreator.cpp
    backend/patterns/decorator/PrintDecorator.cpp
    backend/student/pricing/PricingService.cpp
)
target_include_directories(printora_pricing
    PUBLIC backend/shared backend/student/pricing
    PRIVATE backend/patterns backend/patterns/factory backend/patterns/decorator
)

target_link_libraries(printora_pricing PRIVATE printora_monitor)

add_executable(pricing_tests backend/tests/core/pricing_tests.cpp)
target_link_libraries(pricing_tests PRIVATE printora_pricing)
add_test(NAME pricing_tests COMMAND pricing_tests)

set(PRINTORA_SQLITE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/sqlite" CACHE PATH
    "Directory containing the SQLite amalgamation")
if(EXISTS "${PRINTORA_SQLITE_DIR}/sqlite3.c" AND EXISTS "${PRINTORA_SQLITE_DIR}/sqlite3.h")
    enable_language(C)
    add_library(printora_sqlite STATIC "${PRINTORA_SQLITE_DIR}/sqlite3.c")
    target_include_directories(printora_sqlite PUBLIC "${PRINTORA_SQLITE_DIR}")
elseif(WIN32)
    find_path(PRINTORA_WINSQLITE_INCLUDE winsqlite3.h HINTS ENV INCLUDE
        PATH_SUFFIXES winsqlite)
    find_library(PRINTORA_WINSQLITE_LIBRARY winsqlite3 HINTS ENV LIB)
    if(NOT PRINTORA_WINSQLITE_INCLUDE OR NOT PRINTORA_WINSQLITE_LIBRARY)
        message(FATAL_ERROR "Use a Windows SDK developer environment or set PRINTORA_SQLITE_DIR.")
    endif()
    add_library(printora_sqlite INTERFACE)
    target_include_directories(printora_sqlite INTERFACE "${PRINTORA_WINSQLITE_INCLUDE}")
    target_compile_definitions(printora_sqlite INTERFACE PRINTORA_USE_WINSQLITE)
    target_link_libraries(printora_sqlite INTERFACE "${PRINTORA_WINSQLITE_LIBRARY}")
else()
    message(FATAL_ERROR "Set PRINTORA_SQLITE_DIR to a local SQLite amalgamation (3.35 or newer).")
endif()

target_link_libraries(printora_monitor PRIVATE printora_sqlite)

set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS database/schema.sql)
file(READ database/schema.sql PRINTORA_ORDER_SCHEMA)
configure_file(backend/database/OrderSchema.hpp.in generated/OrderSchema.hpp @ONLY)

add_library(printora_orders STATIC
    backend/database/OrderRepository.cpp
    backend/patterns/singleton/PrintQueueManager.cpp
)
target_include_directories(printora_orders
    PUBLIC backend/database backend/patterns/singleton backend/shared
    PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated"
)
target_link_libraries(printora_orders PRIVATE printora_sqlite printora_pricing printora_monitor)

add_executable(repository_tests backend/tests/core/repository_tests.cpp)
target_link_libraries(repository_tests PRIVATE printora_orders)
add_test(NAME repository_tests COMMAND repository_tests)

add_executable(queue_manager_tests backend/tests/core/queue_manager_tests.cpp)
target_link_libraries(queue_manager_tests PRIVATE printora_orders printora_sqlite)
add_test(NAME queue_manager_tests COMMAND queue_manager_tests)

add_library(printora_queue_patterns STATIC
    backend/patterns/strategy/QueueStrategy.cpp
    backend/patterns/observer/OrderEventPublisher.cpp
)
target_link_libraries(printora_queue_patterns PRIVATE printora_monitor)

add_library(printora_admin_observers STATIC backend/admin/AdminObservers.cpp)
target_link_libraries(printora_admin_observers PRIVATE printora_monitor printora_sqlite)
add_executable(admin_pattern_tests backend/tests/admin/AdminPatternTests.cpp)
target_link_libraries(admin_pattern_tests PRIVATE printora_queue_patterns printora_admin_observers)
add_test(NAME admin_pattern_tests COMMAND admin_pattern_tests)

option(PRINTORA_BUILD_SERVER "Build the Crow server" ON)
if(PRINTORA_BUILD_SERVER)
    set(PRINTORA_CROW_INCLUDE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/crow/include"
        CACHE PATH "Crow include directory")
    set(PRINTORA_ASIO_INCLUDE_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/asio/asio/include"
        CACHE PATH "Standalone Asio include directory")
    if(NOT EXISTS "${PRINTORA_CROW_INCLUDE_DIR}/crow.h" OR
       NOT EXISTS "${PRINTORA_ASIO_INCLUDE_DIR}/asio.hpp")
        message(FATAL_ERROR "Set PRINTORA_CROW_INCLUDE_DIR and PRINTORA_ASIO_INCLUDE_DIR to the local headers, or configure with PRINTORA_BUILD_SERVER=OFF for core tests.")
    endif()

    find_package(Threads REQUIRED)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS database/auth_v1.sql)
    file(READ database/auth_v1.sql PRINTORA_AUTH_SCHEMA)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS database/campus_v2.sql)
    file(READ database/campus_v2.sql PRINTORA_CAMPUS_SCHEMA)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS database/monitor_v3.sql)
    file(READ database/monitor_v3.sql PRINTORA_MONITOR_SCHEMA)
    configure_file(backend/auth/AuthSchema.hpp.in generated/AuthSchema.hpp @ONLY)
    add_library(printora_auth STATIC backend/auth/PasswordService.cpp
        backend/auth/UserRepository.cpp backend/auth/AuthService.cpp)
    target_include_directories(printora_auth PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")
    target_link_libraries(printora_auth PRIVATE printora_sqlite bcrypt)
    add_executable(auth_tests backend/tests/core/auth_tests.cpp)
    target_link_libraries(auth_tests PRIVATE printora_auth printora_orders printora_sqlite)
    add_test(NAME auth_tests COMMAND auth_tests)
    add_executable(printora_server
        backend/main.cpp backend/student/StudentRoutes.cpp
        backend/auth/AuthRoutes.cpp backend/auth/AdminSetup.cpp
        backend/campus/CampusService.cpp backend/campus/CampusRoutes.cpp
        backend/admin/AdminModule.cpp backend/admin/AdminRoutes.cpp)
    target_include_directories(printora_server SYSTEM PRIVATE
        "${PRINTORA_CROW_INCLUDE_DIR}" "${PRINTORA_ASIO_INCLUDE_DIR}")
    target_compile_definitions(printora_server PRIVATE
        ASIO_STANDALONE CROW_DISABLE_STATIC_DIR
        PRINTORA_PROJECT_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    target_link_libraries(printora_server PRIVATE printora_orders printora_pricing printora_queue_patterns printora_admin_observers printora_auth printora_sqlite printora_monitor Threads::Threads)
    if(WIN32)
        target_compile_definitions(printora_server PRIVATE _WIN32_WINNT=0x0A00 NOMINMAX)
        target_link_libraries(printora_server PRIVATE ws2_32 mswsock)
    endif()

    find_program(PRINTORA_POWERSHELL NAMES pwsh powershell)
    if(NOT PRINTORA_POWERSHELL)
        message(FATAL_ERROR "PowerShell is required to run the student API tests.")
    endif()
    add_test(NAME student_api_tests COMMAND "${PRINTORA_POWERSHELL}" -NoProfile -ExecutionPolicy RemoteSigned
        -File "${CMAKE_CURRENT_SOURCE_DIR}/backend/tests/core/student_api_tests.ps1"
        -Server "$<TARGET_FILE:printora_server>" -Fixture "$<TARGET_FILE:auth_tests>")
    set_tests_properties(student_api_tests PROPERTIES TIMEOUT 60)
    add_test(NAME integration_api_tests COMMAND "${PRINTORA_POWERSHELL}" -NoProfile -ExecutionPolicy RemoteSigned
        -File "${CMAKE_CURRENT_SOURCE_DIR}/backend/tests/core/student_api_tests.ps1"
        -Server "$<TARGET_FILE:printora_server>" -Fixture "$<TARGET_FILE:auth_tests>" -Integration)
    set_tests_properties(integration_api_tests PROPERTIES TIMEOUT 60)
    add_test(NAME auth_api_tests COMMAND "${PRINTORA_POWERSHELL}" -NoProfile -ExecutionPolicy RemoteSigned
        -File "${CMAKE_CURRENT_SOURCE_DIR}/backend/tests/core/student_api_tests.ps1"
        -Server "$<TARGET_FILE:printora_server>" -Fixture "$<TARGET_FILE:auth_tests>" -AuthChecks)
    set_tests_properties(auth_api_tests PROPERTIES TIMEOUT 60)
    add_test(NAME campus_api_tests COMMAND "${PRINTORA_POWERSHELL}" -NoProfile -ExecutionPolicy RemoteSigned
        -File "${CMAKE_CURRENT_SOURCE_DIR}/backend/tests/core/student_api_tests.ps1"
        -Server "$<TARGET_FILE:printora_server>" -Fixture "$<TARGET_FILE:auth_tests>" -CampusChecks)
    set_tests_properties(campus_api_tests PROPERTIES TIMEOUT 60)
    add_test(NAME pattern_monitor_api_tests COMMAND "${PRINTORA_POWERSHELL}" -NoProfile -ExecutionPolicy RemoteSigned
        -File "${CMAKE_CURRENT_SOURCE_DIR}/backend/tests/core/student_api_tests.ps1"
        -Server "$<TARGET_FILE:printora_server>" -Fixture "$<TARGET_FILE:auth_tests>" -MonitorChecks)
    set_tests_properties(pattern_monitor_api_tests PROPERTIES TIMEOUT 60)
endif()
