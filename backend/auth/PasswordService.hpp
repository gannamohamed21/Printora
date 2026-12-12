#pragma once
#include <string>

namespace printora {
struct PasswordDigest {
    std::string hash, salt;
    int iterations;
};

void validatePassword(const std::string& password);
PasswordDigest hashPassword(const std::string& password);
bool matchesPassword(const std::string& password, const PasswordDigest& digest);
std::string newSessionToken();
std::string sessionHash(const std::string& token);
}
