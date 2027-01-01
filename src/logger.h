#pragma once

#include <string>

namespace lightao {

class Logger {
public:
    static Logger& Instance();

    void Open(const std::string& path);
    void Close();
    void Info(const char* fmt, ...);
    void Warn(const char* fmt, ...);
    void Error(const char* fmt, ...);

private:
    Logger() = default;
    ~Logger();

    void WriteLine(const char* level, const char* msg);

    void* file_ = nullptr; // FILE*
};

} // namespace lightao
