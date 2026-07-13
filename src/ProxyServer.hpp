#pragma once
#include "Socket.hpp"
#include "ThreadPool.hpp"
#include "LRUCache.hpp"
#include <atomic>
#include <chrono>

class ProxyServer {
public:
    ProxyServer(int port, size_t poolSize, size_t cacheCapacity);
    ~ProxyServer();

    ProxyServer(const ProxyServer&) = delete;
    ProxyServer& operator=(const ProxyServer&) = delete;

    void start();
    void stop();

private:
    void acceptLoop();
    void handleClient(Socket clientSock);
    uint64_t getUptime() const;

    int m_port;
    std::atomic<bool> m_running;
    
    Socket m_listenSock;
    ThreadPool m_threadPool;
    LRUCache m_cache;

    std::chrono::steady_clock::time_point m_startTime;

    // Instrumentation metrics
    std::atomic<uint64_t> m_totalRequests;
    std::atomic<uint64_t> m_cacheHits;
    std::atomic<uint64_t> m_cacheMisses;
    std::atomic<int> m_activeConnections;
};
