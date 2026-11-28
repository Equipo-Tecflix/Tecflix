#pragma once

#include "users/Interfaces.hpp"
#include "users/UserRepository.hpp"
#include "users/UserValidation.hpp"

namespace tecflix::users {

enum class ServiceStatus {
    Ok,
    InvalidEmail,
    InvalidName,
    NotFound,
    DuplicateEmail,
    Unavailable,
    InternalError
};

template <typename T>
struct ServiceResult {
    ServiceStatus status = ServiceStatus::InternalError;
    std::optional<T> value;
};

class UserService {
public:
    UserService(UserRepository& repository, IReplicator& replicator)
        : repository_(repository), replicator_(replicator) {}

    ServiceResult<User> create(const UserInput& input);
    ServiceResult<User> update(const UserId& id, const UserInput& input);
    ServiceStatus erase(const UserId& id);
    ServiceResult<User> getById(const UserId& id);
    ServiceResult<User> getByEmail(const std::string& email);

private:
    static ServiceStatus mapRepository(RepositoryStatus status);
    UserRepository& repository_;
    IReplicator& replicator_;  // Reserved for the deferred V2 frame replication.
};

}  // namespace tecflix::users
