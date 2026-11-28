#include "users/Config.hpp"

#include <cstdlib>
#include <limits>
#include <optional>
#include <stdexcept>
#include <string>

namespace tecflix::users {
namespace {

std::optional<std::string> environment(const char* name) {
#ifdef _WIN32
    char* value = nullptr;
    std::size_t length = 0;
    if (_dupenv_s(&value, &length, name) != 0 || value == nullptr) return std::nullopt;
    std::string result(value);
    std::free(value);
    return result;
#else
    const auto* value = std::getenv(name);
    if (value == nullptr) return std::nullopt;
    return std::string(value);
#endif
}

std::uint64_t unsignedValue(const char* name, std::uint64_t fallback) {
    const auto raw = environment(name);
    if (!raw || raw->empty()) return fallback;
    std::size_t consumed = 0;
    const auto parsed = std::stoull(*raw, &consumed);
    if (consumed != raw->size()) throw std::invalid_argument(std::string("invalid_") + name);
    return parsed;
}

}  // namespace

Config Config::fromEnvironment() {
    Config config;
    const auto port = unsignedValue("TECFLIX_USERS_PORT", config.port);
    if (port == 0 || port > std::numeric_limits<std::uint16_t>::max())
        throw std::invalid_argument("invalid_TECFLIX_USERS_PORT");
    config.port = static_cast<std::uint16_t>(port);
    if (const auto value = environment("TECFLIX_USERS_DATA_DIR"))
        config.dataDirectory = *value;
    config.quotaBytes =
        unsignedValue("TECFLIX_USER_QUOTA_BYTES", config.quotaBytes);
    const auto cache = unsignedValue("TECFLIX_USERS_PAGE_CACHE", config.pageCacheCapacity);
    if (cache == 0 || cache > 100000)
        throw std::invalid_argument("invalid_TECFLIX_USERS_PAGE_CACHE");
    config.pageCacheCapacity = static_cast<std::size_t>(cache);
    if (const auto value = environment("TECFLIX_USERS_FSYNC")) {
        if (*value == "1") config.syncWrites = true;
        else if (*value == "0")
            throw std::invalid_argument(
                "TECFLIX_USERS_FSYNC=0 is test-only; inject syncWrites=false in tests");
        else throw std::invalid_argument("invalid_TECFLIX_USERS_FSYNC");
    }
    if (const auto value = environment("TECFLIX_USERS_CORS_ORIGIN"))
        config.corsOrigin = *value;
    return config;
}

}  // namespace tecflix::users
