#include "app/FrameTimer.h"

#include <algorithm>

namespace costume {
namespace {

constexpr std::int64_t kTicksPerSecond = 10'000'000;
constexpr DWORD kHighResolution = 0x00000002;  // CREATE_WAITABLE_TIMER_HIGH_RESOLUTION

}  // namespace

FrameTimer::FrameTimer()
    : timer_(CreateWaitableTimerExW(nullptr, nullptr, kHighResolution, TIMER_ALL_ACCESS)) {
    if (!timer_) {
        timer_.reset(CreateWaitableTimerExW(nullptr, nullptr, 0, TIMER_ALL_ACCESS));
    }
    LARGE_INTEGER frequency{};
    QueryPerformanceFrequency(&frequency);
    frequency_ = frequency.QuadPart;
    SetFrameRate(30);
}

std::int64_t FrameTimer::Now() noexcept {
    LARGE_INTEGER counter{};
    QueryPerformanceCounter(&counter);
    return counter.QuadPart;
}

void FrameTimer::SetFrameRate(int framesPerSecond) noexcept { interval_ = frequency_ / framesPerSecond; }

void FrameTimer::Start() noexcept {
    nextFrame_ = lastElapsed_ = Now();
    ScheduleNextFrame();
}

void FrameTimer::ScheduleNextFrame() noexcept {
    // After a stall the schedule restarts from now, instead of rushing through the missed frames.
    const auto now = Now();
    nextFrame_ = std::max(nextFrame_ + interval_, now);
    LARGE_INTEGER due{};
    due.QuadPart = -std::max<std::int64_t>((nextFrame_ - now) * kTicksPerSecond / frequency_, 1);
    SetWaitableTimer(timer_.get(), &due, 0, nullptr, nullptr, FALSE);
}

void FrameTimer::ScheduleAfter(std::int64_t milliseconds) noexcept {
    LARGE_INTEGER due{};
    due.QuadPart = -std::max<std::int64_t>(milliseconds, 1) * 10'000;
    SetWaitableTimer(timer_.get(), &due, 0, nullptr, nullptr, FALSE);
}

void FrameTimer::Stop() noexcept { CancelWaitableTimer(timer_.get()); }

float FrameTimer::Elapsed() noexcept {
    const auto now = Now();
    const auto elapsed = static_cast<float>(static_cast<double>(now - lastElapsed_) / static_cast<double>(frequency_));
    lastElapsed_ = now;
    return elapsed;
}

}  // namespace costume
