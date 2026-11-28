#pragma once

#include "users/Interfaces.hpp"
#include "users/PageFile.hpp"

#include <list>
#include <memory>
#include <mutex>
#include <optional>
#include <unordered_map>
#include <unordered_set>

namespace tecflix::users {

class BTreeIndex {
public:
    BTreeIndex(PageFile& pages, IMetrics& metrics, std::size_t pageCacheCapacity = 256,
               bool createEmptyRoot = false);

    std::optional<std::uint64_t> find(const UserId& key);
    void insertOrAssign(const UserId& key, std::uint64_t offset);
    void setLastSequence(std::uint64_t sequence);
    bool validate();

private:
    struct CacheEntry {
        BTreeNode node;
        std::list<std::uint64_t>::iterator position;
    };

    BTreeNode& load(std::uint64_t pageId);
    void save(const BTreeNode& node);
    void touch(std::unordered_map<std::uint64_t, CacheEntry>::iterator item);
    std::optional<std::pair<std::uint64_t, std::size_t>> locate(const UserId& key);
    void splitChild(std::uint64_t parentPageId, std::size_t childIndex);
    void insertNonFull(std::uint64_t pageId, const BTreeEntry& entry);
    bool validateNode(std::uint64_t pageId, const UserId* lower, const UserId* upper,
                      std::size_t depth, std::optional<std::size_t>& leafDepth,
                      std::size_t& visited);

    PageFile& pages_;
    IMetrics& metrics_;
    std::size_t cacheCapacity_;
    // Lock order is UserRepository::mutex_ -> this mutex -> PageFile/IFileSystem.
    // BTreeIndex never calls back into UserRepository, so readers may retain the
    // repository shared lock while this mutex serializes LRU/cache mutations.
    std::mutex cacheMutex_;
    std::list<std::uint64_t> lru_;
    std::unordered_map<std::uint64_t, CacheEntry> cache_;
    std::unordered_set<std::uint64_t> visitedPages_;
};

}  // namespace tecflix::users
