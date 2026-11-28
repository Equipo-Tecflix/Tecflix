#pragma once

#include <array>
#include <cstdint>
#include <string>

namespace tecflix::users {

struct UserId {
    std::array<std::uint8_t, 16> bytes{};

    std::string toString() const;
    static bool parse(const std::string& text, UserId& result);

    friend bool operator==(const UserId& lhs, const UserId& rhs) noexcept {
        return lhs.bytes == rhs.bytes;
    }
    friend bool operator!=(const UserId& lhs, const UserId& rhs) noexcept {
        return !(lhs == rhs);
    }
    friend bool operator<(const UserId& lhs, const UserId& rhs) noexcept {
        return lhs.bytes < rhs.bytes;
    }
};

struct User {
    UserId id;
    std::string email;
    std::string nombre;
    std::uint64_t cuotaBytes = 0;
    std::int64_t fechaRegistro = 0;
    std::int64_t actualizadoEn = 0;
    std::uint32_t version = 1;
};

enum class UserOperation : std::uint8_t {
    Create = 1,
    Update = 2,
    Delete = 3
};

}  // namespace tecflix::users
