#pragma once
#include <unistd.h>
#include <sys/socket.h>
#include <arpa/inet.h>
#include <string>

class Socket {
public:
    Socket();
    explicit Socket(int fd);
    ~Socket();

    // Sockets are move-only resources
    Socket(const Socket&) = delete;
    Socket& operator=(const Socket&) = delete;

    Socket(Socket&& other) noexcept;
    Socket& operator=(Socket&& other) noexcept;

    bool isValid() const;
    int getFd() const;
    void close();
    int release();

    // Basic socket operations
    bool create();
    bool setReuseAddr(bool enable);
    bool bind(int port);
    bool listen(int backlog = SOMAXCONN) const;
    Socket accept(std::string& clientIp, int& clientPort) const;
    bool connect(const std::string& host, int port) const;
    
    ssize_t send(const void* buf, size_t len, int flags = 0) const;
    ssize_t recv(void* buf, size_t len, int flags = 0) const;

private:
    int m_fd;
};
