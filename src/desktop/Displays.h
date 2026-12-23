#pragma once

#include "core/Win.h"

#include <vector>

namespace costume {

struct DisplayInfo {
    HMONITOR monitor = nullptr;
    RECT bounds{};
    int refreshRate = 0;
    bool primary = false;

    bool SamePlacement(const DisplayInfo& other) const noexcept {
        return EqualRect(&bounds, &other.bounds) && refreshRate == other.refreshRate && primary == other.primary;
    }
};

// The primary display always comes first.
std::vector<DisplayInfo> EnumerateDisplays();

}  // namespace costume
