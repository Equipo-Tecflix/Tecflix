#pragma once

#include "users/BTreeIndex.hpp"
#include "users/DataLog.hpp"
#include "users/Interfaces.hpp"
#include "users/PageFile.hpp"
#include "users/Types.hpp"
#include "users/UserValidation.hpp"

#include <filesystem>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <shared_mutex>
#include <set>

namespace tecflix::users {

enum class RepositoryStatus {
    Ok,
    NotFound,
    DuplicateEmail,
    Unavailable,
    InternalError
};

template <typename T>
struct RepositoryResult {
    RepositoryStatus status = RepositoryStatus::InternalError;
    std::optional<T> value;
};

class UserRepository {
public:
    UserRepository(IFileSystem& fileSystem, IClock& clock, IIdGenerator& idGenerator,
                   IMetrics& metrics, std::filesystem::path dataDirectory,
                   std::uint64_t quotaBytes, bool syncWrites = true,
                   std::size_t pageCacheCapacity = 256);
    ~UserRepository();
    UserRepository(const UserRepository&) = delete;
    UserRepository& operator=(const UserRepository&) = delete;

    void start();
    RepositoryResult<User> create(const UserInput& input);
    RepositoryResult<User> update(const UserId& id, const UserInput& input);
    RepositoryStatus erase(const UserId& id);
    RepositoryResult<User> findById(const UserId& id);
    RepositoryResult<User> findByEmail(const std::string& normalizedEmail);

    bool ready() const;
    bool degraded() const;
    bool fatal() const;

private:
    struct ReplayState {
        bool seen = false;
        bool live = false;
        User user;
        std::uint64_t offset = 0;
    };

    void recover();
    bool commit(DecodedFrame frame);
    std::optional<User> readCurrent(const UserId& id);
    bool isAvailableForReads() const noexcept;
    void updateGauges();
    void cleanupObjects() noexcept;

    IFileSystem& fileSystem_;
    IClock& clock_;
    IIdGenerator& idGenerator_;
    IMetrics& metrics_;
    std::filesystem::path dataDirectory_;
    std::uint64_t quotaBytes_;
    bool syncWrites_;
    std::size_t pageCacheCapacity_;
    FileHandle processLock_ = kInvalidFileHandle;
    std::unique_ptr<DataLog> dataLog_;
    std::unique_ptr<PageFile> pageFile_;
    std::unique_ptr<BTreeIndex> index_;
    mutable std::shared_mutex mutex_;
    std::map<std::string, UserId> emailIndex_;
    std::set<UserId> knownIds_;
    std::uint64_t nextSequence_ = 1;
    std::uint64_t lastCommittedOffset_ = 0;
    bool ready_ = false;
    bool degraded_ = false;
    bool fatal_ = false;
};

}  // namespace tecflix::users
