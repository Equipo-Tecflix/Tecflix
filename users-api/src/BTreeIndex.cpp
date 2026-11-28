#include "users/BTreeIndex.hpp"

#include <algorithm>
#include <stdexcept>

namespace tecflix::users {

BTreeIndex::BTreeIndex(PageFile& pages, IMetrics& metrics,
                       std::size_t pageCacheCapacity, bool createEmptyRoot)
    : pages_(pages), metrics_(metrics),
      cacheCapacity_(std::max<std::size_t>(1, pageCacheCapacity)) {
    if (createEmptyRoot) {
        const auto root = pages_.allocatePage();
        BTreeNode empty;
        empty.pageId = root;
        empty.leaf = true;
        save(empty);
        pages_.setRoot(root);
    }
}

void BTreeIndex::touch(std::unordered_map<std::uint64_t, CacheEntry>::iterator item) {
    lru_.erase(item->second.position);
    lru_.push_front(item->first);
    item->second.position = lru_.begin();
}

BTreeNode& BTreeIndex::load(std::uint64_t pageId) {
    auto found = cache_.find(pageId);
    if (found != cache_.end()) {
        touch(found);
        return found->second.node;
    }
    auto node = pages_.readNode(pageId);
    metrics_.increment("tecflix_users_btree_page_reads_total");
    lru_.push_front(pageId);
    auto inserted = cache_.emplace(pageId, CacheEntry{std::move(node), lru_.begin()});
    while (cache_.size() > cacheCapacity_) {
        const auto victim = lru_.back();
        lru_.pop_back();
        cache_.erase(victim);
    }
    return inserted.first->second.node;
}

void BTreeIndex::save(const BTreeNode& node) {
    pages_.writeNode(node);
    metrics_.increment("tecflix_users_btree_page_writes_total");
    auto found = cache_.find(node.pageId);
    if (found != cache_.end()) {
        found->second.node = node;
        touch(found);
    } else {
        lru_.push_front(node.pageId);
        cache_.emplace(node.pageId, CacheEntry{node, lru_.begin()});
    }
    while (cache_.size() > cacheCapacity_) {
        const auto victim = lru_.back();
        lru_.pop_back();
        cache_.erase(victim);
    }
}

std::optional<std::pair<std::uint64_t, std::size_t>> BTreeIndex::locate(
    const UserId& key) {
    auto pageId = pages_.rootPage();
    for (;;) {
        const auto node = load(pageId);
        auto position = std::lower_bound(
            node.entries.begin(), node.entries.end(), key,
            [](const BTreeEntry& entry, const UserId& searchKey) {
                return entry.key < searchKey;
            });
        const auto index = static_cast<std::size_t>(position - node.entries.begin());
        if (position != node.entries.end() && position->key == key)
            return std::make_pair(pageId, index);
        if (node.leaf) return std::nullopt;
        if (index >= node.children.size()) throw std::runtime_error("invalid_child_index");
        pageId = node.children[index];
    }
}

std::optional<std::uint64_t> BTreeIndex::find(const UserId& key) {
    std::lock_guard<std::mutex> lock(cacheMutex_);
    const auto location = locate(key);
    if (!location) return std::nullopt;
    const auto node = load(location->first);
    if (location->second >= node.entries.size()) throw std::runtime_error("invalid_entry_index");
    return node.entries[location->second].offset;
}

void BTreeIndex::insertOrAssign(const UserId& key, std::uint64_t offset) {
    std::lock_guard<std::mutex> lock(cacheMutex_);
    const auto location = locate(key);
    if (location) {
        auto node = load(location->first);
        node.entries[location->second].offset = offset;
        save(node);
        return;
    }

    auto root = load(pages_.rootPage());
    if (root.entries.size() == PageFile::kMaximumKeys) {
        BTreeNode newRoot;
        newRoot.pageId = pages_.allocatePage();
        newRoot.leaf = false;
        newRoot.children.push_back(root.pageId);
        save(newRoot);
        pages_.setRoot(newRoot.pageId);
        splitChild(newRoot.pageId, 0);
        insertNonFull(newRoot.pageId, BTreeEntry{key, offset});
        return;
    }
    insertNonFull(root.pageId, BTreeEntry{key, offset});
}

void BTreeIndex::splitChild(std::uint64_t parentPageId, std::size_t childIndex) {
    auto parent = load(parentPageId);
    if (childIndex >= parent.children.size()) throw std::runtime_error("invalid_child_index");
    auto left = load(parent.children[childIndex]);
    if (left.entries.size() != PageFile::kMaximumKeys)
        throw std::logic_error("split_requires_full_child");

    BTreeNode right;
    right.pageId = pages_.allocatePage();
    right.leaf = left.leaf;
    const auto median = left.entries[PageFile::kMinimumDegree - 1];
    right.entries.assign(left.entries.begin() + PageFile::kMinimumDegree,
                         left.entries.end());
    left.entries.resize(PageFile::kMinimumDegree - 1);
    if (!left.leaf) {
        right.children.assign(left.children.begin() + PageFile::kMinimumDegree,
                              left.children.end());
        left.children.resize(PageFile::kMinimumDegree);
    }
    parent.entries.insert(parent.entries.begin() + static_cast<std::ptrdiff_t>(childIndex),
                          median);
    parent.children.insert(
        parent.children.begin() + static_cast<std::ptrdiff_t>(childIndex + 1), right.pageId);
    save(left);
    save(right);
    save(parent);
}

void BTreeIndex::insertNonFull(std::uint64_t pageId, const BTreeEntry& entry) {
    auto node = load(pageId);
    auto position = std::lower_bound(
        node.entries.begin(), node.entries.end(), entry.key,
        [](const BTreeEntry& current, const UserId& searchKey) {
            return current.key < searchKey;
        });
    const auto index = static_cast<std::size_t>(position - node.entries.begin());
    if (node.leaf) {
        node.entries.insert(position, entry);
        save(node);
        return;
    }
    if (index >= node.children.size()) throw std::runtime_error("invalid_child_index");
    const auto childPageId = node.children[index];
    if (load(childPageId).entries.size() == PageFile::kMaximumKeys) {
        splitChild(pageId, index);
        node = load(pageId);
        if (node.entries[index].key < entry.key) {
            insertNonFull(node.children[index + 1], entry);
        } else {
            insertNonFull(node.children[index], entry);
        }
        return;
    }
    insertNonFull(childPageId, entry);
}

void BTreeIndex::setLastSequence(std::uint64_t sequence) {
    std::lock_guard<std::mutex> lock(cacheMutex_);
    pages_.setLastSequence(sequence);
}

bool BTreeIndex::validate() {
    std::lock_guard<std::mutex> lock(cacheMutex_);
    visitedPages_.clear();
    std::optional<std::size_t> leafDepth;
    std::size_t visited = 0;
    try {
        if (!validateNode(pages_.rootPage(), nullptr, nullptr, 0, leafDepth, visited))
            return false;
        return visited == pages_.pageCount() - 1;
    } catch (...) {
        return false;
    }
}

bool BTreeIndex::validateNode(std::uint64_t pageId, const UserId* lower,
                              const UserId* upper, std::size_t depth,
                              std::optional<std::size_t>& leafDepth,
                              std::size_t& visited) {
    if (pageId == 0 || pageId >= pages_.pageCount() ||
        !visitedPages_.insert(pageId).second)
        return false;
    ++visited;
    const auto node = load(pageId);
    if (node.pageId != pageId || node.entries.size() > PageFile::kMaximumKeys)
        return false;
    const bool isRoot = pageId == pages_.rootPage();
    if ((!isRoot && node.entries.size() < PageFile::kMinimumDegree - 1) ||
        (isRoot && node.entries.empty() && !node.leaf))
        return false;
    if (isRoot && !node.entries.empty() && node.entries.size() > PageFile::kMaximumKeys)
        return false;
    for (std::size_t i = 0; i < node.entries.size(); ++i) {
        if (i > 0 && !(node.entries[i - 1].key < node.entries[i].key)) return false;
        if (lower && !( *lower < node.entries[i].key)) return false;
        if (upper && !(node.entries[i].key < *upper)) return false;
    }
    if (node.leaf) {
        if (!node.children.empty()) return false;
        if (!leafDepth) leafDepth = depth;
        return *leafDepth == depth;
    }
    if (node.children.size() != node.entries.size() + 1) return false;
    for (std::size_t i = 0; i < node.children.size(); ++i) {
        const UserId* childLower = i == 0 ? lower : &node.entries[i - 1].key;
        const UserId* childUpper = i == node.entries.size() ? upper : &node.entries[i].key;
        if (!validateNode(node.children[i], childLower, childUpper, depth + 1,
                          leafDepth, visited))
            return false;
    }
    return true;
}

}  // namespace tecflix::users
