#pragma once

#include "render/Geometry.h"

#include <array>
#include <cstddef>

namespace costume {

// A few short-lived particles: clumps of snow that fall off a ledge, or sparks of a click.
class ParticlePool {
public:
    static constexpr std::size_t kCapacity = 96;

    struct Particle {
        Point position;
        Point velocity;
        float radius = 0;
        float life = 0;  // Seconds left.
    };

    explicit ParticlePool(float gravity) noexcept : gravity_(gravity) {}

    // Lets snow tumble down after it was pushed in a direction.
    void Drop(Point position, float direction, float amount) noexcept;
    // Throws sparks to all sides.
    void Burst(Point position, int count) noexcept;
    // Breaks a lump of snow into pieces.
    void Scatter(Point center, float radius, Point velocity, int count) noexcept;
    // Leaves a crumb behind something that flies.
    void Shed(Point position, float radius, Point velocity) noexcept;
    void Advance(float seconds) noexcept;

    bool Any() const noexcept;
    const std::array<Particle, kCapacity>& All() const noexcept { return particles_; }

private:
    void Add(const Particle& particle) noexcept;
    float Random() noexcept;

    std::array<Particle, kCapacity> particles_{};
    std::size_t next_ = 0;
    unsigned random_ = 1;
    float gravity_;
};

}  // namespace costume
