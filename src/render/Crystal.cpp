#include "render/Crystal.h"

#include <algorithm>
#include <cmath>

namespace costume::crystal {
namespace {

float SmoothStep(float low, float high, float value) {
    const float t = std::clamp((value - low) / (high - low), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

float Reach(Point p) { return std::hypot((p.x - kCore.x) / 1000.0f, (p.y - kCore.y) / 780.0f); }

}  // namespace

float Depth(Point position) noexcept {
    return (1.0f - SmoothStep(0.62f, 1.0f, Reach(position))) * (1.0f - SmoothStep(1180.0f, 1420.0f, position.x));
}

Point Offset(Point position, float time, float motion, Point parallax, float bass) noexcept {
    const float x = position.x - kCore.x;
    const float y = position.y - kCore.y;
    const float length = std::max(std::hypot(x, y), 1.0f);
    const float drift =
        std::sin(time * 0.55f + std::atan2(y, x) * 3.0f) * 3.4f + std::sin(time * 0.31f) * 2.6f + bass * 7.0f;
    const float strength = Depth(position) * motion;
    return {strength * (x / length * drift + parallax.x * 11.0f), strength * (y / length * drift + parallax.y * 7.0f)};
}

bool Contains(Point position) noexcept { return position.x < 1420.0f && Reach(position) < 0.95f; }

}  // namespace costume::crystal
