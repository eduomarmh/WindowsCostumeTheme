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

void SnowField::Settle(float seconds) noexcept {
    const float step = seconds / kRefillSeconds;
    for (float& level : levels_) {
        level = level < 1.0f ? std::min(level + step, 1.0f) : std::max(level - step, 1.0f);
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

float SnowClumps::Random() noexcept {
    random_ = random_ * 1664525u + 1013904223u;
    return static_cast<float>(random_ >> 8) / static_cast<float>(1u << 24);
}

void SnowClumps::Drop(Point position, float direction, float amount) noexcept {
    const int count = std::clamp(static_cast<int>(amount / 12.0f), amount > 1.0f ? 1 : 0, 4);
    for (int i = 0; i < count; ++i) {
        clumps_[next_] = {{position.x + (Random() - 0.5f) * 40.0f, position.y - Random() * 12.0f},
                          {direction * (40.0f + 150.0f * Random()) + (Random() - 0.5f) * 60.0f, -110.0f * Random()},
                          2.5f + 5.5f * Random(),
                          0.7f + 0.6f * Random()};
        next_ = (next_ + 1) % kMaxClumps;
    }
}

void SnowClumps::Advance(float seconds) noexcept {
    constexpr float kGravity = 620.0f;
    for (auto& clump : clumps_) {
        clump.life = std::max(clump.life - seconds, 0.0f);
        clump.velocity.y += kGravity * seconds;
        clump.position.x += clump.velocity.x * seconds;
        clump.position.y += clump.velocity.y * seconds;
    }
}

bool SnowClumps::Any() const noexcept {
    return std::any_of(clumps_.begin(), clumps_.end(), [](const Clump& clump) { return clump.life > 0.0f; });
}

}  // namespace costume
