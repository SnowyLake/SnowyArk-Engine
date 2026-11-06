#include <Runtime/Core/Log.h>

#include <array>
#include <deque>
#include <initializer_list>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string>
#include <string_view>

#include <spdlog/logger.h>
#include <spdlog/sinks/stdout_color_sinks.h>

#ifdef _WIN32
#include <spdlog/sinks/msvc_sink.h>
#endif

namespace SnowyArk
{

struct Log::History
{
    std::mutex mutex;
    std::deque<LogMessage> messages;
    uint64_t revision = 1;
};

bool Log::CopyHistory(uint64_t& revision, std::vector<LogMessage>& messages)
{
    auto& history = GetHistory();
    const std::lock_guard lock(history.mutex);
    if (revision == history.revision)
    {
        return false;
    }
    messages.assign(history.messages.begin(), history.messages.end());
    revision = history.revision;
    return true;
}

void Log::ClearHistory()
{
    auto& history = GetHistory();
    const std::lock_guard lock(history.mutex);
    history.messages.clear();
    ++history.revision;
}

void Log::Write(const LogLevel level, const std::string_view message)
{
    static const auto loggers = []
    {
        const auto info = std::make_shared<spdlog::logger>("SnowyArk", std::make_shared<spdlog::sinks::stdout_color_sink_mt>());
        const auto diagnostic = std::make_shared<spdlog::logger>("SnowyArk", std::make_shared<spdlog::sinks::stderr_color_sink_mt>());
#ifdef _WIN32
        // Keep debug output available to collectors without an attached debugger.
        const auto debugger = std::make_shared<spdlog::sinks::msvc_sink_mt>(false);
        info->sinks().push_back(debugger);
        diagnostic->sinks().push_back(debugger);
#endif
        for (const auto& logger : { info, diagnostic })
        {
            logger->set_pattern("[%^%l%$] %v");
            logger->flush_on(spdlog::level::info);
        }
        return std::array { info, diagnostic };
    }();

    auto severity = spdlog::level::info;
    switch (level)
    {
    case LogLevel::Info:
        break;
    case LogLevel::Warning:
        severity = spdlog::level::warn;
        break;
    case LogLevel::Error:
        severity = spdlog::level::err;
        break;
    }
    loggers[level == LogLevel::Info ? 0 : 1]->log(severity, "{}", message);
    auto& history = GetHistory();
    const std::lock_guard lock(history.mutex);
    const auto name = spdlog::level::to_string_view(severity);
    history.messages.push_back({ level, std::format("[{}] {}", std::string_view(name.data(), name.size()), message) });
    if (history.messages.size() > HistoryCapacity)
    {
        history.messages.pop_front();
    }
    ++history.revision;
}

void Log::Info(const std::string_view message)
{
    Write(LogLevel::Info, message);
}

void Log::Warning(const std::string_view message)
{
    Write(LogLevel::Warning, message);
}

void Log::Error(const std::string_view message)
{
    Write(LogLevel::Error, message);
}

void Log::Fatal(const std::string_view message)
{
    Write(LogLevel::Error, message);
    throw std::runtime_error(std::string(message));
}

Log::History& Log::GetHistory()
{
    static History history;
    return history;
}

}
