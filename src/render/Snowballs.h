#pragma once

#include "render/Geometry.h"
#include "render/ParticlePool.h"
#include "render/SnowLedge.h"
#include "render/SnowPile.h"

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
    SnowPile pile;                 // Shape of a heap.
    float turn = 0;                // Rolling angle of a single ball.
    float look = 0;                // -1..1, where a snowman looks.
    float swing = 0;               // Strength and direction of the last knock against a snowman.
    float swingAge = 0;
    float throwSide = 0;           // -1 or 1 while a snowman throws.
    float throwAge = 0;
    float settled = 1;             // 0..1, recovers after a change of shape.
    float seed = 0;
    float age = 0;
    float sunk = 0.3f;    // How deep it lies in loose snow, as a share of the lowest radius.
    float buried = 0;     // Height of the snow in front of it.
    bool alive = false;
    bool grounded = false;
    bool pushed = false;
    bool blocked = false;  // A snowman is in the way.
    bool toppled = false;  // Collapses with the next step.

    bool IsHeap() const noexcept { return balls == 0; }
    bool IsSnowman() const noexcept { return balls > 1; }
    // How far a snowman leans right now, -1..1.
    float Lean() const noexcept;
    // Position of the throwing arm: 1 is above the head, below 0 it follows the ball.
    float ArmRaise() const noexcept;
    // Size of the snowball in the raised hand, 0 without one.
    float Handful() const noexcept;
    Point Center(std::size_t ball) const noexcept;
    Box Bounds() const noexcept;
};

// A small ball that a snowman has thrown. It breaks on whatever it meets.
struct ThrownBall {
    Point position;
    Point velocity;
    float radius = 0;
    float turn = 0;
    float shed = 0;  // Seconds until the next crumb falls off.
    const SnowBody* thrower = nullptr;
    bool alive = false;
};

// Rolling snow with a calm sweep of the pointer makes balls that grow, push each other and stack up.
//
// Two or three balls, none much larger than the one below, become a snowman. Any other stack collapses into a heap.
// Balls that meet pass their momentum on, so the one that hits slows down and the other one rolls away. A snowman
// never moves: it stops a ball and shakes, or falls when a heavy ball is thrown at it.
class Snowballs {
public:
    static constexpr std::size_t kCapacity = 14;
    static constexpr std::size_t kMostThrown = 4;
    static constexpr float kSmallest = 18.0f;
    static constexpr float kLargest = 62.0f;

    // snowShare is the part of the full snow depth that lies on the ledges. Without a pointer nothing is pushed. A pointer
    // that is reaching has left the desktop for the taskbar: it keeps the ball it has, but starts nothing new.
    void Advance(float seconds, std::span<const SnowLedge> ledges, float snowShare, const Box& area,
                 std::optional<Point> pointer, bool reaching, ParticlePool& powder) noexcept;

    SnowBody* Add(Point base, float radius) noexcept;
    void Clear() noexcept;
    bool Any() const noexcept;
    const std::array<SnowBody, kCapacity>& All() const noexcept { return bodies_; }

    const std::array<ThrownBall, kMostThrown>& Thrown() const noexcept { return thrown_; }

    // What the pointer can take hold of.
    const SnowBody* LiftableAt(Point position) const noexcept;
    // Lifts a ball. A snowman gives away its uppermost ball, and collapses when a lower one is pulled out.
    // A heap gives away a handful, which is a ball right away. A snowman that is only clicked throws a snowball.
    bool Lift(Point position) noexcept;
    void Carry(Point position) noexcept;
    void Release() noexcept;
    const SnowBody* Carried() const noexcept { return held_; }
    bool Carrying() const noexcept { return held_ != nullptr || pulled_ != nullptr; }

private:
    struct Contact {
        float push = 0;        // -1 or 1 while the pointer pushes the body to that side.
        bool resting = false;  // The pointer is above the body without pushing.
    };

    struct Grip {
        std::size_t body;
        std::size_t ball;
    };

    struct Frame {
        std::span<const SnowLedge> ledges;
        float snowShare;  // For gathering, never too little to play with.
        float cover;      // As it is drawn.
        Box area;
        ParticlePool& powder;
    };

    void Step(const Frame& frame, float seconds, std::optional<Point> pointer) noexcept;
    void Gather(const Frame& frame, float seconds, Point from, Point to) noexcept;
    void PushWithPointer(std::size_t index, float seconds, Point pointer) noexcept;
    void Dig(const Frame& frame, SnowBody& heap, float seconds, Point pointer) noexcept;
    // What a body lands on: a ledge, and maybe a heap of loose snow on it.
    struct Ground {
        const SnowLedge* ledge = nullptr;
        SnowBody* heap = nullptr;
        float floor = 0;  // Of the ledge.
        float top = 0;    // Of the snow.
    };

    Ground GroundAt(const Frame& frame, const SnowBody& body, float x, float previousY) noexcept;
    void Fall(const Frame& frame, SnowBody& body, float seconds, Point previous) noexcept;
    void Land(const Frame& frame, SnowBody& body, const Ground& ground, float speed) noexcept;
    static void RaiseSnow(const Frame& frame, const SnowLedge& ledge, float x, float reach, float height, float step) noexcept;
    void Collide(SnowBody& a, SnowBody& b, ParticlePool& powder) noexcept;
    bool MeetSnowmen(SnowBody& ball, Point from, ParticlePool& powder) noexcept;
    void StopAt(SnowBody& obstacle, SnowBody& ball, float side, float closing, ParticlePool& powder) noexcept;
    void Stack(SnowBody& lower, SnowBody& upper, ParticlePool& powder) noexcept;
    void Collapse(SnowBody& body, std::span<const float> radii, float direction, ParticlePool& powder) noexcept;
    void Knock(SnowBody& snowman, float direction, float strength, ParticlePool& powder) noexcept;
    void StartThrow(SnowBody& snowman) noexcept;
    void Throw(const Frame& frame, const SnowBody& snowman) noexcept;
    void Fly(const Frame& frame, ThrownBall& ball, float seconds) noexcept;
    bool HitBody(const Frame& frame, const ThrownBall& ball) noexcept;
    void ShapeHeap(SnowBody& heap, float seconds) noexcept;
    SnowBody* FreeSlot() noexcept;
    float Random() noexcept;
    void Hold(SnowBody& ball, Point position) noexcept;
    SnowBody* TakeFrom(SnowBody& body, std::size_t ball, Point position) noexcept;
    std::optional<Grip> GripAt(Point position) const noexcept;

    std::array<SnowBody, kCapacity> bodies_{};
    std::array<Contact, kCapacity> contacts_{};
    SnowBody* held_ = nullptr;
    SnowBody* pulled_ = nullptr;  // A snowman that is pressed, but not pulled yet.
    std::size_t pulledBall_ = 0;
    std::array<ThrownBall, kMostThrown> thrown_{};
    Point grip_;    // From the pointer to the base of the carried body.
    Point target_;
    std::optional<Point> pointer_;
    Point pointerSpeed_;  // Eased.
    bool reaching_ = false;
    float gathered_ = 0;  // Length of the current sweep.
    float climbed_ = 0;   // Up and down during the sweep.
    float restless_ = 0;  // Seconds until a sweep counts again.
    float dug_ = 0;  // Snow from a heap that is not a ball yet.
    unsigned made_ = 0;
    unsigned random_ = 1;
};

}  // namespace costume
