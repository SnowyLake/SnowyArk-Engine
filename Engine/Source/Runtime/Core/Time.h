#pragma once

#include <chrono>

namespace SnowyArk
{

/// Main-thread game time shared by the single World. Callbacks only read the current frame snapshot.
class Time
{
private:
    static std::chrono::steady_clock::time_point s_PreviousTime;
    static float s_DeltaTime;
    static double s_Time;

public:
    Time() = delete;

    /// Driver-only operations: call outside World updates and lifecycle callbacks, before simulating a frame.
    /// Initialize clears game time and refreshes the real-time baseline; World construction also calls it.
    static void Initialize();

    /// Call Initialize before the first real-time update. Paused frames publish zero and refresh the baseline to discard the wait.
    static void Update(bool paused = false);

    /// Publishes a finite, nonnegative step in seconds and refreshes the real-time baseline. Invalid input leaves time unchanged.
    static void Advance(float seconds);

    static float GetDeltaTime();
    static double GetTime();
};

}
