#include "PasswordService.hpp"

#include <windows.h>
#include <bcrypt.h>
#include <array>
#include <stdexcept>

namespace printora {
namespace {
constexpr int iterations = 600000;
using Bytes = std::array<unsigned char, 32>;

void check(NTSTATUS status) {
    if (status < 0) throw std::runtime_error("Windows cryptography operation failed.");
}

struct Algorithm {
    BCRYPT_ALG_HANDLE handle = nullptr;
    explicit Algorithm(ULONG flags) {
        check(BCryptOpenAlgorithmProvider(&handle, BCRYPT_SHA256_ALGORITHM, nullptr, flags));
    }
    ~Algorithm() { BCryptCloseAlgorithmProvider(handle, 0); }
};

std::string hex(const unsigned char* bytes, std::size_t size) {
    constexpr char digits[] = "0123456789abcdef";
    std::string result;
    for (std::size_t i = 0; i < size; ++i) {
        result += digits[bytes[i] >> 4];
        result += digits[bytes[i] & 15];
    }
    return result;
}

std::string derive(const std::string& password, const std::string& salt, int rounds) {
    std::array<unsigned char,16> rawSalt{};
    const std::string digits = "0123456789abcdef";
    if (salt.size() != rawSalt.size() * 2 || rounds < iterations) {
        throw std::runtime_error("Invalid stored password parameters.");
    }
    for (std::size_t i = 0; i < rawSalt.size(); ++i) {
        auto high = digits.find(salt[i * 2]);
        auto low = digits.find(salt[i * 2 + 1]);
        if (high == std::string::npos || low == std::string::npos) throw std::runtime_error("Invalid stored salt.");
        rawSalt[i] = static_cast<unsigned char>(high * 16 + low);
    }
    Algorithm algorithm(BCRYPT_ALG_HANDLE_HMAC_FLAG);
    Bytes bytes{};
    check(BCryptDeriveKeyPBKDF2(algorithm.handle,
        reinterpret_cast<PUCHAR>(const_cast<char*>(password.data())), static_cast<ULONG>(password.size()),
        rawSalt.data(), static_cast<ULONG>(rawSalt.size()), rounds, bytes.data(), static_cast<ULONG>(bytes.size()), 0));
    return hex(bytes.data(), bytes.size());
}
}

void validatePassword(const std::string& password) {
    if (password.size() > 512 || password.find('\0') != std::string::npos) {
        throw std::invalid_argument("Password must contain 15 to 128 characters.");
    }
    std::array<wchar_t, 512> decoded{};
    const int length = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, password.data(),
                                           static_cast<int>(password.size()), decoded.data(), static_cast<int>(decoded.size()));
    int characters = 0;
    for (int i = 0; i < length; ++i) {
        if (decoded[i] < 0xDC00 || decoded[i] > 0xDFFF) ++characters;
    }
    SecureZeroMemory(decoded.data(), sizeof decoded);
    if (characters < 15 || characters > 128) {
        throw std::invalid_argument("Password must contain 15 to 128 characters.");
    }
}

PasswordDigest hashPassword(const std::string& password) {
    validatePassword(password);
    std::array<unsigned char,16> salt{};
    check(BCryptGenRandom(nullptr, salt.data(), static_cast<ULONG>(salt.size()), BCRYPT_USE_SYSTEM_PREFERRED_RNG));
    auto encoded = hex(salt.data(), salt.size());
    return {derive(password, encoded, iterations), encoded, iterations};
}

bool matchesPassword(const std::string& password, const PasswordDigest& digest) {
    const auto computed = derive(password, digest.salt, digest.iterations);
    if (computed.size() != digest.hash.size()) return false;
    volatile unsigned difference = 0;
    for (std::size_t i = 0; i < computed.size(); ++i) difference |= computed[i] ^ digest.hash[i];
    return difference == 0;
}

std::string newSessionToken() {
    Bytes bytes{};
    check(BCryptGenRandom(nullptr, bytes.data(), static_cast<ULONG>(bytes.size()), BCRYPT_USE_SYSTEM_PREFERRED_RNG));
    return hex(bytes.data(), bytes.size());
}

std::string sessionHash(const std::string& token) {
    Algorithm algorithm(0);
    Bytes bytes{};
    check(BCryptHash(algorithm.handle, nullptr, 0,
        reinterpret_cast<PUCHAR>(const_cast<char*>(token.data())), static_cast<ULONG>(token.size()),
        bytes.data(), static_cast<ULONG>(bytes.size())));
    return hex(bytes.data(), bytes.size());
}
}
