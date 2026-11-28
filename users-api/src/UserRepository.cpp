#include "users/UserRepository.hpp"

#include "users/FrameCodec.hpp"
#include "users/UserValidation.hpp"

#include <chrono>
#include <iostream>
#include <limits>
#include <stdexcept>

namespace tecflix::users {
namespace {

constexpr std::size_t kFrameHeaderBytes = 35;

struct FrameRead {
    DecodedFrame frame;
    std::vector<std::uint8_t> bytes;
    std::uint64_t offset = 0;
};

std::uint32_t little32(const std::uint8_t* bytes) {
    std::uint32_t value = 0;
    for (unsigned int i = 0; i < 4; ++i)
        value |= static_cast<std::uint32_t>(bytes[i]) << (i * 8);
    return value;
}

}  // namespace

UserRepository::UserRepository(IFileSystem& fileSystem, IClock& clock,
                               IIdGenerator& idGenerator, IMetrics& metrics,
                               std::filesystem::path dataDirectory,
                               std::uint64_t quotaBytes, bool syncWrites,
                               std::size_t pageCacheCapacity)
    : fileSystem_(fileSystem), clock_(clock), idGenerator_(idGenerator), metrics_(metrics),
      dataDirectory_(std::move(dataDirectory)), quotaBytes_(quotaBytes),
      syncWrites_(syncWrites), pageCacheCapacity_(pageCacheCapacity) {}

UserRepository::~UserRepository() { cleanupObjects(); }

void UserRepository::cleanupObjects() noexcept {
    index_.reset();
    if (pageFile_) pageFile_->close();
    pageFile_.reset();
    dataLog_.reset();
    if (processLock_ != kInvalidFileHandle) {
        fileSystem_.close(processLock_);
        processLock_ = kInvalidFileHandle;
    }
}

void UserRepository::start() {
    std::unique_lock<std::shared_mutex> lock(mutex_);
    if (ready_) return;
    fileSystem_.createDirectories(dataDirectory_);
    processLock_ = fileSystem_.lockExclusive(dataDirectory_ / "users.lock");
    dataLog_ = std::make_unique<DataLog>(fileSystem_, dataDirectory_ / "users.dat",
                                         syncWrites_, &metrics_);
    const auto started = std::chrono::steady_clock::now();
    recover();
    const auto duration = std::chrono::duration<double>(
                              std::chrono::steady_clock::now() - started)
                              .count();
    metrics_.observe("tecflix_users_recovery_duration_seconds", duration);
    ready_ = true;
    updateGauges();
}

void UserRepository::recover() {
    std::map<UserId, ReplayState> records;
    std::map<std::string, UserId> emails;
    std::set<UserId> seenIds;
    std::uint64_t cursor = dataLog_->dataStart();
    std::uint64_t expectedSequence = 1;
    bool truncatedTail = false;

    while (cursor < dataLog_->size()) {
        const auto remaining = dataLog_->size() - cursor;
        if (remaining < kFrameHeaderBytes) {
            truncatedTail = true;
            break;
        }
        const auto header = dataLog_->readSome(cursor, kFrameHeaderBytes);
        if (header.size() != kFrameHeaderBytes) {
            truncatedTail = true;
            break;
        }
        const auto payloadLength = FrameCodec::readPayloadLength(header.data());
        if (payloadLength > FrameCodec::kMaxPayloadLength)
            throw std::runtime_error("corrupt_users_data:payload_too_large");
        const auto frameLength =
            kFrameHeaderBytes + static_cast<std::uint64_t>(payloadLength) + 4;
        if (frameLength > remaining) {
            truncatedTail = true;
            break;
        }
        const auto bytes = dataLog_->readSome(cursor, static_cast<std::size_t>(frameLength));
        if (bytes.size() != frameLength) {
            truncatedTail = true;
            break;
        }
        DecodedFrame frame;
        std::string error;
        if (!FrameCodec::decode(bytes, frame, error)) {
            if (error == "invalid_crc" && frameLength == remaining) {
                truncatedTail = true;
                break;
            }
            throw std::runtime_error("corrupt_users_data:" + error);
        }
        if (frame.sequence != expectedSequence)
            throw std::runtime_error("corrupt_users_data:non_contiguous_sequence");
        auto& state = records[frame.id];
        switch (frame.operation) {
            case UserOperation::Create:
                if (state.seen || !frame.user || frame.user->id != frame.id ||
                    frame.user->version != 1 ||
                    !isValidStoredUser(frame.user->email, frame.user->nombre) ||
                    emails.find(frame.user->email) != emails.end())
                    throw std::runtime_error("corrupt_users_data:invalid_create");
                state.seen = true;
                state.live = true;
                state.user = *frame.user;
                state.offset = cursor;
                emails.emplace(state.user.email, frame.id);
                seenIds.insert(frame.id);
                break;
            case UserOperation::Update: {
                if (!state.seen || !state.live || !frame.user ||
                    frame.user->id != frame.id ||
                    state.user.version == std::numeric_limits<std::uint32_t>::max() ||
                    frame.user->version != state.user.version + 1 ||
                    !isValidStoredUser(frame.user->email, frame.user->nombre))
                    throw std::runtime_error("corrupt_users_data:invalid_update");
                const auto duplicate = emails.find(frame.user->email);
                if (duplicate != emails.end() && duplicate->second != frame.id)
                    throw std::runtime_error("corrupt_users_data:duplicate_email");
                emails.erase(state.user.email);
                state.user = *frame.user;
                state.offset = cursor;
                emails[state.user.email] = frame.id;
                break;
            }
            case UserOperation::Delete:
                if (!state.seen || !state.live)
                    throw std::runtime_error("corrupt_users_data:invalid_delete");
                emails.erase(state.user.email);
                state.live = false;
                state.offset = cursor;
                break;
        }
        cursor += frameLength;
        ++expectedSequence;
    }

    if (truncatedTail) {
        dataLog_->truncate(cursor);
        if (syncWrites_) dataLog_->sync();
        metrics_.increment("tecflix_users_recovery_truncations_total");
        std::cerr << "Users API: discarded incomplete or CRC-invalid final frame at offset "
                  << cursor << '\n';
    }
    nextSequence_ = expectedSequence;
    lastCommittedOffset_ = cursor;
    knownIds_ = std::move(seenIds);
    emailIndex_ = std::move(emails);

    const auto temporaryIndex = dataDirectory_ / "users.idx.tmp";
    const auto finalIndex = dataDirectory_ / "users.idx";
    fileSystem_.remove(temporaryIndex);
    {
        PageFile rebuilding(fileSystem_, temporaryIndex, true);
        BTreeIndex tree(rebuilding, metrics_, pageCacheCapacity_, true);
        for (const auto& item : records) {
            if (item.second.live) tree.insertOrAssign(item.first, item.second.offset);
        }
        tree.setLastSequence(expectedSequence - 1);
        if (!tree.validate()) throw std::runtime_error("rebuilt_index_failed_validation");
        rebuilding.sync();
        rebuilding.close();
    }
    fileSystem_.atomicReplace(temporaryIndex, finalIndex);
    pageFile_ = std::make_unique<PageFile>(fileSystem_, finalIndex, false);
    index_ = std::make_unique<BTreeIndex>(*pageFile_, metrics_, pageCacheCapacity_);
    if (!index_->validate()) throw std::runtime_error("persisted_index_failed_validation");
    metrics_.gauge("tecflix_users_data_bytes", static_cast<double>(dataLog_->size()));
}

std::optional<User> UserRepository::readCurrent(const UserId& id) {
    const auto offset = index_->find(id);
    if (!offset) return std::nullopt;
    const auto frame = dataLog_->readFrame(*offset);
    if (!frame || frame->frame.id != id)
        throw std::runtime_error("index_points_to_invalid_data_frame");
    if (frame->frame.operation == UserOperation::Delete) return std::nullopt;
    if (!frame->frame.user) throw std::runtime_error("missing_user_snapshot");
    return frame->frame.user;
}

bool UserRepository::commit(DecodedFrame frame) {
    if (!ready_ || degraded_ || fatal_) return false;
    frame.sequence = nextSequence_;
    const auto bytes = FrameCodec::encode(frame);
    std::uint64_t offset = 0;
    try {
        offset = dataLog_->append(bytes);
    } catch (const std::exception&) {
        try {
            dataLog_->truncate(lastCommittedOffset_);
        } catch (...) {
        }
        degraded_ = true;
        metrics_.increment("tecflix_users_writes_total",
                           {{"op", std::to_string(static_cast<unsigned>(frame.operation))},
                            {"result", "storage_unavailable"}});
        return false;
    }
    if (offset != lastCommittedOffset_) {
        try {
            dataLog_->truncate(lastCommittedOffset_);
        } catch (...) {
        }
        degraded_ = true;
        return false;
    }
    lastCommittedOffset_ += bytes.size();
    try {
        index_->insertOrAssign(frame.id, offset);
        index_->setLastSequence(frame.sequence);
    } catch (...) {
        fatal_ = true;
        metrics_.increment("tecflix_users_writes_total",
                           {{"op", std::to_string(static_cast<unsigned>(frame.operation))},
                            {"result", "fatal_index_failure"}});
        throw;
    }
    ++nextSequence_;
    metrics_.increment("tecflix_users_writes_total",
                       {{"op", std::to_string(static_cast<unsigned>(frame.operation))},
                        {"result", "success"}});
    metrics_.gauge("tecflix_users_data_bytes", static_cast<double>(lastCommittedOffset_));
    return true;
}

RepositoryResult<User> UserRepository::create(const UserInput& input) {
    std::unique_lock<std::shared_mutex> lock(mutex_);
    if (!isAvailableForReads() || degraded_)
        return {RepositoryStatus::Unavailable, std::nullopt};
    if (emailIndex_.find(input.email) != emailIndex_.end())
        return {RepositoryStatus::DuplicateEmail, std::nullopt};
    UserId id;
    bool unique = false;
    for (unsigned int attempt = 0; attempt < 16; ++attempt) {
        id = idGenerator_.generate();
        if (knownIds_.find(id) == knownIds_.end()) {
            unique = true;
            break;
        }
    }
    if (!unique) return {RepositoryStatus::InternalError, std::nullopt};
    const auto now = clock_.unixSeconds();
    User user{id, input.email, input.nombre, quotaBytes_, now, now, 1};
    DecodedFrame frame;
    frame.operation = UserOperation::Create;
    frame.id = id;
    frame.user = user;
    if (!commit(frame)) return {RepositoryStatus::Unavailable, std::nullopt};
    knownIds_.insert(id);
    emailIndex_[user.email] = id;
    updateGauges();
    return {RepositoryStatus::Ok, user};
}

RepositoryResult<User> UserRepository::update(const UserId& id, const UserInput& input) {
    std::unique_lock<std::shared_mutex> lock(mutex_);
    if (!isAvailableForReads() || degraded_)
        return {RepositoryStatus::Unavailable, std::nullopt};
    const auto current = readCurrent(id);
    if (!current) return {RepositoryStatus::NotFound, std::nullopt};
    const auto duplicate = emailIndex_.find(input.email);
    if (duplicate != emailIndex_.end() && duplicate->second != id)
        return {RepositoryStatus::DuplicateEmail, std::nullopt};
    // An identical full-replacement PUT is a no-op so D18 retry semantics and
    // the observable HTTP representation remain idempotent.
    if (current->email == input.email && current->nombre == input.nombre)
        return {RepositoryStatus::Ok, *current};
    if (current->version == std::numeric_limits<std::uint32_t>::max())
        return {RepositoryStatus::InternalError, std::nullopt};
    User updated = *current;
    updated.email = input.email;
    updated.nombre = input.nombre;
    ++updated.version;
    updated.actualizadoEn = clock_.unixSeconds();
    DecodedFrame frame;
    frame.operation = UserOperation::Update;
    frame.id = id;
    frame.user = updated;
    if (!commit(frame)) return {RepositoryStatus::Unavailable, std::nullopt};
    emailIndex_.erase(current->email);
    emailIndex_[updated.email] = id;
    return {RepositoryStatus::Ok, updated};
}

RepositoryStatus UserRepository::erase(const UserId& id) {
    std::unique_lock<std::shared_mutex> lock(mutex_);
    if (!isAvailableForReads() || degraded_) return RepositoryStatus::Unavailable;
    const auto current = readCurrent(id);
    if (!current) return RepositoryStatus::NotFound;
    DecodedFrame frame;
    frame.operation = UserOperation::Delete;
    frame.id = id;
    frame.deletedAt = clock_.unixSeconds();
    if (!commit(frame)) return RepositoryStatus::Unavailable;
    emailIndex_.erase(current->email);
    updateGauges();
    return RepositoryStatus::Ok;
}

RepositoryResult<User> UserRepository::findById(const UserId& id) {
    std::shared_lock<std::shared_mutex> lock(mutex_);
    if (!isAvailableForReads()) return {RepositoryStatus::Unavailable, std::nullopt};
    try {
        const auto user = readCurrent(id);
        return user ? RepositoryResult<User>{RepositoryStatus::Ok, user}
                    : RepositoryResult<User>{RepositoryStatus::NotFound, std::nullopt};
    } catch (...) {
        return {RepositoryStatus::Unavailable, std::nullopt};
    }
}

RepositoryResult<User> UserRepository::findByEmail(const std::string& normalizedEmail) {
    std::shared_lock<std::shared_mutex> lock(mutex_);
    if (!isAvailableForReads()) return {RepositoryStatus::Unavailable, std::nullopt};
    const auto found = emailIndex_.find(normalizedEmail);
    if (found == emailIndex_.end()) return {RepositoryStatus::NotFound, std::nullopt};
    try {
        const auto user = readCurrent(found->second);
        return user ? RepositoryResult<User>{RepositoryStatus::Ok, user}
                    : RepositoryResult<User>{RepositoryStatus::NotFound, std::nullopt};
    } catch (...) {
        return {RepositoryStatus::Unavailable, std::nullopt};
    }
}

bool UserRepository::ready() const {
    std::shared_lock<std::shared_mutex> lock(mutex_);
    return ready_ && !degraded_ && !fatal_;
}

bool UserRepository::degraded() const {
    std::shared_lock<std::shared_mutex> lock(mutex_);
    return degraded_;
}

bool UserRepository::fatal() const {
    std::shared_lock<std::shared_mutex> lock(mutex_);
    return fatal_;
}

bool UserRepository::isAvailableForReads() const noexcept {
    return ready_ && !fatal_;
}

void UserRepository::updateGauges() {
    metrics_.gauge("tecflix_users_total", static_cast<double>(emailIndex_.size()));
}

}  // namespace tecflix::users
