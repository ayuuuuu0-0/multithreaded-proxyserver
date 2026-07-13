#include "ProxyServer.hpp"
#include "Logger.hpp"
#include "HttpParser.hpp"
#include <algorithm>
#include <sstream>
#include <cstring>
#include <sys/select.h>
#include <unistd.h>

// RAII helper to increment/decrement active connection counter
struct ConnectionGuard {
    std::atomic<int>& counter;
    ConnectionGuard(std::atomic<int>& c) : counter(c) { counter++; }
    ~ConnectionGuard() { counter--; }
};

// Helper to extract headers from raw HTTP response byte buffer
static std::string extractHeaders(const std::vector<char>& response) {
    if (response.size() < 4) return "";
    for (size_t i = 0; i <= response.size() - 4; ++i) {
        if (response[i] == '\r' && response[i+1] == '\n' &&
            response[i+2] == '\r' && response[i+3] == '\n') {
            return std::string(response.begin(), response.begin() + i);
        }
    }
    return "";
}

ProxyServer::ProxyServer(int port, size_t poolSize, size_t cacheCapacity)
    : m_port(port),
      m_running(false),
      m_threadPool(poolSize),
      m_cache(cacheCapacity),
      m_totalRequests(0),
      m_cacheHits(0),
      m_cacheMisses(0),
      m_activeConnections(0) {}

ProxyServer::~ProxyServer() {
    stop();
}

void ProxyServer::start() {
    if (m_running) return;

    if (!m_listenSock.create()) {
        LOG_ERROR("Failed to create listening socket.");
        return;
    }

    if (!m_listenSock.setReuseAddr(true)) {
        LOG_WARN("Failed to set SO_REUSEADDR on socket.");
    }

    if (!m_listenSock.bind(m_port)) {
        LOG_ERROR("Failed to bind listening socket to port " << m_port << ". Check if port is already in use.");
        return;
    }

    if (!m_listenSock.listen()) {
        LOG_ERROR("Failed to listen on port " << m_port);
        return;
    }

    m_running = true;
    m_startTime = std::chrono::steady_clock::now();
    LOG_INFO("Proxy server successfully started on port " << m_port);

    acceptLoop();
}

void ProxyServer::stop() {
    if (!m_running) return;
    m_running = false;
    LOG_INFO("Initiating graceful shutdown of Proxy Server...");
    m_listenSock.close(); // Force accept to fail
}

uint64_t ProxyServer::getUptime() const {
    auto now = std::chrono::steady_clock::now();
    return std::chrono::duration_cast<std::chrono::seconds>(now - m_startTime).count();
}

void ProxyServer::acceptLoop() {
    while (m_running) {
        std::string clientIp;
        int clientPort = 0;
        
        Socket clientSock = m_listenSock.accept(clientIp, clientPort);
        if (!clientSock.isValid()) {
            if (m_running) {
                LOG_ERROR("Failed to accept client connection.");
            }
            continue;
        }

        LOG_DEBUG("Accepted connection from " << clientIp << ":" << clientPort);
        
        // Dispatch job to thread pool
        m_threadPool.enqueue([this, sock = std::move(clientSock)]() mutable {
            this->handleClient(std::move(sock));
        });
    }
}

void ProxyServer::handleClient(Socket clientSock) {
    ConnectionGuard guard(m_activeConnections);
    m_totalRequests++;

    // 1. Read the HTTP request line and headers
    std::string rawRequest;
    char buffer[4096];
    size_t totalRead = 0;
    while (rawRequest.find("\r\n\r\n") == std::string::npos && totalRead < 16384) {
        ssize_t bytesRead = clientSock.recv(buffer, sizeof(buffer));
        if (bytesRead <= 0) {
            LOG_DEBUG("Client disconnected early while sending headers.");
            return;
        }
        rawRequest.append(buffer, bytesRead);
        totalRead += bytesRead;
    }

    // 2. Parse request
    HttpRequest req;
    if (!HttpParser::parseRequest(rawRequest, req)) {
        LOG_WARN("Failed to parse request.");
        std::string badRequest = "HTTP/1.1 400 Bad Request\r\n"
                                 "Content-Type: text/plain\r\n"
                                 "Connection: close\r\n\r\n"
                                 "Invalid HTTP Request Format.";
        clientSock.send(badRequest.data(), badRequest.length());
        return;
    }

    LOG_INFO(req.method << " " << req.uri);

    // 3. Intercept Stats Admin request
    if (req.path == "/proxy_stats") {
        std::stringstream body;
        uint64_t total = m_totalRequests.load();
        uint64_t hits = m_cacheHits.load();
        double ratio = (total > 0) ? (static_cast<double>(hits) / total) * 100.0 : 0.0;

        body << "{\n"
             << "  \"uptime_seconds\": " << getUptime() << ",\n"
             << "  \"active_connections\": " << m_activeConnections.load() << ",\n"
             << "  \"total_requests\": " << total << ",\n"
             << "  \"cache_hits\": " << hits << ",\n"
             << "  \"cache_misses\": " << m_cacheMisses.load() << ",\n"
             << "  \"cache_hit_ratio_percent\": " << ratio << ",\n"
             << "  \"cached_items_count\": " << m_cache.size() << ",\n"
             << "  \"cache_capacity\": " << m_cache.getCapacity() << "\n"
             << "}\n";
             
        std::string bodyStr = body.str();
        std::string response = "HTTP/1.1 200 OK\r\n"
                               "Content-Type: application/json\r\n"
                               "Content-Length: " + std::to_string(bodyStr.length()) + "\r\n"
                               "Connection: close\r\n\r\n" + bodyStr;
        clientSock.send(response.data(), response.length());
        LOG_INFO("Served admin stats payload.");
        return;
    }

    // 4. Handle HTTPS CONNECT (Tunneling)
    if (req.isConnect) {
        Socket targetSock;
        if (!targetSock.create() || !targetSock.connect(req.host, req.port)) {
            LOG_ERROR("CONNECT: Failed to connect to target " << req.host << ":" << req.port);
            std::string badGateway = "HTTP/1.1 502 Bad Gateway\r\n"
                                     "Connection: close\r\n\r\n"
                                     "Failed to connect to target server.";
            clientSock.send(badGateway.data(), badGateway.length());
            return;
        }

        // Send 200 Connection Established back to client
        std::string established = "HTTP/1.1 200 Connection Established\r\n\r\n";
        clientSock.send(established.data(), established.length());
        LOG_DEBUG("CONNECT Tunnel established for " << req.host << ":" << req.port);

        // Bidirectional forwarding using non-blocking select
        int clientFd = clientSock.getFd();
        int targetFd = targetSock.getFd();
        int maxFd = std::max(clientFd, targetFd) + 1;
        fd_set readFds;

        while (true) {
            FD_ZERO(&readFds);
            FD_SET(clientFd, &readFds);
            FD_SET(targetFd, &readFds);

            struct timeval timeout{};
            timeout.tv_sec = 60; // 60s idle timeout
            timeout.tv_usec = 0;

            int activity = ::select(maxFd, &readFds, nullptr, nullptr, &timeout);
            if (activity < 0) {
                LOG_ERROR("Tunnel select error: " << strerror(errno));
                break;
            } else if (activity == 0) {
                LOG_DEBUG("CONNECT Tunnel idle timeout for " << req.host);
                break;
            }

            if (FD_ISSET(clientFd, &readFds)) {
                ssize_t bytesRead = clientSock.recv(buffer, sizeof(buffer));
                if (bytesRead <= 0) break;
                ssize_t bytesSent = targetSock.send(buffer, bytesRead);
                if (bytesSent <= 0) break;
            }

            if (FD_ISSET(targetFd, &readFds)) {
                ssize_t bytesRead = targetSock.recv(buffer, sizeof(buffer));
                if (bytesRead <= 0) break;
                ssize_t bytesSent = clientSock.send(buffer, bytesRead);
                if (bytesSent <= 0) break;
            }
        }
        LOG_DEBUG("CONNECT Tunnel closed for " << req.host);
        return;
    }

    // 5. Handle Standard HTTP Request (with Cache support)
    std::string cacheKey = req.host + ":" + std::to_string(req.port) + req.path;
    std::vector<char> cachedResponse;
    if (m_cache.get(cacheKey, cachedResponse)) {
        m_cacheHits++;
        LOG_INFO("Cache HIT: " << cacheKey);
        clientSock.send(cachedResponse.data(), cachedResponse.size());
        return;
    }

    m_cacheMisses++;
    LOG_INFO("Cache MISS: " << cacheKey);

    // Reconnect to destination
    Socket targetSock;
    if (!targetSock.create() || !targetSock.connect(req.host, req.port)) {
        LOG_ERROR("HTTP: Failed to connect to target " << req.host << ":" << req.port);
        std::string badGateway = "HTTP/1.1 502 Bad Gateway\r\n"
                                 "Connection: close\r\n\r\n"
                                 "Failed to connect to target server.";
        clientSock.send(badGateway.data(), badGateway.length());
        return;
    }

    // Rebuild the request headers and get initial body segment
    std::string rebuiltHeaders = HttpParser::rebuildRequest(req);
    std::vector<char> forwardData(rebuiltHeaders.begin(), rebuiltHeaders.end());

    size_t headerEnd = rawRequest.find("\r\n\r\n");
    size_t bodyStart = headerEnd + 4;
    if (bodyStart < rawRequest.size()) {
        forwardData.insert(forwardData.end(), rawRequest.begin() + bodyStart, rawRequest.end());
    }

    // Read remaining body data if Content-Length exists (mainly for POST requests)
    auto clIt = req.headers.find("content-length");
    if (clIt != req.headers.end()) {
        try {
            size_t contentLength = std::stoull(clIt->second);
            size_t bodyBytesReadSoFar = rawRequest.size() - bodyStart;
            while (bodyBytesReadSoFar < contentLength) {
                char bodyBuf[4096];
                ssize_t bytesRecv = clientSock.recv(bodyBuf, std::min(sizeof(bodyBuf), contentLength - bodyBytesReadSoFar));
                if (bytesRecv <= 0) break;
                forwardData.insert(forwardData.end(), bodyBuf, bodyBuf + bytesRecv);
                bodyBytesReadSoFar += bytesRecv;
            }
        } catch (...) {}
    }

    // Forward the request to the destination server
    if (targetSock.send(forwardData.data(), forwardData.size()) <= 0) {
        LOG_ERROR("Failed to send request to target server.");
        return;
    }

    // Read the response from the destination server
    std::vector<char> responseBuffer;
    char tempBuf[8192];
    while (true) {
        ssize_t bytesRead = targetSock.recv(tempBuf, sizeof(tempBuf));
        if (bytesRead < 0) {
            LOG_ERROR("Error reading response from target server: " << strerror(errno));
            break;
        } else if (bytesRead == 0) {
            break; // EOF
        }
        responseBuffer.insert(responseBuffer.end(), tempBuf, tempBuf + bytesRead);
    }

    if (!responseBuffer.empty()) {
        // Send response back to the client
        clientSock.send(responseBuffer.data(), responseBuffer.size());

        // Parse headers to evaluate cacheability
        std::string respHeaders = extractHeaders(responseBuffer);
        if (HttpParser::isCacheable(respHeaders)) {
            LOG_INFO("Caching response for key: " << cacheKey);
            m_cache.put(cacheKey, responseBuffer);
        }
    }
}
