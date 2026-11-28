#include "users/Types.hpp"

namespace tecflix::users {
namespace {

char hexDigit(std::uint8_t value) {
    return "0123456789abcdef"[value & 0x0f];
}

int fromHex(char value) {
    if (value >= '0' && value <= '9') return value - '0';
    if (value >= 'a' && value <= 'f') return value - 'a' + 10;
    return -1;
}

}  // namespace

std::string UserId::toString() const {
    std::string result = "u_";
    result.reserve(34);
    for (const auto byte : bytes) {
        result.push_back(hexDigit(static_cast<std::uint8_t>(byte >> 4)));
        result.push_back(hexDigit(byte));
    }
    return result;
}

bool UserId::parse(const std::string& text, UserId& result) {
    if (text.size() != 34 || text.compare(0, 2, "u_") != 0) return false;
    UserId parsed;
    for (std::size_t i = 0; i < parsed.bytes.size(); ++i) {
        const int high = fromHex(text[2 + i * 2]);
        const int low = fromHex(text[3 + i * 2]);
        if (high < 0 || low < 0) return false;
        parsed.bytes[i] = static_cast<std::uint8_t>((high << 4) | low);
    }
    result = parsed;
    return true;
}

}  // namespace tecflix::users
