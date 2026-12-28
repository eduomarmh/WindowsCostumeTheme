#pragma once

#include "render/Geometry.h"

#include <array>
#include <cstddef>

namespace costume {

// Height of the snow along a ledge, relative to an untouched layer. Pushing snow leaves a gap and heaps it up ahead.
class SnowField {
public:
    static constexpr std::size_t kSamples = 128;

    // Moves the snow between two positions on a ledge of the given length. Returns how much left the ledge.
    float Push(float from, float to, float length, float radius) noexcept;

    // Removes a share of the snow around a position. Returns how much was taken, relative to an untouched layer.
    // Snow below the floor level stays.
    float Take(float position, float length, float radius, float share, float floor = 0.0f) noexcept;

    // Spreads snow around a position. The amount is measured like the result of Take.
    void Add(float position, float length, float radius, float amount) noexcept;

    // Lets fallen snow level the ledge again.
    void Settle(float seconds) noexcept;

    // Moves snow downhill wherever two neighbors differ by more than the given level.
    void Slump(float steepest) noexcept;

    float At(float position, float length) const noexcept;
    const std::array<float, kSamples>& Levels() const noexcept { return levels_; }

private:
    static constexpr std::array<float, kSamples> Untouched() noexcept {
        std::array<float, kSamples> levels{};
        levels.fill(1.0f);
        return levels;
    }

    std::array<float, kSamples> levels_ = Untouched();
};

// Snow on the letters of the name. They have ledges at every height, so the snow is only wiped away.
class SnowPatch {
public:
    static constexpr std::size_t kColumns = 64;
    static constexpr std::size_t kRows = 8;

    void Wipe(Point position, const Box& area, float radius) noexcept;
    void Settle(float seconds) noexcept;

    const std::array<float, kColumns * kRows>& Missing() const noexcept { return missing_; }

private:
    std::array<float, kColumns * kRows> missing_{};
};

}  // namespace costume
