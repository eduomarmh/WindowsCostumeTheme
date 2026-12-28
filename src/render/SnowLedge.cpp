#include "render/SnowLedge.h"

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace costume {
namespace {

constexpr float kHillLength = 74.0f;
constexpr float kDuneLength = 210.0f;
constexpr float kDuneLedge = 1600.0f;  // Only a ledge this long has room for dunes.
constexpr float kSteepest = 0.6f;

float Hash(std::int32_t n) {
    auto h = static_cast<std::uint32_t>(n) * 0x9E3779B1u;
    h = (h ^ (h >> 15)) * 0x85EBCA77u;
    h ^= h >> 13;
    return static_cast<float>(h & 0xFFFFu) / 65535.0f;
}

float SmoothNoise(float x) {
    const float cell = std::floor(x);
    const float t = x - cell;
    const auto index = static_cast<std::int32_t>(cell);
    return std::lerp(Hash(index), Hash(index + 1), t * t * (3.0f - 2.0f * t));
}

}  // namespace

float SnowLedge::Height(float x) const noexcept {
    for (std::size_t i = 1; i < count; ++i) {
        if (x <= points[i].x) {
            const float t = (x - points[i - 1].x) / std::max(points[i].x - points[i - 1].x, 0.001f);
            return std::lerp(points[i - 1].y, points[i].y, std::clamp(t, 0.0f, 1.0f));
        }
    }
    return points[count - 1].y;
}

float SnowLedge::Shape(float along) const noexcept {
    const float hills = 0.63f + 0.62f * SmoothNoise(along / kHillLength + (seed + 1.0f) * 13.0f);
    return Length() < kDuneLedge ? hills : hills * (0.55f + 0.9f * SmoothNoise(along / kDuneLength + (seed + 1.0f) * 4.0f));
}

float SnowLedge::Snow(float x) const noexcept {
    const float along = x - Left();
    return field ? depth * amount * field->At(along, Length()) * Shape(along) : 0.0f;
}

void SnowLedge::Slump(float share) const noexcept {
    const float full = depth * amount * share;
    if (field && full > 1.0f) {
        field->Slump(kSteepest * Length() / static_cast<float>(SnowField::kSamples - 1) / full);
    }
}

}  // namespace costume
