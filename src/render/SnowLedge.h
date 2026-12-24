#pragma once

#include "render/SnowField.h"

#include <array>
#include <cstddef>

namespace costume {

// An edge that catches snow, from left to right.
struct SnowLedge {
    std::array<Point, 6> points{};
    std::size_t count = 0;
    float depth = 0;
    float amount = 1;
    float seed = 0;
    SnowField* field = nullptr;  // Icicles have none.
    bool onCard = false;         // Drawn with the music card, above everything else.
    bool solid = false;          // Snowballs roll on it.

    float Left() const noexcept { return points[0].x; }
    float Length() const noexcept { return points[count - 1].x - points[0].x; }
    float Height(float x) const noexcept;
};

}  // namespace costume
