#include "users/UserService.hpp"

namespace tecflix::users {

ServiceStatus UserService::mapRepository(RepositoryStatus status) {
    switch (status) {
        case RepositoryStatus::Ok: return ServiceStatus::Ok;
        case RepositoryStatus::NotFound: return ServiceStatus::NotFound;
        case RepositoryStatus::DuplicateEmail: return ServiceStatus::DuplicateEmail;
        case RepositoryStatus::Unavailable: return ServiceStatus::Unavailable;
        case RepositoryStatus::InternalError: return ServiceStatus::InternalError;
    }
    return ServiceStatus::InternalError;
}

ServiceResult<User> UserService::create(const UserInput& input) {
    const auto validation = validateAndNormalize(input);
    if (!validation)
        return {validation.error == ValidationError::InvalidEmail
                    ? ServiceStatus::InvalidEmail
                    : ServiceStatus::InvalidName,
                std::nullopt};
    const auto result = repository_.create(validation.normalized);
    return {mapRepository(result.status), result.value};
}

ServiceResult<User> UserService::update(const UserId& id, const UserInput& input) {
    const auto validation = validateAndNormalize(input);
    if (!validation)
        return {validation.error == ValidationError::InvalidEmail
                    ? ServiceStatus::InvalidEmail
                    : ServiceStatus::InvalidName,
                std::nullopt};
    const auto result = repository_.update(id, validation.normalized);
    return {mapRepository(result.status), result.value};
}

ServiceStatus UserService::erase(const UserId& id) {
    return mapRepository(repository_.erase(id));
}

ServiceResult<User> UserService::getById(const UserId& id) {
    const auto result = repository_.findById(id);
    return {mapRepository(result.status), result.value};
}

ServiceResult<User> UserService::getByEmail(const std::string& email) {
    const auto validation = validateAndNormalize(UserInput{email, "lookup"});
    if (!validation) return {ServiceStatus::InvalidEmail, std::nullopt};
    const auto result = repository_.findByEmail(validation.normalized.email);
    return {mapRepository(result.status), result.value};
}

}  // namespace tecflix::users
