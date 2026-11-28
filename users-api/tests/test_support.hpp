#pragma once

#include "users/NativeFileSystem.hpp"
#include "users/PrometheusMetrics.hpp"
#include "users/UserRepository.hpp"

#include <atomic>
#include <chrono>
#include <filesystem>
#include <memory>
#include <random>
#include <string>

namespace tecflix::users::test {

class TempDirectory {
public:
    TempDirectory() {
        static std::atomic<unsigned long long> sequence{0};
        path_ = std::filesystem::temp_directory_path() /
                ("tecflix-users-test-" +
                 std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) +
                 "-" + std::to_string(sequence.fetch_add(1)));
        std::filesystem::create_directories(path_);
    }
    ~TempDirectory() {
        std::error_code ignored;
        std::filesystem::remove_all(path_, ignored);
    }
    const std::filesystem::path& path() const { return path_; }

private:
    std::filesystem::path path_;
};

class FixedClock final : public IClock {
public:
    explicit FixedClock(std::int64_t value = 1700000000) : value_(value) {}
    std::int64_t unixSeconds() const override { return value_.load(); }
    void set(std::int64_t value) { value_.store(value); }

private:
    std::atomic<std::int64_t> value_;
};

class SequenceIdGenerator final : public IIdGenerator {
public:
    UserId generate() override {
        UserId id;
        auto value = sequence_.fetch_add(1);
        for (std::size_t i = 0; i < 8; ++i) {
            id.bytes[15 - i] = static_cast<std::uint8_t>(value & 0xff);
            value >>= 8;
        }
        id.bytes[0] = 0x2a;
        return id;
    }

private:
    std::atomic<std::uint64_t> sequence_{1};
};

class FaultInjectingFileSystem final : public IFileSystem {
public:
    void createDirectories(const std::filesystem::path& path) override {
        native_.createDirectories(path);
    }
    FileHandle open(const std::filesystem::path& path, OpenMode mode) override {
        return native_.open(path, mode);
    }
    void close(FileHandle handle) noexcept override { native_.close(handle); }
    std::uint64_t size(FileHandle handle) override { return native_.size(handle); }
    std::size_t readAt(FileHandle handle, std::uint64_t offset, std::uint8_t* destination,
                       std::size_t length) override {
        return native_.readAt(handle, offset, destination, length);
    }
    std::size_t append(FileHandle handle, const std::uint8_t* data,
                       std::size_t length) override {
        if (failAppend.load()) throw std::runtime_error("injected_append_failure");
        return native_.append(handle, data, length);
    }
    std::size_t writeAt(FileHandle handle, std::uint64_t offset, const std::uint8_t* data,
                        std::size_t length) override {
        if (failWriteAt.load()) throw std::runtime_error("injected_page_write_failure");
        return native_.writeAt(handle, offset, data, length);
    }
    void truncate(FileHandle handle, std::uint64_t length) override {
        native_.truncate(handle, length);
    }
    void sync(FileHandle handle) override {
        if (failSync.load()) throw std::runtime_error("injected_sync_failure");
        native_.sync(handle);
    }
    FileHandle lockExclusive(const std::filesystem::path& path) override {
        return native_.lockExclusive(path);
    }
    void atomicReplace(const std::filesystem::path& source,
                       const std::filesystem::path& destination) override {
        native_.atomicReplace(source, destination);
    }
    void remove(const std::filesystem::path& path) override { native_.remove(path); }
    void syncDirectory(const std::filesystem::path& path) override {
        native_.syncDirectory(path);
    }

    std::atomic<bool> failAppend{false};
    std::atomic<bool> failSync{false};
    std::atomic<bool> failWriteAt{false};

private:
    NativeFileSystem native_;
};

inline std::unique_ptr<UserRepository> makeRepository(
    IFileSystem& fileSystem, IClock& clock, IIdGenerator& ids, IMetrics& metrics,
    const std::filesystem::path& directory, bool syncWrites = true) {
    return std::make_unique<UserRepository>(fileSystem, clock, ids, metrics, directory,
                                            2ull * 1024ull * 1024ull * 1024ull,
                                            syncWrites, 256);
}

inline std::vector<std::uint8_t> readFile(NativeFileSystem& fileSystem,
                                          const std::filesystem::path& path) {
    const auto handle = fileSystem.open(path, OpenMode::ReadOnly);
    const auto fileSize = fileSystem.size(handle);
    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(fileSize));
    std::size_t total = 0;
    while (total < bytes.size()) {
        const auto count = fileSystem.readAt(handle, total, bytes.data() + total,
                                             bytes.size() - total);
        if (count == 0) break;
        total += count;
    }
    fileSystem.close(handle);
    bytes.resize(total);
    return bytes;
}

inline void writeFile(NativeFileSystem& fileSystem, const std::filesystem::path& path,
                      const std::vector<std::uint8_t>& bytes) {
    const auto handle = fileSystem.open(path, OpenMode::CreateTruncate);
    if (!bytes.empty()) {
        const auto count = fileSystem.append(handle, bytes.data(), bytes.size());
        if (count != bytes.size()) throw std::runtime_error("test_short_write");
    }
    fileSystem.close(handle);
}

}  // namespace tecflix::users::test
