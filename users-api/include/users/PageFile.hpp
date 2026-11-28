#pragma once

#include "users/Interfaces.hpp"

#include <array>
#include <filesystem>
#include <vector>

namespace tecflix::users {

struct BTreeEntry {
    UserId key;
    std::uint64_t offset = 0;
};

struct BTreeNode {
    std::uint64_t pageId = 0;
    bool leaf = true;
    std::vector<BTreeEntry> entries;
    std::vector<std::uint64_t> children;
};

class PageFile {
public:
    static constexpr std::size_t kPageSize = 4096;
    static constexpr std::size_t kMinimumDegree = 63;
    static constexpr std::size_t kMaximumKeys = 2 * kMinimumDegree - 1;

    PageFile(IFileSystem& fileSystem, const std::filesystem::path& path, bool createNew);
    ~PageFile();
    PageFile(const PageFile&) = delete;
    PageFile& operator=(const PageFile&) = delete;

    BTreeNode readNode(std::uint64_t pageId);
    void writeNode(const BTreeNode& node);
    std::uint64_t allocatePage();
    void setRoot(std::uint64_t pageId);
    void setLastSequence(std::uint64_t sequence);
    std::uint64_t rootPage() const noexcept { return rootPage_; }
    std::uint64_t pageCount() const noexcept { return pageCount_; }
    std::uint64_t lastSequence() const noexcept { return lastSequence_; }
    void sync();
    void close();

private:
    void initialize();
    void readHeader();
    void writeHeader();
    std::array<std::uint8_t, kPageSize> readPage(std::uint64_t pageId);
    void writePage(std::uint64_t pageId, std::array<std::uint8_t, kPageSize>& page);

    IFileSystem& fileSystem_;
    std::filesystem::path path_;
    FileHandle handle_ = kInvalidFileHandle;
    std::uint64_t rootPage_ = 0;
    std::uint64_t pageCount_ = 1;
    std::uint64_t lastSequence_ = 0;
};

}  // namespace tecflix::users
