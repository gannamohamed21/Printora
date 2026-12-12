#include "AdminSetup.hpp"
#include "AuthService.hpp"
#include "../database/OrderRepository.hpp"
#include <windows.h>
#include <array>
#include <iostream>
#include <stdexcept>

namespace printora {
namespace {
std::string readHidden(const char* prompt) {
    const auto input = GetStdHandle(STD_INPUT_HANDLE);
    DWORD mode = 0;
    if (!GetConsoleMode(input,&mode) || !SetConsoleMode(input,mode & ~ENABLE_ECHO_INPUT)) {
        throw std::runtime_error("Run administrator setup in an interactive Windows terminal.");
    }
    std::cout << prompt << std::flush;
    std::array<wchar_t, 260> buffer{};
    DWORD count = 0;
    const BOOL read = ReadConsoleW(input,buffer.data(),static_cast<DWORD>(buffer.size()),&count,nullptr);
    SetConsoleMode(input,mode);
    std::cout << '\n';
    if (!read || count == buffer.size()) {
        SecureZeroMemory(buffer.data(),sizeof buffer);
        throw std::invalid_argument("Could not read password or input was too long.");
    }
    while (count && (buffer[count-1] == L'\r' || buffer[count-1] == L'\n')) --count;
    std::array<char,1040> utf8{};
    const int length = WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,buffer.data(),
        static_cast<int>(count),utf8.data(),static_cast<int>(utf8.size()),nullptr,nullptr);
    SecureZeroMemory(buffer.data(),sizeof buffer);
    std::string password(utf8.data(),length);
    SecureZeroMemory(utf8.data(),sizeof utf8);
    return password;
}
}

int setupAdministrator(const std::string& databasePath) {
    auto password = readHidden("Administrator password: ");
    std::string confirmation;
    bool created;
    try {
        confirmation = readHidden("Confirm password: ");
        validatePassword(password);
        if (password != confirmation) throw std::invalid_argument("Passwords do not match.");
        OrderRepository schema(databasePath);
        UserRepository users(databasePath);
        created = AuthService(users).provisionAdmin(password,confirmation);
    } catch (...) {
        SecureZeroMemory(password.data(),password.size());
        SecureZeroMemory(confirmation.data(),confirmation.size());
        throw;
    }
    SecureZeroMemory(password.data(),password.size());
    SecureZeroMemory(confirmation.data(),confirmation.size());
    std::cout << (created ? "Administrator created.\n" : "Administrator already exists.\n");
    return created ? 0 : 1;
}
}
