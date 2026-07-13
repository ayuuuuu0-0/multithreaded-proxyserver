#include "Socket.hpp"
#include <sys/types.h>
#include <netdb.h>
#include <cstring>
#include <utility>
#include <stdexcept>

Socket::Socket() : m_fd(-1) {}

Socket::Socket(int fd) : m_fd(fd) {}

Socket::~Socket() {
    close();
}

Socket::Socket(Socket&& other) noexcept : m_fd(other.m_fd) {
    other.m_fd = -1;
}

Socket& Socket::operator=(Socket&& other) noexcept {
    if (this != &other) {
        close();
        m_fd = other.m_fd;
        other.m_fd = -1;
    }
    return *this;
}

bool Socket::isValid() const {
    return m_fd != -1;
}

int Socket::getFd() const {
    return m_fd;
}

void Socket::close() {
    if (isValid()) {
        ::close(m_fd);
        m_fd = -1;
    }
}

int Socket::release() {
    int fd = m_fd;
    m_fd = -1;
    return fd;
}

bool Socket::create() {
    close();
    m_fd = ::socket(AF_INET, SOCK_STREAM, 0);
    return isValid();
}

bool Socket::setReuseAddr(bool enable) {
    if (!isValid()) return false;
    int opt = enable ? 1 : 0;
    return ::setsockopt(m_fd, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt)) == 0;
}

bool Socket::bind(int port) {
    if (!isValid()) return false;
    
    sockaddr_in addr{};
    std::memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = INADDR_ANY;
    addr.sin_port = htons(port);

    return ::bind(m_fd, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) == 0;
}

bool Socket::listen(int backlog) const {
    if (!isValid()) return false;
    return ::listen(m_fd, backlog) == 0;
}

Socket Socket::accept(std::string& clientIp, int& clientPort) const {
    if (!isValid()) return Socket(-1);

    sockaddr_in addr{};
    socklen_t len = sizeof(addr);
    int clientFd = ::accept(m_fd, reinterpret_cast<sockaddr*>(&addr), &len);
    if (clientFd == -1) {
        return Socket(-1);
    }

    char ipBuf[INET_ADDRSTRLEN];
    if (inet_ntop(AF_INET, &addr.sin_addr, ipBuf, sizeof(ipBuf))) {
        clientIp = ipBuf;
    }
    clientPort = ntohs(addr.sin_port);

    return Socket(clientFd);
}

bool Socket::connect(const std::string& host, int port) const {
    if (!isValid()) return false;

    struct addrinfo hints{}, *res = nullptr;
    std::memset(&hints, 0, sizeof(hints));
    hints.ai_family = AF_INET; // IPv4
    hints.ai_socktype = SOCK_STREAM;

    std::string portStr = std::to_string(port);
    if (getaddrinfo(host.c_str(), portStr.c_str(), &hints, &res) != 0) {
        return false;
    }

    int status = ::connect(m_fd, res->ai_addr, res->ai_addrlen);
    freeaddrinfo(res);
    return status == 0;
}

ssize_t Socket::send(const void* buf, size_t len, int flags) const {
    if (!isValid()) return -1;
    return ::send(m_fd, buf, len, flags);
}

ssize_t Socket::recv(void* buf, size_t len, int flags) const {
    if (!isValid()) return -1;
    return ::recv(m_fd, buf, len, flags);
}
