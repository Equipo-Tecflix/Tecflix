#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>

namespace tecflix::users {

struct Config {
    std::uint16_t port = 8082;
    std::filesystem::path dataDirectory = "users-data";
    std::uint64_t quotaBytes = 2ull * 1024ull * 1024ull * 1024ull;
    std::size_t pageCacheCapacity = 256;
    bool syncWrites = true;
    std::string corsOrigin = "*";

    static Config fromEnvironment();
};

}  // namespace tecflix::users
