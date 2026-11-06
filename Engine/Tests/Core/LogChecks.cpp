#include <cstdint>
#include <format>
#include <stdexcept>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include <TestRunner.h>

#include <Runtime/Core/Log.h>

namespace SnowyArk
{

void TestRunner::RunLogChecks()
{
    Log::ClearHistory();
    Log::Info("plain {braces}");
    Log::Info("formatted {} {:.2f}", "info", 1.25);
    Log::Write(LogLevel::Info, "direct info");
    Log::Warning("formatted {}", "warning");
    Log::Write(LogLevel::Warning, "direct warning");
    Log::Error("formatted {}", "error");
    Log::Write(LogLevel::Error, "direct error");

    bool fatalThrew = false;
    try
    {
        Log::Fatal("fatal {}", 42);
    }
    catch (const std::runtime_error& exception)
    {
        fatalThrew = true;
        Require(std::string_view(exception.what()) == "fatal 42", "Fatal preserves the formatted exception message");
    }
    Require(fatalThrew, "Fatal throws a runtime error");
    uint64_t revision = 0;
    std::vector<LogMessage> messages;
    Require(Log::CopyHistory(revision, messages) && messages.size() == 8, "History captures every severity including Fatal");
    Require(messages.front().text == "[info] plain {braces}" && messages.back().level == LogLevel::Error && messages.back().text == "[error] fatal 42",
            "History owns formatted messages in capture order");
}

void TestRunner::RunLogHistoryChecks()
{
    Log::ClearHistory();
    uint64_t revision = 0;
    std::vector<LogMessage> messages;
    Require(Log::CopyHistory(revision, messages) && messages.empty(), "An initial history snapshot can be empty");
    Require(!Log::CopyHistory(revision, messages), "Unchanged history does not rebuild the reader's snapshot");
    for (size_t index = 0; index <= Log::HistoryCapacity; ++index)
    {
        Log::Info("History {}", index);
    }
    Require(Log::CopyHistory(revision, messages) && messages.size() == Log::HistoryCapacity && messages.front().text == "[info] History 1" &&
                messages.back().text == std::format("[info] History {}", Log::HistoryCapacity),
            "Full history evicts the oldest entry while retaining newer messages");
    Log::ClearHistory();
    Require(Log::CopyHistory(revision, messages) && messages.empty(), "Clearing a full history invalidates existing snapshots");
    Log::Info("After clear");
    Require(Log::CopyHistory(revision, messages) && messages.size() == 1 && messages.front().text == "[info] After clear", "New messages remain visible after Clear");
    Log::ClearHistory();
    {
        const std::jthread first(
            []
            {
                for (int index = 0; index < 16; ++index)
                {
                    Log::Info("Worker A {}", index);
                }
            });
        const std::jthread second(
            []
            {
                for (int index = 0; index < 16; ++index)
                {
                    Log::Info("Worker B {}", index);
                }
            });
        for (int index = 0; index < 16; ++index)
        {
            Log::CopyHistory(revision, messages);
        }
    }
    Log::CopyHistory(revision, messages);
    Require(messages.size() == 32, "Concurrent writers and snapshots preserve all captured messages");
    Log::ClearHistory();
}

}
