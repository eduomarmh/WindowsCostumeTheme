#pragma once

#include "core/Win.h"

#include <cstdint>

namespace costume {

// Wakes the program for the next change of the clock while the picture is standing still.
class ClockTimer {
public:
    ClockTimer() : timer_(CreateWaitableTimerW(nullptr, FALSE, nullptr)) {}

    HANDLE Handle() const noexcept { return timer_.get(); }
    void ScheduleAfter(std::int64_t milliseconds) noexcept;
    void Stop() noexcept { CancelWaitableTimer(timer_.get()); }

private:
    UniqueHandle timer_;
};

// Spreads frames evenly over the refresh cycles of the display. An uneven spread is visible as stutter
// even when the average frame rate is high.
class FramePacer {
public:
    void Configure(int refreshRate, int framesPerSecond) noexcept;

    // Number of display refreshes each frame stays visible.
    UINT SyncInterval() const noexcept { return syncInterval_; }
    DWORD FrameMilliseconds() const noexcept { return static_cast<DWORD>(frameSeconds_ * 1000.0f); }

    void Restart() noexcept;

    // Time to advance the animation by. Scheduling noise is removed, real delays are kept.
    float Step() noexcept;

private:
    static std::int64_t Now() noexcept;

    UINT syncInterval_ = 1;
    float frameSeconds_ = 1.0f / 60.0f;
    std::int64_t last_ = 0;
};

}  // namespace costume
