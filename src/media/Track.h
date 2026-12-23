#pragma once

#include "core/Win.h"

#include <memory>
#include <string>
#include <vector>

namespace costume {

inline constexpr UINT kCoverPixels = 192;

enum class MediaCommand { Previous, Toggle, Next };

// What the player reports about the current song.
struct Track {
    bool present = false;
    bool playing = false;
    bool canSkipNext = false;
    bool canSkipPrevious = false;
    std::wstring title;
    std::wstring artist;
    double duration = 0;  // Seconds, zero when unknown.
    double position = 0;  // Seconds, at the time below.
    ULONGLONG measuredAt = 0;
    std::shared_ptr<const std::vector<BYTE>> cover;  // Square, kCoverPixels wide, BGRA. Empty without a picture.

    double PositionAt(ULONGLONG tick) const noexcept {
        const double elapsed = playing ? static_cast<double>(tick - measuredAt) / 1000.0 : 0.0;
        return duration > 0 && position + elapsed > duration ? duration : position + elapsed;
    }
};

}  // namespace costume
