#include "LRUCache.hpp"

LRUCache::LRUCache(size_t capacity, std::chrono::seconds defaultTtl)
    : m_capacity(capacity), m_defaultTtl(defaultTtl) {}

bool LRUCache::get(const std::string& key, std::vector<char>& value) {
    std::unique_lock<std::shared_mutex> lock(m_mutex);

    auto it = m_cacheMap.find(key);
    if (it == m_cacheMap.end()) {
        return false;
    }

    // Check expiration
    if (std::chrono::steady_clock::now() > it->second.first.expiresAt) {
        m_lruList.erase(it->second.second);
        m_cacheMap.erase(it);
        return false;
    }

    // Move to front of LRU list
    m_lruList.erase(it->second.second);
    m_lruList.push_front(key);
    it->second.second = m_lruList.begin();

    value = it->second.first.data;
    return true;
}

void LRUCache::put(const std::string& key, const std::vector<char>& value) {
    std::unique_lock<std::shared_mutex> lock(m_mutex);

    auto it = m_cacheMap.find(key);
    if (it != m_cacheMap.end()) {
        // Update existing entry
        m_lruList.erase(it->second.second);
        m_lruList.push_front(key);
        it->second.second = m_lruList.begin();
        it->second.first.data = value;
        it->second.first.expiresAt = std::chrono::steady_clock::now() + m_defaultTtl;
        return;
    }

    // If cache is full, evict the least recently used (back of list)
    if (m_cacheMap.size() >= m_capacity) {
        if (!m_lruList.empty()) {
            std::string lruKey = m_lruList.back();
            m_lruList.pop_back();
            m_cacheMap.erase(lruKey);
        }
    }

    // Insert new entry
    m_lruList.push_front(key);
    CacheEntry entry{value, std::chrono::steady_clock::now() + m_defaultTtl};
    m_cacheMap[key] = std::make_pair(std::move(entry), m_lruList.begin());
}

void LRUCache::clear() {
    std::unique_lock<std::shared_mutex> lock(m_mutex);
    m_cacheMap.clear();
    m_lruList.clear();
}

size_t LRUCache::size() const {
    std::shared_lock<std::shared_mutex> lock(m_mutex);
    return m_cacheMap.size();
}

size_t LRUCache::getCapacity() const {
    std::shared_lock<std::shared_mutex> lock(m_mutex);
    return m_capacity;
}
