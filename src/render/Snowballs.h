#pragma once

#include "render/Geometry.h"
#include "render/ParticlePool.h"
#include "render/SnowLedge.h"

#include <array>
#include <cstddef>
#include <optional>
#include <span>

namespace costume {

// A snowball, a snowman of two or three balls, or a heap of snow.
struct SnowBody {
    Point base;  // Where it touches the ground.
    Point velocity;
    std::array<float, 3> radii{};  // From the bottom up.
    std::size_t balls = 0;         // 0 for a heap.
    float volume = 0;              // Of a heap, as an area.
    float width = 0, height = 0;   // Of a heap, as it is drawn.
    float turn = 0;                // Rolling angle of a single ball.
    float look = 0;                // -1..1, where a snowman looks.
    float settled = 1;             // 0..1, recovers after a change of shape.
    float seed = 0;
    float age = 0;
    bool alive = false;
    bool grounded = false;
    bool pushed = false;
    bool toppled = false;  // Collapses with the next step.

    bool IsHeap() const noexcept { return balls == 0; }
    Point Center(std::size_t ball) const noexcept;
    Box Bounds() const noexcept;
};

// Rolling snow with the pointer makes balls that grow, push each other and stack up.
//
// Two or three balls, each no larger than the one below, become a snowman. Any other stack collapses into a heap.
// Balls of similar size burst when they meet at speed, and a small ball breaks on a much larger one.
class Snowballs {
public:
    static constexpr std::size_t kCapacity = 14;
    static constexpr float kSmallest = 13.0f;
    static constexpr float kLargest = 62.0f;

    // snowShare is the part of the full snow depth that lies on the ledges. Without a pointer nothing is pushed.
    void Advance(float seconds, std::span<const SnowLedge> ledges, float snowShare, const Box& area,
                 std::optional<Point> pointer, ParticlePool& powder) noexcept;

    // Reports snow that the pointer moved along a ledge. Enough of it turns into a ball in front of the pointer.
    void Gather(const SnowLedge& ledge, float from, float to, float snowShare) noexcept;

    SnowBody* Add(Point base, float radius) noexcept;
    void Clear() noexcept;
    bool Any() const noexcept;
    const std::array<SnowBody, kCapacity>& All() const noexcept { return bodies_; }

    // The ball or snowman that the pointer can take hold of. A heap is too loose.
    const SnowBody* LiftableAt(Point position) const noexcept;
    // Lifts a ball. A snowman gives away its uppermost ball, and collapses when a lower one is pulled out.
    bool Lift(Point position) noexcept;
    void Carry(Point position) noexcept;
    void Release() noexcept;
    bool Carrying() const noexcept { return held_ != nullptr || pulled_ != nullptr; }

private:
    enum class Contact { None, Pushing, Passing };

    struct Grip {
        std::size_t body;
        std::size_t ball;
    };

    struct Frame {
        std::span<const SnowLedge> ledges;
        float snowShare;
        Box area;
        ParticlePool& powder;
    };

    void Step(const Frame& frame, float seconds, std::optional<Point> pointer, Point pointerSpeed) noexcept;
    void PushWithPointer(std::size_t index, float seconds, Point pointer, Point pointerSpeed) noexcept;
    void DigHeap(SnowBody& heap, float seconds, Point pointer, Point pointerSpeed, ParticlePool& powder) noexcept;
    void Fall(const Frame& frame, SnowBody& body, float seconds, Point previous) noexcept;
    void Roll(const Frame& frame, SnowBody& body, float travelled) noexcept;
    void Collide(SnowBody& a, SnowBody& b, ParticlePool& powder) noexcept;
    void Stack(SnowBody& lower, SnowBody& upper, ParticlePool& powder) noexcept;
    void Collapse(SnowBody& body, float volume, ParticlePool& powder) noexcept;
    void Burst(SnowBody& body, ParticlePool& powder) noexcept;
    void ShapeHeap(SnowBody& heap, float seconds) noexcept;
    SnowBody* FreeSlot() noexcept;
    std::optional<Grip> GripAt(Point position) const noexcept;

    std::array<SnowBody, kCapacity> bodies_{};
    std::array<Contact, kCapacity> contacts_{};
    SnowBody* held_ = nullptr;
    SnowBody* pulled_ = nullptr;  // A snowman that is held by one of its lower balls.
    Point grip_;    // From the pointer to the base of the carried body.
    Point target_;
    std::optional<Point> pointer_;
    float gathered_ = 0;
    float dug_ = 0;
    unsigned made_ = 0;
};

}  // namespace costume
