#include "render/SnowField.h"

#include <algorithm>
#include <cmath>

namespace costume {
namespace {

constexpr float kRefillSeconds = 24.0f;
constexpr float kHighestHeap = 2.2f;
constexpr float kKeptShare = 0.7f;  // The rest falls off the ledge.

float Falloff(float distance, float radius) {
    const float t = std::clamp(1.0f - distance / radius, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

float DistanceToRange(float value, float low, float high) { return std::max({low - value, value - high, 0.0f}); }

}  // namespace

float SnowField::Push(float from, float to, float length, float radius) noexcept {
    const float spacing = length / static_cast<float>(kSamples - 1);
    const float reach = std::max(radius, spacing * 1.5f);
    const float low = std::min(from, to);
    const float high = std::max(from, to);

    float removed = 0.0f;
    for (std::size_t i = 0; i < kSamples; ++i) {
        const float weight = Falloff(DistanceToRange(static_cast<float>(i) * spacing, low, high), reach);
        const float part = levels_[i] * weight;
        levels_[i] -= part;
        removed += part;
    }

    // A pointer that crosses the ledge from above pushes to both sides.
    const float travel = to - from;
    const bool sideways = std::fabs(travel) > 0.5f;
    std::array<float, kSamples> share{};
    float total = 0.0f;
    for (std::size_t i = 0; i < kSamples; ++i) {
        const float offset = static_cast<float>(i) * spacing - to;
        const float ahead = sideways ? (travel > 0 ? offset : -offset) : std::fabs(offset);
        share[i] = ahead > 0.0f ? Falloff(std::fabs(ahead - reach * 1.4f), reach * 1.2f) : 0.0f;
        total += share[i];
    }
    float kept = 0.0f;
    if (total > 0.0f) {
        for (std::size_t i = 0; i < kSamples; ++i) {
            const float room = std::max(kHighestHeap - levels_[i], 0.0f);
            const float added = std::min(removed * kKeptShare * share[i] / total, room);
            levels_[i] += added;
            kept += added;
        }
    }
    return (removed - kept) * spacing;
}

float SnowField::Take(float position, float length, float radius, float share, float floor) noexcept {
    const float spacing = length / static_cast<float>(kSamples - 1);
    const float reach = std::max(radius, spacing * 1.5f);
    float taken = 0.0f;
    for (std::size_t i = 0; i < kSamples; ++i) {
        const float weight = Falloff(std::fabs(static_cast<float>(i) * spacing - position), reach);
        const float part = std::max(levels_[i] - floor, 0.0f) * share * weight;
        levels_[i] -= part;
        taken += part;
    }
    return taken * spacing;
}

void SnowField::Add(float position, float length, float radius, float amount) noexcept {
    const float spacing = length / static_cast<float>(kSamples - 1);
    const float reach = std::max(radius, spacing * 1.5f);
    for (std::size_t i = 0; i < kSamples; ++i) {
        // The falloff covers an area as wide as its reach.
        const float share = Falloff(std::fabs(static_cast<float>(i) * spacing - position), reach) / reach;
        levels_[i] = std::max(levels_[i], std::min(levels_[i] + amount * share, kHighestHeap));
    }
}

void SnowField::Settle(float seconds) noexcept {
    const float step = seconds / kRefillSeconds;
    for (float& level : levels_) {
        level = level < 1.0f ? std::min(level + step, 1.0f) : std::max(level - step, 1.0f);
    }
}

void SnowField::Slump(float steepest) noexcept {
    constexpr int kRounds = 3;
    for (int round = 0; round < kRounds; ++round) {
        for (std::size_t i = 1; i < kSamples; ++i) {
            const float step = levels_[i] - levels_[i - 1];
            const float excess = std::fabs(step) - steepest;
            if (excess > 0.0f) {
                const float moved = std::copysign(excess * 0.4f, step);
                levels_[i] -= moved;
                levels_[i - 1] += moved;
            }
        }
    }
}

float SnowField::At(float position, float length) const noexcept {
    const float sample = std::clamp(position / length, 0.0f, 1.0f) * static_cast<float>(kSamples - 1);
    const auto left = static_cast<std::size_t>(sample);
    const auto right = std::min(left + 1, kSamples - 1);
    return std::lerp(levels_[left], levels_[right], sample - static_cast<float>(left));
}

void SnowPatch::Wipe(Point position, const Box& area, float radius) noexcept {
    for (std::size_t row = 0; row < kRows; ++row) {
        for (std::size_t column = 0; column < kColumns; ++column) {
            const float x = area.left + area.width * static_cast<float>(column) / static_cast<float>(kColumns - 1);
            const float y = area.top + area.height * static_cast<float>(row) / static_cast<float>(kRows - 1);
            float& missing = missing_[row * kColumns + column];
            missing = std::max(missing, std::min(1.6f * Falloff(std::hypot(x - position.x, y - position.y), radius), 1.0f));
        }
    }
}

void SnowPatch::Settle(float seconds) noexcept {
    for (float& missing : missing_) {
        missing = std::max(missing - seconds / kRefillSeconds, 0.0f);
    }
}

}  // namespace costume
