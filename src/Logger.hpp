#pragma once
#include <string>
#include <mutex>
#include <sstream>

enum class LogLevel {
    DEBUG,
    INFO,
    WARNING,
    ERROR
};

class Logger {
public:
    static Logger& getInstance();
    
    void log(LogLevel level, const std::string& message);
    void setLogLevel(LogLevel level);

private:
    Logger();
    ~Logger() = default;
    Logger(const Logger&) = delete;
    Logger& operator=(const Logger&) = delete;

    LogLevel currentLevel;
    std::mutex logMutex;

    std::string levelToString(LogLevel level);
    std::string levelToColor(LogLevel level);
    std::string getCurrentTime();
};

#define LOG_DEBUG(msg) { std::ostringstream oss; oss << msg; Logger::getInstance().log(LogLevel::DEBUG, oss.str()); }
#define LOG_INFO(msg)  { std::ostringstream oss; oss << msg; Logger::getInstance().log(LogLevel::INFO,  oss.str()); }
#define LOG_WARN(msg)  { std::ostringstream oss; oss << msg; Logger::getInstance().log(LogLevel::WARNING,  oss.str()); }
#define LOG_ERROR(msg) { std::ostringstream oss; oss << msg; Logger::getInstance().log(LogLevel::ERROR, oss.str()); }
