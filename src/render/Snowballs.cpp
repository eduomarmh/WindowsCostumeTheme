#include "render/Snowballs.h"

#include <algorithm>
#include <cmath>
#include <numeric>
#include <utility>

namespace costume {
namespace {

// Lengths are artwork units and times are seconds.
constexpr float kPi = 3.14159265f;
constexpr float kLongestStep = 1.0f / 120.0f;
constexpr int kMostSteps = 12;

constexpr float kGravity = 2600.0f;
constexpr float kFallLimit = 1700.0f;
constexpr float kThrowLimit = 2100.0f;
constexpr float kPushLimit = 1700.0f;
constexpr float kFriction = 1.1f;
constexpr float kRollingLoss = 70.0f;
constexpr float kStickToSlope = 12.0f;
constexpr float kStepUp = 14.0f;

constexpr float kPointerRadius = 10.0f;
constexpr float kPointerMargin = 6.0f;

constexpr float kBounce = 0.35f;
constexpr float kBreakSpeed = 1150.0f;
constexpr float kSimilarSize = 0.75f;
constexpr float kSnowmanFit = 1.08f;   // How much larger an upper ball may be.
constexpr float kBallOverlap = 0.84f;  // Stacked balls sink into each other.
constexpr float kSnowmanWeight = 5.0f;

constexpr float kGatherArea = 1500.0f;
constexpr float kGatherSeconds = 0.5f;  // Snow that is not pushed on falls apart.
constexpr float kLargestHeap = 230.0f;
constexpr float kHeapSlimness = 2.7f;
constexpr float kHeapFill = 0.62f;     // Share of its box that a heap covers.
constexpr float kHeapLooseness = 1.25f;
constexpr float kHeapSeconds = 240.0f;
constexpr float kSmallestHeap = 260.0f;

float Area(float radius) { return kPi * radius * radius; }
float RadiusOf(float area) { return std::sqrt(area / kPi); }

float Volume(const SnowBody& body) {
    return body.IsHeap() ? body.volume
                         : std::accumulate(body.radii.begin(), body.radii.begin() + static_cast<std::ptrdiff_t>(body.balls), 0.0f,
                                           [](float sum, float radius) { return sum + Area(radius); });
}

float Weight(const SnowBody& body) { return Volume(body) * (body.balls > 1 ? kSnowmanWeight : 1.0f); }

float HeapHeight(const SnowBody& heap, float x) {
    const float t = std::clamp(std::fabs(x - heap.base.x) / std::max(heap.width * 0.5f, 1.0f), 0.0f, 1.0f);
    return heap.height * (1.0f - t * t);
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

Point SnowBody::Center(std::size_t ball) const noexcept {
    float y = base.y - radii[0];
    for (std::size_t i = 1; i <= ball; ++i) {
        y -= (radii[i - 1] + radii[i]) * kBallOverlap;
    }
    return {base.x, y};
}

Box SnowBody::Bounds() const noexcept {
    if (IsHeap()) {
        return {base.x - width / 2, base.y - height, width, height};
    }
    const float half = *std::max_element(radii.begin(), radii.begin() + static_cast<std::ptrdiff_t>(balls));
    const float top = Center(balls - 1).y - radii[balls - 1];
    return {base.x - half, top, 2 * half, base.y - top};
}

SnowBody* Snowballs::FreeSlot() noexcept {
    const auto free = std::find_if(bodies_.begin(), bodies_.end(), [](const SnowBody& body) { return !body.alive; });
    if (free != bodies_.end()) {
        return &*free;
    }
    // The oldest single ball makes room. Snowmen were built on purpose and stay.
    SnowBody* oldest = nullptr;
    for (auto& body : bodies_) {
        if (body.balls <= 1 && &body != held_ && (!oldest || body.age > oldest->age)) {
            oldest = &body;
        }
    }
    return oldest;
}

SnowBody* Snowballs::Add(Point base, float radius) noexcept {
    SnowBody* body = FreeSlot();
    if (body) {
        *body = {};
        body->base = base;
        body->radii[0] = std::clamp(radius, kSmallest, kLargest);
        body->balls = 1;
        body->alive = true;
        body->settled = 0.0f;
        body->seed = static_cast<float>(made_++ % 97);
        contacts_[static_cast<std::size_t>(body - bodies_.data())] = Contact::None;
    }
    return body;
}

void Snowballs::Clear() noexcept {
    bodies_ = {};
    contacts_ = {};
    held_ = nullptr;
    pulled_ = nullptr;
    gathered_ = 0.0f;
    dug_ = 0.0f;
}

bool Snowballs::Any() const noexcept {
    return std::any_of(bodies_.begin(), bodies_.end(), [](const SnowBody& body) { return body.alive; });
}

void Snowballs::Gather(const SnowLedge& ledge, float from, float to, float snowShare) noexcept {
    const float travel = to - from;
    if (!ledge.solid || !ledge.field || held_ || std::fabs(travel) < 1.0f) {
        return;
    }
    // Snow goes to the ball that is already on the way.
    const float x = ledge.Left() + to;
    for (const auto& body : bodies_) {
        const float ahead = (body.base.x - x) * (travel > 0 ? 1.0f : -1.0f);
        if (body.alive && std::fabs(body.base.y - ledge.Height(x)) < 60.0f && ahead > -20.0f &&
            ahead < body.Bounds().width / 2 + 90.0f) {
            gathered_ = 0.0f;
            return;
        }
    }
    if (gathered_ * travel < 0.0f) {
        gathered_ = 0.0f;
    }
    gathered_ += travel * ledge.depth * ledge.amount * snowShare;
    if (std::fabs(gathered_) < kGatherArea) {
        return;
    }
    gathered_ = 0.0f;
    const float start = to + (travel > 0 ? 1.0f : -1.0f) * (kSmallest + kPointerRadius);
    if (start > 0.0f && start < ledge.Length() && ledge.field->At(start, ledge.Length()) > 0.25f) {
        ledge.field->Take(start, ledge.Length(), 30.0f, 0.8f);
        Add({ledge.Left() + start, ledge.Height(ledge.Left() + start)}, kSmallest);
    }
}

std::optional<Snowballs::Grip> Snowballs::GripAt(Point position) const noexcept {
    std::optional<Grip> best;
    float nearest = kPointerRadius + kPointerMargin;
    for (std::size_t i = 0; i < kCapacity; ++i) {
        const SnowBody& body = bodies_[i];
        // A ball that is being rolled moves too fast to be caught on purpose.
        if (!body.alive || (contacts_[i] == Contact::Pushing && std::fabs(body.velocity.x) > 60.0f)) {
            continue;
        }
        for (std::size_t ball = 0; ball < body.balls; ++ball) {
            const Point center = body.Center(ball);
            const float distance = std::hypot(position.x - center.x, position.y - center.y) - body.radii[ball];
            if (distance < nearest) {
                nearest = distance;
                best = Grip{i, ball};
            }
        }
    }
    return best;
}

const SnowBody* Snowballs::LiftableAt(Point position) const noexcept {
    const auto grip = GripAt(position);
    return grip ? &bodies_[grip->body] : nullptr;
}

bool Snowballs::Lift(Point position) noexcept {
    const auto grip = GripAt(position);
    if (!grip) {
        return false;
    }
    SnowBody* body = &bodies_[grip->body];
    if (grip->ball + 1 < body->balls) {
        pulled_ = body;
        target_ = position;
        return true;
    }
    if (body->balls > 1) {
        const Point center = body->Center(grip->ball);
        const float radius = body->radii[grip->ball];
        SnowBody* head = Add({center.x, center.y + radius}, radius);
        if (!head) {
            return false;
        }
        body->radii[grip->ball] = 0.0f;
        --body->balls;
        head->settled = 1.0f;
        contacts_[grip->body] = Contact::Passing;
        body = head;
    }
    held_ = body;
    grip_ = {held_->base.x - position.x, held_->base.y - position.y};
    target_ = held_->base;
    held_->velocity = {};
    held_->grounded = false;
    return true;
}

void Snowballs::Carry(Point position) noexcept {
    if (pulled_) {
        constexpr float kTug = 14.0f;
        if (std::hypot(position.x - target_.x, position.y - target_.y) > kTug) {
            pulled_->toppled = true;
            pulled_ = nullptr;
        }
        return;
    }
    target_ = {position.x + grip_.x, position.y + grip_.y};
}

void Snowballs::Release() noexcept {
    pulled_ = nullptr;
    if (held_) {
        const float speed = std::hypot(held_->velocity.x, held_->velocity.y);
        const float share = std::min(1.0f, kThrowLimit / std::max(speed, 1.0f));
        held_->base = target_;
        held_->velocity = {held_->velocity.x * share, held_->velocity.y * share};
        // The pointer is still inside. It must leave before it can push.
        contacts_[static_cast<std::size_t>(held_ - bodies_.data())] = Contact::Passing;
        held_ = nullptr;
    }
}

void Snowballs::Advance(float seconds, std::span<const SnowLedge> ledges, float snowShare, const Box& area,
                        std::optional<Point> pointer, ParticlePool& powder) noexcept {
    const auto previous = std::exchange(pointer_, pointer);
    gathered_ *= std::exp(-seconds / kGatherSeconds);
    if (seconds <= 0.0f || !Any()) {
        return;
    }
    const Frame frame{ledges, snowShare, area, powder};
    const int steps = std::clamp(static_cast<int>(std::ceil(seconds / kLongestStep)), 1, kMostSteps);
    const float step = seconds / static_cast<float>(steps);
    const bool moving = pointer && previous;
    const Point travel = moving ? Point{pointer->x - previous->x, pointer->y - previous->y} : Point{};
    const Point speed{travel.x / seconds, travel.y / seconds};
    for (int i = 1; i <= steps; ++i) {
        std::optional<Point> at;
        if (moving) {
            const float t = static_cast<float>(i) / static_cast<float>(steps);
            at = Point{previous->x + travel.x * t, previous->y + travel.y * t};
        }
        Step(frame, step, at, speed);
    }
    for (auto& body : bodies_) {
        if (body.alive && body.balls > 1) {
            const float goal = pointer ? std::clamp((pointer->x - body.base.x) / 260.0f, -1.0f, 1.0f) : 0.35f;
            body.look += (goal - body.look) * (1.0f - std::exp(-seconds * 6.0f));
        }
    }
}

void Snowballs::Step(const Frame& frame, float seconds, std::optional<Point> pointer, Point pointerSpeed) noexcept {
    for (std::size_t i = 0; i < kCapacity; ++i) {
        SnowBody& body = bodies_[i];
        if (!body.alive) {
            continue;
        }
        body.age += seconds;
        if (std::exchange(body.toppled, false)) {
            Collapse(body, Volume(body), frame.powder);
        }
        body.settled = std::min(body.settled + seconds * 2.2f, 1.0f);
        body.pushed = false;
        if (&body == held_) {
            const float follow = 1.0f - std::exp(-seconds * 30.0f);
            const Point move{(target_.x - body.base.x) * follow, (target_.y - body.base.y) * follow};
            body.base = {body.base.x + move.x, body.base.y + move.y};
            body.velocity = {move.x / seconds, move.y / seconds};
            continue;
        }
        const Point previous = body.base;
        if (pointer && !held_) {
            if (body.IsHeap()) {
                DigHeap(body, seconds, *pointer, pointerSpeed, frame.powder);
            } else if (body.balls == 1) {
                PushWithPointer(i, seconds, *pointer, pointerSpeed);
            }
        }
        Fall(frame, body, seconds, previous);
        if (body.IsHeap()) {
            ShapeHeap(body, seconds);
        }
    }
    for (std::size_t i = 0; i < kCapacity; ++i) {
        for (std::size_t j = i + 1; j < kCapacity; ++j) {
            if (bodies_[i].alive && bodies_[j].alive && &bodies_[i] != held_ && &bodies_[j] != held_) {
                Collide(bodies_[i], bodies_[j], frame.powder);
            }
        }
    }
}

// The pointer rolls a ball when it comes from the side. From above it rests on the ball, ready to lift it.
void Snowballs::PushWithPointer(std::size_t index, float seconds, Point pointer, Point pointerSpeed) noexcept {
    SnowBody& body = bodies_[index];
    Contact& contact = contacts_[index];
    const Point center = body.Center(0);
    const Point offset{center.x - pointer.x, center.y - pointer.y};
    const float reach = body.radii[0] + kPointerRadius;
    const float distance = std::hypot(offset.x, offset.y);
    if (distance > reach + kPointerMargin) {
        contact = Contact::None;
        return;
    }
    if (distance >= reach) {
        return;
    }
    if (contact == Contact::None) {
        const bool sideways = std::fabs(pointerSpeed.x) > std::fabs(pointerSpeed.y) * 0.6f;
        const bool beside = std::fabs(offset.y) < body.radii[0] * 0.85f;
        contact = sideways && beside && offset.x * pointerSpeed.x > 0.0f ? Contact::Pushing : Contact::Passing;
    }
    if (contact != Contact::Pushing || offset.x * pointerSpeed.x <= 0.0f) {
        return;
    }
    const float side = offset.x > 0.0f ? 1.0f : -1.0f;
    const float wanted = pointer.x + side * std::sqrt(std::max(reach * reach - offset.y * offset.y, 0.0f)) - center.x;
    const float limit = kPushLimit * seconds;
    body.base.x += std::clamp(wanted, -limit, limit);
    body.velocity.x = std::clamp(pointerSpeed.x, -kPushLimit, kPushLimit);
    body.pushed = true;
    // A pointer that is faster than the ball slips past it.
    if (std::fabs(wanted) > limit && std::fabs(offset.x) < reach * 0.2f) {
        contact = Contact::Passing;
    }
}

void Snowballs::DigHeap(SnowBody& heap, float seconds, Point pointer, Point pointerSpeed,
                        ParticlePool& powder) noexcept {
    const float speed = std::hypot(pointerSpeed.x, pointerSpeed.y);
    const float surface = heap.base.y - HeapHeight(heap, pointer.x);
    if (speed < 30.0f || std::fabs(pointer.x - heap.base.x) > heap.width / 2 || pointer.y < surface ||
        pointer.y > heap.base.y) {
        return;
    }
    const float taken = std::min(speed * seconds * 7.0f, heap.volume);
    heap.volume -= taken;
    dug_ += taken;
    constexpr float kDugRadius = 26.0f;
    if (dug_ < Area(kDugRadius) * 1.6f) {
        return;
    }
    dug_ = 0.0f;
    const float side = pointerSpeed.x >= 0.0f ? 1.0f : -1.0f;
    powder.Scatter(pointer, 14.0f, {side * 90.0f, -120.0f}, 6);
    // What is dug out rolls away as a new ball, outside of the heap so it is not swallowed at once.
    const Point start{heap.base.x + side * (heap.width / 2 + kDugRadius), heap.base.y};
    if (SnowBody* ball = Add(start, kDugRadius)) {
        ball->velocity.x = side * 220.0f;
    }
}

void Snowballs::Fall(const Frame& frame, SnowBody& body, float seconds, Point previous) noexcept {
    if (body.velocity.y < kFallLimit) {
        body.velocity.y = std::min(body.velocity.y + kGravity * seconds, kFallLimit);
    }
    if (!body.pushed) {
        body.base.x += body.velocity.x * seconds;
    }
    body.base.y += body.velocity.y * seconds;

    const float half = body.IsHeap() ? 0.0f : body.radii[0];
    const float left = frame.area.left + half;
    const float right = frame.area.Right() - half;
    if (body.base.x < left || body.base.x > right) {
        body.base.x = std::clamp(body.base.x, left, right);
        body.velocity.x *= -kBounce;
    }

    const SnowLedge* ground = nullptr;
    float surface = 0.0f;
    for (const auto& ledge : frame.ledges) {
        if (!ledge.solid || body.base.x < ledge.Left() || body.base.x > ledge.Left() + ledge.Length()) {
            continue;
        }
        const float y = ledge.Height(body.base.x);
        const bool reached = body.base.y >= y - (body.grounded ? kStickToSlope : 0.0f);
        if (body.velocity.y >= 0.0f && previous.y <= y + kStepUp && reached && (!ground || y < surface)) {
            ground = &ledge;
            surface = y;
        }
    }
    if (!ground) {
        body.grounded = false;
        if (body.base.y > frame.area.Bottom() + 400.0f) {
            body.alive = false;
        }
        return;
    }

    const float impact = body.velocity.y;
    body.base.y = surface;
    if (!body.grounded && body.balls == 1 && impact > kFallLimit) {
        Burst(body, frame.powder);
        return;
    }
    if (!body.grounded && impact > 420.0f) {
        frame.powder.Scatter(body.base, 10.0f, {0.0f, -70.0f}, 3);
        body.settled = std::min(body.settled, 0.45f);
    }
    body.velocity.y = !body.IsHeap() && impact > 500.0f && !body.grounded ? -impact * 0.2f : 0.0f;
    body.grounded = body.velocity.y == 0.0f;

    const float slope = (ground->Height(body.base.x + 2.0f) - ground->Height(body.base.x - 2.0f)) / 4.0f;
    if (body.balls == 1 && !body.pushed) {
        body.velocity.x += kGravity * 0.5f * slope / (1.0f + slope * slope) * seconds;
        const float loss = kRollingLoss * seconds;
        const float speed = body.velocity.x * std::exp(-kFriction * seconds);
        body.velocity.x = std::fabs(speed) <= loss ? 0.0f : speed - std::copysign(loss, speed);
    } else if (body.balls != 1) {
        body.velocity.x *= std::exp(-9.0f * seconds);
    }

    if (body.IsHeap()) {
        body.width = std::min(body.width, ground->Length() * 0.9f);
    } else if (body.balls == 1) {
        const float travelled = body.base.x - previous.x;
        body.turn = std::fmod(body.turn + travelled / body.radii[0], 2.0f * kPi);
        if (ground->field && travelled != 0.0f) {
            // Rolling picks up the snow below, so a ball grows and leaves a track.
            const float length = ground->Length();
            const float reach = std::max(body.radii[0] * 0.6f, 12.0f);
            const float share = std::min(std::fabs(travelled) / reach, 1.0f) * 0.7f;
            const float taken = ground->field->Take(body.base.x - ground->Left(), length, reach, share);
            const float picked = taken * ground->depth * ground->amount * frame.snowShare;
            body.radii[0] = std::min(RadiusOf(Area(body.radii[0]) + picked), kLargest);
        }
    }
}

void Snowballs::Collide(SnowBody& a, SnowBody& b, ParticlePool& powder) noexcept {
    if (a.IsHeap() || b.IsHeap()) {
        SnowBody& heap = a.IsHeap() && (!b.IsHeap() || a.volume >= b.volume) ? a : b;
        SnowBody& other = &heap == &a ? b : a;
        const float half = other.IsHeap() ? 0.0f : other.radii[0] * 0.5f;
        if (std::fabs(other.base.x - heap.base.x) < heap.width / 2 - half &&
            other.base.y > heap.base.y - HeapHeight(heap, other.base.x) && other.base.y < heap.base.y + kStepUp) {
            heap.volume += Volume(other);
            powder.Scatter(other.base, 20.0f, {0.0f, -120.0f}, 6);
            other.alive = false;
        }
        return;
    }

    // The deepest pair of balls decides.
    float depth = 0.0f;
    Point normal;  // From a to b.
    float gap = 0.0f;
    std::size_t ballA = 0, ballB = 0;
    for (std::size_t i = 0; i < a.balls; ++i) {
        for (std::size_t j = 0; j < b.balls; ++j) {
            const Point from = a.Center(i);
            const Point to = b.Center(j);
            const float distance = std::max(std::hypot(to.x - from.x, to.y - from.y), 0.01f);
            const float overlap = a.radii[i] + b.radii[j] - distance;
            if (overlap > depth) {
                depth = overlap;
                normal = {(to.x - from.x) / distance, (to.y - from.y) / distance};
                gap = distance;
                ballA = i;
                ballB = j;
            }
        }
    }
    if (depth <= 0.0f) {
        return;
    }

    const bool bAbove = normal.y < 0.0f;
    SnowBody& upper = bAbove ? b : a;
    SnowBody& lower = bAbove ? a : b;
    const bool onTop = (bAbove ? ballA : ballB) + 1 == lower.balls && (bAbove ? ballB : ballA) == 0;
    if (std::fabs(normal.y) > 0.6f && onTop && !upper.grounded && upper.velocity.y >= 0.0f) {
        Stack(lower, upper, powder);
        return;
    }

    const float side = normal.x >= 0.0f ? 1.0f : -1.0f;
    const float closing = (a.velocity.x - b.velocity.x) * side;
    if (closing > kBreakSpeed) {
        const float sizeA = Volume(a);
        const float sizeB = Volume(b);
        const float ratio = std::sqrt(std::min(sizeA, sizeB) / std::max(sizeA, sizeB));
        SnowBody& small = sizeA < sizeB ? a : b;
        SnowBody& large = &small == &a ? b : a;
        if (a.balls == 1 && b.balls == 1 && ratio > kSimilarSize) {
            Burst(a, powder);
            Burst(b, powder);
            return;
        }
        if (small.balls == 1 && (large.balls == 1 || small.radii[0] < large.radii[0] * 0.6f)) {
            large.settled = std::min(large.settled, 0.4f);
            large.velocity.x += small.velocity.x * Volume(small) / Weight(large);
            Burst(small, powder);
            return;
        }
        // A hard hit brings a snowman down, together with whatever hit it.
        SnowBody& target = a.balls > 1 ? a : b;
        SnowBody& ball = &target == &a ? b : a;
        const float volume = Volume(target) + Volume(ball);
        ball.alive = false;
        Collapse(target, volume, powder);
        return;
    }

    // Everything stands on the ground, so bodies only give way to the side.
    const float reach = a.radii[ballA] + b.radii[ballB];
    const float rise = gap * normal.y;
    const float across = std::sqrt(std::max(reach * reach - rise * rise, 0.0f)) - std::fabs(gap * normal.x);
    constexpr float kPushedWeight = 40.0f;
    const float weightA = Weight(a) * (a.pushed ? kPushedWeight : 1.0f);
    const float weightB = Weight(b) * (b.pushed ? kPushedWeight : 1.0f);
    const float shareA = weightB / (weightA + weightB);
    a.base.x -= side * across * shareA;
    b.base.x += side * across * (1.0f - shareA);
    if (closing > 0.0f) {
        const float impulse = closing * (1.0f + kBounce);
        a.velocity.x -= side * impulse * shareA;
        b.velocity.x += side * impulse * (1.0f - shareA);
    }
}

void Snowballs::Stack(SnowBody& lower, SnowBody& upper, ParticlePool& powder) noexcept {
    std::array<float, 6> radii{};
    const auto middle = std::copy_n(lower.radii.begin(), lower.balls, radii.begin());
    const auto end = std::copy_n(upper.radii.begin(), upper.balls, middle);
    const bool fits = std::adjacent_find(radii.begin(), end, [](float below, float above) {
                          return above > below * kSnowmanFit;
                      }) == end;
    const std::size_t balls = lower.balls + upper.balls;
    const float volume = Volume(lower) + Volume(upper);
    upper.alive = false;
    if (!fits || balls > lower.radii.size()) {
        Collapse(lower, volume, powder);
        return;
    }
    powder.Scatter({lower.base.x, lower.Center(lower.balls - 1).y - lower.radii[lower.balls - 1]}, 12.0f,
                   {0.0f, -60.0f}, 5);
    std::copy_n(radii.begin(), balls, lower.radii.begin());
    lower.balls = balls;
    lower.velocity.x = 0.0f;
    lower.turn = 0.0f;
    lower.settled = 0.0f;
    lower.age = 0.0f;
}

void Snowballs::Collapse(SnowBody& body, float volume, ParticlePool& powder) noexcept {
    const Box bounds = body.Bounds();
    powder.Scatter({body.base.x, body.base.y - bounds.height / 2}, bounds.height / 3, {0.0f, -160.0f}, 18);
    body.balls = 0;
    body.volume = volume;
    body.width = bounds.width;
    body.height = bounds.height * 0.6f;
    body.velocity = {};
    body.age = 0.0f;
}

void Snowballs::Burst(SnowBody& body, ParticlePool& powder) noexcept {
    const float radius = body.radii[0];
    powder.Scatter(body.Center(0), radius * 0.7f, {body.velocity.x * 0.3f, -170.0f},
                   std::clamp(static_cast<int>(radius * 0.5f), 7, 20));
    body.alive = false;
}

// A heap slides to its natural shape and slowly sinks into the snow around it.
void Snowballs::ShapeHeap(SnowBody& heap, float seconds) noexcept {
    heap.volume -= (heap.volume + 4000.0f) * seconds / kHeapSeconds;
    if (heap.volume < kSmallestHeap) {
        heap.alive = false;
        return;
    }
    const float goal = std::min(std::sqrt(heap.volume * kHeapLooseness / (kHeapFill * kHeapSlimness)), kLargestHeap);
    const float follow = 1.0f - std::exp(-seconds * 5.0f);
    heap.height += (goal - heap.height) * follow;
    heap.width += (goal * kHeapSlimness - heap.width) * follow;
}

}  // namespace costume
