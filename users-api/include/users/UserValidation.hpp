#pragma once

#include <string>

namespace tecflix::users {

struct UserInput {
    std::string email;
    std::string nombre;
};

enum class ValidationError {
    None,
    InvalidEmail,
    InvalidName
};

struct ValidationResult {
    ValidationError error = ValidationError::None;
    UserInput normalized;
    explicit operator bool() const noexcept { return error == ValidationError::None; }
};

ValidationResult validateAndNormalize(const UserInput& input);
bool isValidStoredUser(const std::string& email, const std::string& nombre);

}  // namespace tecflix::users
