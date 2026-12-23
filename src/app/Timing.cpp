#include "app/Timing.h"

#include <algorithm>
#include <cmath>

namespace costume {
namespace {

constexpr int kMaxSyncInterval = 4;  // Limit of IDXGISwapChain::Present.
constexpr int kDefaultRefreshRate = 60;

}  // namespace

void ClockTimer::ScheduleAfter(std::int64_t milliseconds) noexcept {
    LARGE_INTEGER due{};
    due.QuadPart = -std::max<std::int64_t>(milliseconds, 1) * 10'000;
    SetWaitableTimer(timer_.get(), &due, 0, nullptr, nullptr, FALSE);
}

void FramePacer::Configure(int refreshRate, int framesPerSecond) noexcept {
    // Zero and one stand for "hardware default".
    const int refresh = refreshRate > 1 ? refreshRate : kDefaultRefreshRate;
    const long interval = std::lround(static_cast<double>(refresh) / framesPerSecond);
    syncInterval_ = static_cast<UINT>(std::clamp(interval, 1L, static_cast<long>(kMaxSyncInterval)));
    frameSeconds_ = static_cast<float>(syncInterval_) / static_cast<float>(refresh);
}

std::int64_t FramePacer::Now() noexcept {
    LARGE_INTEGER counter{};
    QueryPerformanceCounter(&counter);
    return counter.QuadPart;
}

void FramePacer::Restart() noexcept { last_ = Now(); }

float FramePacer::Step() noexcept {
    LARGE_INTEGER frequency{};
    QueryPerformanceFrequency(&frequency);
    const auto now = Now();
    const float elapsed = static_cast<float>(static_cast<double>(now - last_) / static_cast<double>(frequency.QuadPart));
    last_ = now;
    return std::fabs(elapsed - frameSeconds_) < frameSeconds_ * 0.5f ? frameSeconds_ : elapsed;
}

}  // namespace costume
