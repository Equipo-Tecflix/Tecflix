#pragma once

#include "users/Types.hpp"

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <map>
#include <string>
#include <vector>

namespace tecflix::users {

using FileHandle = std::intptr_t;
constexpr FileHandle kInvalidFileHandle = static_cast<FileHandle>(-1);

enum class OpenMode { ReadOnly, ReadWrite, CreateOrOpen, CreateTruncate };

class IFileSystem {
public:
    virtual ~IFileSystem() = default;
    virtual void createDirectories(const std::filesystem::path& path) = 0;
    virtual FileHandle open(const std::filesystem::path& path, OpenMode mode) = 0;
    virtual void close(FileHandle handle) noexcept = 0;
    virtual std::uint64_t size(FileHandle handle) = 0;
    virtual std::size_t readAt(FileHandle handle, std::uint64_t offset,
                               std::uint8_t* destination, std::size_t length) = 0;
    virtual std::size_t append(FileHandle handle, const std::uint8_t* data,
                               std::size_t length) = 0;
    virtual std::size_t writeAt(FileHandle handle, std::uint64_t offset,
                                const std::uint8_t* data, std::size_t length) = 0;
    virtual void truncate(FileHandle handle, std::uint64_t length) = 0;
    virtual void sync(FileHandle handle) = 0;
    virtual FileHandle lockExclusive(const std::filesystem::path& path) = 0;
    virtual void atomicReplace(const std::filesystem::path& source,
                               const std::filesystem::path& destination) = 0;
    virtual void remove(const std::filesystem::path& path) = 0;
    virtual void syncDirectory(const std::filesystem::path& directory) = 0;
};

class IClock {
public:
    virtual ~IClock() = default;
    virtual std::int64_t unixSeconds() const = 0;
};

class IIdGenerator {
public:
    virtual ~IIdGenerator() = default;
    virtual UserId generate() = 0;
};

using MetricLabels = std::map<std::string, std::string>;

class IMetrics {
public:
    virtual ~IMetrics() = default;
    virtual void increment(const std::string& name, const MetricLabels& labels = {},
                           double amount = 1.0) = 0;
    virtual void gauge(const std::string& name, double value,
                       const MetricLabels& labels = {}) = 0;
    virtual void observe(const std::string& name, double value,
                        const MetricLabels& labels = {}) = 0;
    virtual std::string renderPrometheus() const = 0;
};

class IReplicator {
public:
    virtual ~IReplicator() = default;
    virtual bool replicateFrame(const std::vector<std::uint8_t>& frame) = 0;
};

class NullReplicator final : public IReplicator {
public:
    bool replicateFrame(const std::vector<std::uint8_t>&) override { return true; }
};

}  // namespace tecflix::users
