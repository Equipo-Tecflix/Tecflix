#include "users/UserValidation.hpp"

#include <algorithm>
#include <cstdint>

namespace tecflix::users {
namespace {

bool normalizeEmail(const std::string& input, std::string& output) {
    if (input.empty() || input.size() > 254) return false;
    const auto at = input.find('@');
    if (at == std::string::npos || at == 0 || at + 1 == input.size() ||
        input.find('@', at + 1) != std::string::npos)
        return false;
    output.clear();
    output.reserve(input.size());
    for (unsigned char ch : input) {
        if (ch <= 0x20 || ch >= 0x7f) return false;
        output.push_back(static_cast<char>(ch >= 'A' && ch <= 'Z' ? ch + ('a' - 'A') : ch));
    }
    return true;
}

bool decodeUtf8(const std::string& text, std::size_t& cursor, std::uint32_t& codepoint) {
    const auto first = static_cast<unsigned char>(text[cursor]);
    std::size_t count = 0;
    if (first <= 0x7f) {
        codepoint = first;
        count = 1;
    } else if (first >= 0xc2 && first <= 0xdf) {
        codepoint = first & 0x1f;
        count = 2;
    } else if (first >= 0xe0 && first <= 0xef) {
        codepoint = first & 0x0f;
        count = 3;
    } else if (first >= 0xf0 && first <= 0xf4) {
        codepoint = first & 0x07;
        count = 4;
    } else {
        return false;
    }
    if (cursor + count > text.size()) return false;
    for (std::size_t i = 1; i < count; ++i) {
        const auto next = static_cast<unsigned char>(text[cursor + i]);
        if ((next & 0xc0) != 0x80) return false;
        codepoint = (codepoint << 6) | (next & 0x3f);
    }
    if ((count == 2 && codepoint < 0x80) ||
        (count == 3 && codepoint < 0x800) ||
        (count == 4 && codepoint < 0x10000) ||
        (codepoint >= 0xd800 && codepoint <= 0xdfff) || codepoint > 0x10ffff)
        return false;
    cursor += count;
    return true;
}

bool normalizeName(const std::string& input, std::string& output) {
    std::size_t first = 0;
    std::size_t last = input.size();
    while (first < last && input[first] == ' ') ++first;
    while (last > first && input[last - 1] == ' ') --last;
    output.assign(input, first, last - first);
    if (output.empty() || output.size() > 100) return false;
    std::size_t cursor = 0;
    while (cursor < output.size()) {
        std::uint32_t codepoint = 0;
        if (!decodeUtf8(output, cursor, codepoint)) return false;
        if (codepoint <= 0x1f || (codepoint >= 0x7f && codepoint <= 0x9f)) return false;
    }
    return true;
}

}  // namespace

ValidationResult validateAndNormalize(const UserInput& input) {
    ValidationResult result;
    if (!normalizeEmail(input.email, result.normalized.email)) {
        result.error = ValidationError::InvalidEmail;
        return result;
    }
    if (!normalizeName(input.nombre, result.normalized.nombre)) {
        result.error = ValidationError::InvalidName;
    }
    return result;
}

bool isValidStoredUser(const std::string& email, const std::string& nombre) {
    UserInput input{email, nombre};
    const auto result = validateAndNormalize(input);
    return result && result.normalized.email == email && result.normalized.nombre == nombre;
}

}  // namespace tecflix::users
