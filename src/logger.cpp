#include "logger.h"

#include <cstdarg>
#include <cstdio>
#include <ctime>

namespace lightao {

Logger& Logger::Instance() {
    static Logger instance;
    return instance;
}

Logger::~Logger() {
    Close();
}

void Logger::Open(const std::string& path) {
    Close();
    file_ = std::fopen(path.c_str(), "w");
    if (file_) {
        Info("LightAO logger initialized: %s", path.c_str());
    }
}

void Logger::Close() {
    if (file_) {
        std::fclose(static_cast<FILE*>(file_));
        file_ = nullptr;
    }
}

void Logger::WriteLine(const char* level, const char* msg) {
    if (!file_) {
        return;
    }
    std::time_t now = std::time(nullptr);
    std::tm tmBuf{};
    std::tm* local = std::localtime(&now);
    if (local) {
        tmBuf = *local;
    }
    char timeStr[32];
    std::snprintf(timeStr, sizeof(timeStr), "%02d:%02d:%02d",
                  tmBuf.tm_hour, tmBuf.tm_min, tmBuf.tm_sec);
    auto* fp = static_cast<FILE*>(file_);
    std::fprintf(fp, "[%s] [%s] %s\n", timeStr, level, msg);
    std::fflush(fp);
}

void Logger::Info(const char* fmt, ...) {
    char buf[1024];
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);
    WriteLine("INFO", buf);
}

void Logger::Warn(const char* fmt, ...) {
    char buf[1024];
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);
    WriteLine("WARN", buf);
}

void Logger::Error(const char* fmt, ...) {
    char buf[1024];
    va_list args;
    va_start(args, fmt);
    std::vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);
    WriteLine("ERROR", buf);
}

} // namespace lightao
