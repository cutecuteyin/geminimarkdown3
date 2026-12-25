#pragma once

#include <chrono>
#include <ctime>
#include <iomanip>
#include <iostream>
#include <mutex>
#include <sstream>
#include <string>

namespace graphboard {

enum class LogLevel { Debug, Info, Warn, Error };

class Logger {
public:
    static Logger& instance() {
        static Logger logger;
        return logger;
    }

    void setMinLevel(LogLevel lvl) {
        std::lock_guard<std::mutex> lock(mutex_);
        minLevel_ = lvl;
    }

    void setQuiet(bool quiet) {
        std::lock_guard<std::mutex> lock(mutex_);
        quiet_ = quiet;
    }

    void log(LogLevel lvl, const std::string& msg) {
        std::lock_guard<std::mutex> lock(mutex_);
        if (quiet_ || static_cast<int>(lvl) < static_cast<int>(minLevel_)) return;
        const auto now = std::chrono::system_clock::now();
        const auto t = std::chrono::system_clock::to_time_t(now);
        std::tm tmBuf{};
#ifdef _WIN32
        localtime_s(&tmBuf, &t);
#else
        localtime_r(&t, &tmBuf);
#endif
        std::ostream& out = (lvl == LogLevel::Error || lvl == LogLevel::Warn) ? std::cerr : std::cout;
        out << "[" << std::put_time(&tmBuf, "%H:%M:%S") << "]"
            << " [" << levelName(lvl) << "] " << msg << "\n";
        out.flush();
    }

    void info(const std::string& msg) { log(LogLevel::Info, msg); }
    void warn(const std::string& msg) { log(LogLevel::Warn, msg); }
    void error(const std::string& msg) { log(LogLevel::Error, msg); }
    void debug(const std::string& msg) { log(LogLevel::Debug, msg); }

private:
    Logger() = default;
    static const char* levelName(LogLevel lvl) {
        switch (lvl) {
            case LogLevel::Debug: return "DEBUG";
            case LogLevel::Info:  return "INFO";
            case LogLevel::Warn:  return "WARN";
            case LogLevel::Error: return "ERROR";
        }
        return "INFO";
    }

    std::mutex mutex_;
    LogLevel minLevel_{LogLevel::Info};
    bool quiet_{false};
};

} // namespace graphboard
