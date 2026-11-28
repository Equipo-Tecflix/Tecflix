#pragma once

#include "users/Interfaces.hpp"

#include <mutex>

namespace tecflix::users {

class NativeFileSystem final : public IFileSystem {
public:
    void createDirectories(const std::filesystem::path& path) override;
    FileHandle open(const std::filesystem::path& path, OpenMode mode) override;
    void close(FileHandle handle) noexcept override;
    std::uint64_t size(FileHandle handle) override;
    std::size_t readAt(FileHandle handle, std::uint64_t offset,
                       std::uint8_t* destination, std::size_t length) override;
    std::size_t append(FileHandle handle, const std::uint8_t* data,
                       std::size_t length) override;
    std::size_t writeAt(FileHandle handle, std::uint64_t offset,
                        const std::uint8_t* data, std::size_t length) override;
    void truncate(FileHandle handle, std::uint64_t length) override;
    void sync(FileHandle handle) override;
    FileHandle lockExclusive(const std::filesystem::path& path) override;
    void atomicReplace(const std::filesystem::path& source,
                       const std::filesystem::path& destination) override;
    void remove(const std::filesystem::path& path) override;
    void syncDirectory(const std::filesystem::path& directory) override;

private:
    std::mutex ioMutex_;
};

class SystemClock final : public IClock {
public:
    std::int64_t unixSeconds() const override;
};

class RandomIdGenerator final : public IIdGenerator {
public:
    UserId generate() override;
};

}  // namespace tecflix::users
