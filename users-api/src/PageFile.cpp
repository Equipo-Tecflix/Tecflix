#include "users/PageFile.hpp"

#include "users/FrameCodec.hpp"

#include <algorithm>
#include <array>
#include <limits>
#include <stdexcept>

namespace tecflix::users {
namespace {

constexpr std::size_t kNodeHeaderSize = 32;
constexpr std::size_t kKeysOffset = kNodeHeaderSize;
constexpr std::size_t kOffsetsOffset = kKeysOffset + PageFile::kMaximumKeys * 16;
constexpr std::size_t kChildrenOffset = kOffsetsOffset + PageFile::kMaximumKeys * 8;
constexpr std::size_t kHeaderCrcOffset = 36;
constexpr std::size_t kNodeCrcOffset = 12;

void put32(std::uint8_t* bytes, std::uint32_t value) {
    for (unsigned int i = 0; i < 4; ++i)
        bytes[i] = static_cast<std::uint8_t>(value >> (i * 8));
}

void put64(std::uint8_t* bytes, std::uint64_t value) {
    for (unsigned int i = 0; i < 8; ++i)
        bytes[i] = static_cast<std::uint8_t>(value >> (i * 8));
}

std::uint32_t get32(const std::uint8_t* bytes) {
    std::uint32_t result = 0;
    for (unsigned int i = 0; i < 4; ++i)
        result |= static_cast<std::uint32_t>(bytes[i]) << (i * 8);
    return result;
}

std::uint64_t get64(const std::uint8_t* bytes) {
    std::uint64_t result = 0;
    for (unsigned int i = 0; i < 8; ++i)
        result |= static_cast<std::uint64_t>(bytes[i]) << (i * 8);
    return result;
}

std::uint16_t get16(const std::uint8_t* bytes) {
    return static_cast<std::uint16_t>(bytes[0]) |
           static_cast<std::uint16_t>(static_cast<std::uint16_t>(bytes[1]) << 8);
}

void setCrc(std::array<std::uint8_t, PageFile::kPageSize>& page, std::size_t offset) {
    std::fill_n(page.begin() + static_cast<std::ptrdiff_t>(offset), std::size_t{4},
                std::uint8_t{0});
    put32(page.data() + offset, FrameCodec::crc32(page.data(), page.size()));
}

bool hasValidCrc(std::array<std::uint8_t, PageFile::kPageSize> page,
                 std::size_t offset) {
    const auto stored = get32(page.data() + offset);
    put32(page.data() + offset, 0);
    return stored == FrameCodec::crc32(page.data(), page.size());
}

}  // namespace

PageFile::PageFile(IFileSystem& fileSystem, const std::filesystem::path& path,
                   bool createNew)
    : fileSystem_(fileSystem), path_(path) {
    handle_ = fileSystem_.open(path_, createNew ? OpenMode::CreateTruncate
                                               : OpenMode::ReadWrite);
    try {
        if (createNew) {
            initialize();
        } else {
            readHeader();
        }
    } catch (...) {
        fileSystem_.close(handle_);
        handle_ = kInvalidFileHandle;
        throw;
    }
}

PageFile::~PageFile() { close(); }

void PageFile::initialize() {
    rootPage_ = 0;
    pageCount_ = 1;
    lastSequence_ = 0;
    writeHeader();
}

void PageFile::readHeader() {
    const auto page = readPage(0);
    if (page[0] != 'T' || page[1] != 'F' || page[2] != 'X' || page[3] != 'I' ||
        get32(page.data() + 4) != 1 ||
        get32(page.data() + 8) != PageFile::kPageSize ||
        !hasValidCrc(page, kHeaderCrcOffset))
        throw std::runtime_error("invalid_index_header");
    rootPage_ = get64(page.data() + 12);
    pageCount_ = get64(page.data() + 20);
    lastSequence_ = get64(page.data() + 28);
    if (pageCount_ < 2 || rootPage_ == 0 || rootPage_ >= pageCount_ ||
        fileSystem_.size(handle_) != pageCount_ * kPageSize)
        throw std::runtime_error("invalid_index_page_count");
}

std::array<std::uint8_t, PageFile::kPageSize> PageFile::readPage(std::uint64_t pageId) {
    if (handle_ == kInvalidFileHandle) throw std::runtime_error("index_file_closed");
    if (pageId > (std::numeric_limits<std::uint64_t>::max() / kPageSize))
        throw std::runtime_error("invalid_page_id");
    std::array<std::uint8_t, kPageSize> page{};
    const auto offset = pageId * kPageSize;
    std::size_t total = 0;
    while (total < page.size()) {
        const auto count =
            fileSystem_.readAt(handle_, offset + total, page.data() + total, page.size() - total);
        if (count == 0) throw std::runtime_error("truncated_index_page");
        total += count;
    }
    return page;
}

void PageFile::writePage(std::uint64_t pageId,
                         std::array<std::uint8_t, kPageSize>& page) {
    if (handle_ == kInvalidFileHandle) throw std::runtime_error("index_file_closed");
    const auto count = fileSystem_.writeAt(handle_, pageId * kPageSize, page.data(), page.size());
    if (count != page.size()) throw std::runtime_error("short_index_page_write");
}

void PageFile::writeHeader() {
    std::array<std::uint8_t, kPageSize> page{};
    page[0] = 'T';
    page[1] = 'F';
    page[2] = 'X';
    page[3] = 'I';
    put32(page.data() + 4, 1);
    put32(page.data() + 8, static_cast<std::uint32_t>(kPageSize));
    put64(page.data() + 12, rootPage_);
    put64(page.data() + 20, pageCount_);
    put64(page.data() + 28, lastSequence_);
    setCrc(page, kHeaderCrcOffset);
    writePage(0, page);
}

BTreeNode PageFile::readNode(std::uint64_t pageId) {
    if (pageId == 0 || pageId >= pageCount_) throw std::runtime_error("invalid_page_reference");
    const auto page = readPage(pageId);
    if (page[0] != 1 || page[1] > 1 || get16(page.data() + 2) > kMaximumKeys ||
        get64(page.data() + 4) != pageId || !hasValidCrc(page, kNodeCrcOffset))
        throw std::runtime_error("invalid_index_node");

    BTreeNode node;
    node.pageId = pageId;
    node.leaf = page[1] != 0;
    const auto count = get16(page.data() + 2);
    node.entries.reserve(count);
    for (std::size_t i = 0; i < count; ++i) {
        BTreeEntry entry;
        const auto keyOffset = kKeysOffset + i * 16;
        std::copy_n(page.begin() + static_cast<std::ptrdiff_t>(keyOffset), 16,
                    entry.key.bytes.begin());
        entry.offset = get64(page.data() + kOffsetsOffset + i * 8);
        node.entries.push_back(entry);
    }
    if (!node.leaf) {
        node.children.reserve(static_cast<std::size_t>(count) + 1);
        for (std::size_t i = 0; i <= count; ++i)
            node.children.push_back(get64(page.data() + kChildrenOffset + i * 8));
    }
    return node;
}

void PageFile::writeNode(const BTreeNode& node) {
    if (node.pageId == 0 || node.pageId >= pageCount_ ||
        node.entries.size() > kMaximumKeys ||
        (!node.leaf && node.children.size() != node.entries.size() + 1) ||
        (node.leaf && !node.children.empty()))
        throw std::invalid_argument("invalid_btree_node");
    std::array<std::uint8_t, kPageSize> page{};
    page[0] = 1;
    page[1] = node.leaf ? 1 : 0;
    page[2] = static_cast<std::uint8_t>(node.entries.size());
    page[3] = static_cast<std::uint8_t>(node.entries.size() >> 8);
    put64(page.data() + 4, node.pageId);
    for (std::size_t i = 0; i < node.entries.size(); ++i) {
        std::copy(node.entries[i].key.bytes.begin(), node.entries[i].key.bytes.end(),
                  page.begin() + static_cast<std::ptrdiff_t>(kKeysOffset + i * 16));
        put64(page.data() + kOffsetsOffset + i * 8, node.entries[i].offset);
    }
    for (std::size_t i = 0; i < node.children.size(); ++i)
        put64(page.data() + kChildrenOffset + i * 8, node.children[i]);
    setCrc(page, kNodeCrcOffset);
    writePage(node.pageId, page);
}

std::uint64_t PageFile::allocatePage() {
    const auto result = pageCount_++;
    writeHeader();
    return result;
}

void PageFile::setRoot(std::uint64_t pageId) {
    if (pageId == 0 || pageId >= pageCount_) throw std::invalid_argument("invalid_root_page");
    rootPage_ = pageId;
    writeHeader();
}

void PageFile::setLastSequence(std::uint64_t sequence) {
    lastSequence_ = sequence;
    writeHeader();
}

void PageFile::sync() {
    if (handle_ != kInvalidFileHandle) fileSystem_.sync(handle_);
}

void PageFile::close() {
    if (handle_ != kInvalidFileHandle) {
        fileSystem_.close(handle_);
        handle_ = kInvalidFileHandle;
    }
}

}  // namespace tecflix::users
