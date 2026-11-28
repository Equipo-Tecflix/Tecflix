#include "users/DataLog.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <stdexcept>

namespace tecflix::users {
namespace {

constexpr std::array<std::uint8_t, 16> kDataHeader{
    'T', 'F', 'X', 'U', 1, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0};
constexpr std::size_t kFrameHeaderSize = 35;

}  // namespace

DataLog::DataLog(IFileSystem& fileSystem, const std::filesystem::path& path,
                 bool syncWrites, IMetrics* metrics)
    : fileSystem_(fileSystem), path_(path), syncWrites_(syncWrites), metrics_(metrics) {
    handle_ = fileSystem_.open(path_, OpenMode::CreateOrOpen);
    try {
        initializeOrValidate();
    } catch (...) {
        fileSystem_.close(handle_);
        handle_ = kInvalidFileHandle;
        throw;
    }
}

DataLog::~DataLog() {
    if (handle_ != kInvalidFileHandle) fileSystem_.close(handle_);
}

void DataLog::initializeOrValidate() {
    const auto currentSize = fileSystem_.size(handle_);
    if (currentSize == 0) {
        const auto written =
            fileSystem_.append(handle_, kDataHeader.data(), kDataHeader.size());
        if (written != kDataHeader.size()) throw std::runtime_error("short_data_header_write");
        if (syncWrites_) {
            fileSystem_.sync(handle_);
            fileSystem_.syncDirectory(path_.parent_path());
        }
        return;
    }
    if (currentSize < kDataHeader.size()) throw std::runtime_error("invalid_data_header");
    std::array<std::uint8_t, kDataHeader.size()> actual{};
    if (!readExact(0, actual.data(), actual.size()) || actual != kDataHeader)
        throw std::runtime_error("invalid_data_header");
}

bool DataLog::readExact(std::uint64_t offset, std::uint8_t* destination,
                        std::size_t length) const {
    std::size_t total = 0;
    while (total < length) {
        const auto count = fileSystem_.readAt(handle_, offset + total, destination + total,
                                              length - total);
        if (count == 0) return false;
        total += count;
    }
    return true;
}

std::uint64_t DataLog::size() const { return fileSystem_.size(handle_); }

std::vector<std::uint8_t> DataLog::readSome(std::uint64_t offset,
                                            std::size_t maximum) const {
    const auto fileSize = size();
    if (offset >= fileSize || maximum == 0) return {};
    const auto count = static_cast<std::size_t>(
        std::min<std::uint64_t>(maximum, fileSize - offset));
    std::vector<std::uint8_t> bytes(count);
    std::size_t total = 0;
    while (total < count) {
        const auto received =
            fileSystem_.readAt(handle_, offset + total, bytes.data() + total, count - total);
        if (received == 0) {
            bytes.resize(total);
            break;
        }
        total += received;
    }
    return bytes;
}

std::uint64_t DataLog::append(const std::vector<std::uint8_t>& frame) {
    DecodedFrame decoded;
    std::string error;
    if (!FrameCodec::decode(frame, decoded, error))
        throw std::invalid_argument("invalid_frame_for_append:" + error);
    const auto offset = fileSystem_.size(handle_);
    const auto count = fileSystem_.append(handle_, frame.data(), frame.size());
    if (count != frame.size()) throw std::runtime_error("short_frame_write");
    if (syncWrites_) {
        const auto started = std::chrono::steady_clock::now();
        try {
            fileSystem_.sync(handle_);
        } catch (...) {
            if (metrics_) {
                metrics_->observe(
                    "tecflix_users_fsync_duration_seconds",
                    std::chrono::duration<double>(std::chrono::steady_clock::now() - started)
                        .count());
            }
            throw;
        }
        if (metrics_) {
            metrics_->observe(
                "tecflix_users_fsync_duration_seconds",
                std::chrono::duration<double>(std::chrono::steady_clock::now() - started)
                    .count());
        }
    }
    return offset;
}

std::optional<StoredFrame> DataLog::readFrame(std::uint64_t offset) const {
    const auto fileSize = size();
    if (offset >= fileSize || fileSize - offset < kFrameHeaderSize) return std::nullopt;
    std::array<std::uint8_t, kFrameHeaderSize> header{};
    if (!readExact(offset, header.data(), header.size())) return std::nullopt;
    const auto payloadLength = FrameCodec::readPayloadLength(header.data());
    if (payloadLength > FrameCodec::kMaxPayloadLength) return std::nullopt;
    const auto totalLength = kFrameHeaderSize + static_cast<std::uint64_t>(payloadLength) + 4;
    if (totalLength > fileSize - offset) return std::nullopt;
    StoredFrame result;
    result.offset = offset;
    result.bytes.resize(static_cast<std::size_t>(totalLength));
    if (!readExact(offset, result.bytes.data(), result.bytes.size())) return std::nullopt;
    std::string error;
    if (!FrameCodec::decode(result.bytes, result.frame, error)) return std::nullopt;
    return result;
}

void DataLog::truncate(std::uint64_t length) {
    if (length < kHeaderSize) throw std::invalid_argument("cannot truncate_data_header");
    fileSystem_.truncate(handle_, length);
}

void DataLog::sync() { fileSystem_.sync(handle_); }

}  // namespace tecflix::users
