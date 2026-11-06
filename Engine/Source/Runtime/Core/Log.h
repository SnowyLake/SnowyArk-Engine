#pragma once

#include <cstddef>
#include <cstdint>
#include <format>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace SnowyArk
{

enum class LogLevel
{
    Info,
    Warning,
    Error
};

struct LogMessage
{
    LogLevel level;
    std::string text;
};

class Log
{
private:
    struct History;

public:
    static constexpr size_t HistoryCapacity = 1024;

    /// Copies the bounded, thread-safe history only when revision has changed. Initialize the caller's revision to zero.
    static bool CopyHistory(uint64_t& revision, std::vector<LogMessage>& messages);
    static void ClearHistory();

    /// Writes a log line at the given severity.
    static void Write(LogLevel level, std::string_view message);

    /// Writes an informational log line.
    static void Info(std::string_view message);

    /// Formats and writes an informational log line.
    template <typename... Args>
    static void Info(const std::format_string<Args...> fmt, Args&&... args)
    {
        Info(std::format(fmt, std::forward<Args>(args)...));
    }

    /// Writes a warning log line.
    static void Warning(std::string_view message);

    /// Formats and writes a warning log line.
    template <typename... Args>
    static void Warning(const std::format_string<Args...> fmt, Args&&... args)
    {
        Warning(std::format(fmt, std::forward<Args>(args)...));
    }

    /// Writes an error log line.
    static void Error(std::string_view message);

    /// Formats and writes an error log line.
    template <typename... Args>
    static void Error(const std::format_string<Args...> fmt, Args&&... args)
    {
        Error(std::format(fmt, std::forward<Args>(args)...));
    }

    /// Writes a fatal error log line and throws std::runtime_error.
    [[noreturn]] static void Fatal(std::string_view message);

    /// Formats a fatal error log line and throws std::runtime_error.
    template <typename... Args>
    [[noreturn]] static void Fatal(const std::format_string<Args...> fmt, Args&&... args)
    {
        Fatal(std::string_view { std::format(fmt, std::forward<Args>(args)...) });
    }

private:
    static History& GetHistory();
};

}
