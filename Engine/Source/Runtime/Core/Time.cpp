#include <Runtime/Core/Time.h>

#include <Runtime/Core/Log.h>
#include <Runtime/Core/Math.h>

namespace SnowyArk
{

std::chrono::steady_clock::time_point Time::s_PreviousTime {};
float Time::s_DeltaTime = 0.0f;
double Time::s_Time = 0.0;

void Time::Initialize()
{
    s_PreviousTime = std::chrono::steady_clock::now();
    s_DeltaTime = 0.0f;
    s_Time = 0.0;
}

void Time::Update(const bool paused)
{
    const auto now = std::chrono::steady_clock::now();
    s_DeltaTime = paused ? 0.0f : std::chrono::duration<float>(now - s_PreviousTime).count();
    s_Time += static_cast<double>(s_DeltaTime);
    s_PreviousTime = now;
}

void Time::Advance(const float seconds)
{
    if (!Math::IsFinite(seconds) || seconds < 0.0f)
    {
        Log::Fatal("Time::Advance requires a finite, nonnegative step in seconds.");
    }
    s_PreviousTime = std::chrono::steady_clock::now();
    s_DeltaTime = seconds;
    s_Time += static_cast<double>(seconds);
}

float Time::GetDeltaTime()
{
    return s_DeltaTime;
}

double Time::GetTime()
{
    return s_Time;
}

}
