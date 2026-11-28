#pragma once

#include "users/FrameCodec.hpp"
#include "users/Interfaces.hpp"

#include <filesystem>
#include <memory>
#include <optional>

namespace tecflix::users {

struct StoredFrame {
    DecodedFrame frame;
    std::vector<std::uint8_t> bytes;
    std::uint64_t offset = 0;
};

class DataLog {
public:
    DataLog(IFileSystem& fileSystem, const std::filesystem::path& path, bool syncWrites,
            IMetrics* metrics = nullptr);
    ~DataLog();
    DataLog(const DataLog&) = delete;
    DataLog& operator=(const DataLog&) = delete;

    std::uint64_t size() const;
    std::uint64_t append(const std::vector<std::uint8_t>& frame);
    std::vector<std::uint8_t> readSome(std::uint64_t offset, std::size_t maximum) const;
    std::optional<StoredFrame> readFrame(std::uint64_t offset) const;
    void truncate(std::uint64_t length);
    void sync();
    std::uint64_t dataStart() const noexcept { return kHeaderSize; }

private:
    void initializeOrValidate();
    bool readExact(std::uint64_t offset, std::uint8_t* destination,
                   std::size_t length) const;

    IFileSystem& fileSystem_;
    std::filesystem::path path_;
    FileHandle handle_ = kInvalidFileHandle;
    bool syncWrites_;
    IMetrics* metrics_;
    static constexpr std::uint64_t kHeaderSize = 16;
};

}  // namespace tecflix::users
