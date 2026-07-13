#include "HttpParser.hpp"
#include <sstream>
#include <algorithm>
#include <cctype>

static std::string trim(const std::string& str) {
    size_t first = str.find_first_not_of(" \t\r\n");
    if (first == std::string::npos) return "";
    size_t last = str.find_last_not_of(" \t\r\n");
    return str.substr(first, (last - first + 1));
}

bool HttpParser::parseRequest(const std::string& rawRequest, HttpRequest& req) {
    std::istringstream stream(rawRequest);
    std::string requestLine;
    if (!std::getline(stream, requestLine)) {
        return false;
    }
    
    std::istringstream reqLineStream(requestLine);
    if (!(reqLineStream >> req.method >> req.uri >> req.version)) {
        return false;
    }

    req.isConnect = (req.method == "CONNECT");

    std::string line;
    while (std::getline(stream, line) && line != "\r" && !line.empty()) {
        size_t colon = line.find(':');
        if (colon != std::string::npos) {
            std::string key = trim(line.substr(0, colon));
            std::string value = trim(line.substr(colon + 1));
            
            // Lowercase the header key
            std::transform(key.begin(), key.end(), key.begin(), [](unsigned char c){ 
                return std::tolower(c); 
            });
            req.headers[key] = value;
        }
    }

    // Determine Host and Port
    if (req.isConnect) {
        size_t colon = req.uri.find(':');
        if (colon != std::string::npos) {
            req.host = req.uri.substr(0, colon);
            try {
                req.port = std::stoi(req.uri.substr(colon + 1));
            } catch (...) {
                req.port = 443;
            }
        } else {
            req.host = req.uri;
            req.port = 443;
        }
        req.path = req.uri;
    } else {
        std::string uri = req.uri;
        if (uri.rfind("http://", 0) == 0) {
            std::string hostPart = uri.substr(7); // strip http://
            size_t slash = hostPart.find('/');
            std::string hostAndPort = (slash == std::string::npos) ? hostPart : hostPart.substr(0, slash);
            req.path = (slash == std::string::npos) ? "/" : hostPart.substr(slash);
            
            size_t colon = hostAndPort.find(':');
            if (colon != std::string::npos) {
                req.host = hostAndPort.substr(0, colon);
                try {
                    req.port = std::stoi(hostAndPort.substr(colon + 1));
                } catch (...) {
                    req.port = 80;
                }
            } else {
                req.host = hostAndPort;
                req.port = 80;
            }
        } else {
            req.path = uri;
            auto it = req.headers.find("host");
            if (it != req.headers.end()) {
                std::string hostHeader = it->second;
                size_t colon = hostHeader.find(':');
                if (colon != std::string::npos) {
                    req.host = hostHeader.substr(0, colon);
                    try {
                        req.port = std::stoi(hostHeader.substr(colon + 1));
                    } catch (...) {
                        req.port = 80;
                    }
                } else {
                    req.host = hostHeader;
                    req.port = 80;
                }
            }
        }
    }

    return !req.host.empty();
}

std::string HttpParser::rebuildRequest(const HttpRequest& req) {
    std::stringstream ss;
    ss << req.method << " " << req.path << " " << req.version << "\r\n";
    
    for (auto const& [key, val] : req.headers) {
        // Discard any connection and proxy-connection headers from the client
        if (key == "connection" || key == "proxy-connection") {
            continue;
        }
        ss << key << ": " << val << "\r\n";
    }
    
    // Always force connection close to prevent target from holding socket open
    ss << "connection: close\r\n";
    ss << "\r\n";
    return ss.str();
}

bool HttpParser::isCacheable(const std::string& responseHeaders) {
    if (responseHeaders.find("200 OK") == std::string::npos) {
        return false;
    }
    
    std::string headersLower = responseHeaders;
    std::transform(headersLower.begin(), headersLower.end(), headersLower.begin(), [](unsigned char c) {
        return std::tolower(c);
    });
    
    if (headersLower.find("cache-control") != std::string::npos) {
        if (headersLower.find("no-store") != std::string::npos ||
            headersLower.find("no-cache") != std::string::npos ||
            headersLower.find("private") != std::string::npos) {
            return false;
        }
    }
    
    if (headersLower.find("pragma: no-cache") != std::string::npos) {
        return false;
    }
    
    return true;
}
