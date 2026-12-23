#pragma once

#include "core/Win.h"

#include <vector>

namespace costume {

struct DisplayInfo {
    HMONITOR monitor = nullptr;
    RECT bounds{};
    int taskbarHeight = 0;  // Only for a taskbar at the bottom that is always visible.
    int refreshRate = 0;
    bool primary = false;

    bool SamePlacement(const DisplayInfo& other) const noexcept {
        return EqualRect(&bounds, &other.bounds) && taskbarHeight == other.taskbarHeight &&
               refreshRate == other.refreshRate && primary == other.primary;
    }
};

// The primary display always comes first.
std::vector<DisplayInfo> EnumerateDisplays();

}  // namespace costume
