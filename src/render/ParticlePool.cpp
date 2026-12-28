#include "render/ParticlePool.h"

#include <algorithm>
#include <cmath>

namespace costume {

float ParticlePool::Random() noexcept {
    random_ = random_ * 1664525u + 1013904223u;
    return static_cast<float>(random_ >> 8) / static_cast<float>(1u << 24);
}

void ParticlePool::Add(const Particle& particle) noexcept {
    particles_[next_] = particle;
    next_ = (next_ + 1) % kCapacity;
}

void ParticlePool::Drop(Point position, float direction, float amount) noexcept {
    const int count = std::clamp(static_cast<int>(amount / 12.0f), amount > 1.0f ? 1 : 0, 4);
    for (int i = 0; i < count; ++i) {
        Add({{position.x + (Random() - 0.5f) * 40.0f, position.y - Random() * 12.0f},
             {direction * (40.0f + 150.0f * Random()) + (Random() - 0.5f) * 60.0f, -110.0f * Random()},
             2.5f + 5.5f * Random(),
             0.7f + 0.6f * Random()});
    }
}

void ParticlePool::Burst(Point position, int count) noexcept {
    for (int i = 0; i < count; ++i) {
        const float angle = 6.2831853f * Random();
        const float speed = 160.0f + 620.0f * Random() * Random();
        Add({position,
             {std::cos(angle) * speed, std::sin(angle) * speed - 80.0f},
             3.0f + 5.0f * Random(),
             0.5f + 0.7f * Random()});
    }
}

void ParticlePool::Scatter(Point center, float radius, Point velocity, int count) noexcept {
    for (int i = 0; i < count; ++i) {
        const float angle = 6.2831853f * Random();
        const float distance = std::sqrt(Random());
        const Point out{std::cos(angle) * distance, std::sin(angle) * distance};
        const float speed = 60.0f + 5.0f * radius;
        Add({{center.x + out.x * radius, center.y + out.y * radius},
             {velocity.x + out.x * speed, velocity.y + out.y * speed},
             3.0f + 6.5f * Random() * Random(),
             0.7f + 0.6f * Random()});
    }
}

void ParticlePool::Shed(Point position, float radius, Point velocity) noexcept {
    Add({{position.x + (Random() - 0.5f) * radius, position.y + (Random() - 0.5f) * radius},
         {velocity.x + (Random() - 0.5f) * 40.0f, velocity.y + (Random() - 0.5f) * 40.0f},
         1.8f + 3.0f * Random(),
         0.3f + 0.35f * Random()});
}

void ParticlePool::Advance(float seconds) noexcept {
    for (auto& particle : particles_) {
        particle.life = std::max(particle.life - seconds, 0.0f);
        particle.velocity.y += gravity_ * seconds;
        particle.position.x += particle.velocity.x * seconds;
        particle.position.y += particle.velocity.y * seconds;
    }
}

bool ParticlePool::Any() const noexcept {
    return std::any_of(particles_.begin(), particles_.end(),
                       [](const Particle& particle) { return particle.life > 0.0f; });
}

}  // namespace costume
