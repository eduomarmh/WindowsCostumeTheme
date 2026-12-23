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

    // Lets fallen snow level the ledge again.
    void Settle(float seconds) noexcept;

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

// Clumps that tumble down after snow was pushed off a ledge.
class SnowClumps {
public:
    static constexpr std::size_t kMaxClumps = 48;

    struct Clump {
        Point position;
        Point velocity;
        float radius = 0;
        float life = 0;  // Seconds left.
    };

    void Drop(Point position, float direction, float amount) noexcept;
    void Advance(float seconds) noexcept;

    bool Any() const noexcept;
    const std::array<Clump, kMaxClumps>& All() const noexcept { return clumps_; }

private:
    float Random() noexcept;

    std::array<Clump, kMaxClumps> clumps_{};
    std::size_t next_ = 0;
    unsigned random_ = 1;
};

}  // namespace costume
