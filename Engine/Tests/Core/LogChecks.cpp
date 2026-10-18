#include <stdexcept>
#include <string_view>

#include <TestRunner.h>

#include <Runtime/Core/Log.h>

namespace SnowyArk
{

void TestRunner::RunLogChecks()
{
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
}

}
