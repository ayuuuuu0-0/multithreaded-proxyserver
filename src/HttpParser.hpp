#pragma once
#include <string>
#include <unordered_map>

struct HttpRequest {
    std::string method;
    std::string uri;       // Original request URI
    std::string path;      // Stripped path (e.g. /index.html)
    std::string version;
    std::string host;
    int port = 80;
    std::unordered_map<std::string, std::string> headers;
    bool isConnect = false;
};

class HttpParser {
public:
    static bool parseRequest(const std::string& rawRequest, HttpRequest& req);
    static std::string rebuildRequest(const HttpRequest& req);
    static bool isCacheable(const std::string& responseHeaders);
};
