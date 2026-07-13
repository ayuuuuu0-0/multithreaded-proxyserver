#pragma once
#include <string>
#include <unordered_map>
#include <list>
#include <shared_mutex>
#include <chrono>
#include <vector>

struct CacheEntry {
    std::vector<char> data;
    std::chrono::steady_clock::time_point expiresAt;
};

class LRUCache {
public:
    explicit LRUCache(size_t capacity, std::chrono::seconds defaultTtl = std::chrono::seconds(60));
    ~LRUCache() = default;

    LRUCache(const LRUCache&) = delete;
    LRUCache& operator=(const LRUCache&) = delete;

    bool get(const std::string& key, std::vector<char>& value);
    void put(const std::string& key, const std::vector<char>& value);
    void clear();
    size_t size() const;
    size_t getCapacity() const;

private:
    size_t m_capacity;
    std::chrono::seconds m_defaultTtl;

    std::list<std::string> m_lruList;

    using ListIt = std::list<std::string>::iterator;
    std::unordered_map<std::string, std::pair<CacheEntry, ListIt>> m_cacheMap;

    mutable std::shared_mutex m_mutex;
};
