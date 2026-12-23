#pragma once

#include "core/Win.h"

#include <cstdint>

namespace costume {

// Waitable timer used as the only wake-up source of the render loop.
class FrameTimer {
public:
    FrameTimer();

    HANDLE Handle() const noexcept { return timer_.get(); }

    void SetFrameRate(int framesPerSecond) noexcept;
    void Start() noexcept;
    void ScheduleNextFrame() noexcept;
    void ScheduleAfter(std::int64_t milliseconds) noexcept;
    void Stop() noexcept;

    // Seconds since the previous call or since Start.
    float Elapsed() noexcept;

private:
    static std::int64_t Now() noexcept;

    UniqueHandle timer_;
    std::int64_t frequency_ = 1;
    std::int64_t interval_ = 1;
    std::int64_t nextFrame_ = 0;
    std::int64_t lastElapsed_ = 0;
};

}  // namespace costume
