#include "render/Snowballs.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <numeric>
#include <utility>

namespace costume {
namespace {

// Lengths are artwork units and times are seconds.
constexpr float kPi = 3.14159265f;
constexpr float kLongestStep = 1.0f / 120.0f;
constexpr int kMostSteps = 24;

constexpr float kGravity = 2600.0f;
constexpr float kFallLimit = 1700.0f;
constexpr float kThrowLimit = 2100.0f;
constexpr float kPushLimit = 2200.0f;
constexpr float kFriction = 1.0f;
constexpr float kRollingLoss = 220.0f;
constexpr float kStickToSlope = 12.0f;
constexpr float kStepUp = 14.0f;
constexpr float kStickToHeap = 30.0f;

// Depths are shares of the radius.
constexpr float kGentleDepth = 0.30f;  // Of a ball that rolls or is put down.
constexpr float kDeepest = 1.0f;       // Of a ball that comes down at full speed.
constexpr float kMostBuried = 1.25f;
constexpr float kClimbSpeed = 260.0f;
constexpr float kCrawl = 40.0f;
constexpr float kHeapLoss = 600.0f;
constexpr float kHoldingSlope = 1.1f;  // Loose snow keeps a ball from rolling down by itself.
constexpr float kMostCovered = 0.9f;
constexpr float kDriftHeight = 0.55f;  // Of the snow that gathers around a resting ball.
constexpr float kImpactHeight = 0.85f;  // Of the snow around a ball that came down at full speed.
constexpr float kDriftReach = 2.4f;
constexpr float kDriftSpeed = 22.0f;
constexpr float kTrackFloor = 0.45f;   // Level of the packed snow in the track of a ball.

constexpr float kPointerRadius = 10.0f;
constexpr float kPointerMargin = 10.0f;
constexpr float kPointerEase = 22.0f;    // Evens out the uneven steps of a mouse.
constexpr float kPushGrip = 55.0f;       // How quickly a small ball takes on the speed of the pointer.
constexpr float kPushGain = 1.06f;
constexpr float kPushHeight = 64.0f;     // Even a small ball can be pushed from this high above the ground.
constexpr float kPushDepth = 40.0f;      // And from this far below it.
constexpr float kSlowApproach = 130.0f;  // A pointer this slow wants to take the ball, not to roll it.
constexpr float kFastestPointer = 20000.0f;

constexpr float kBounce = 0.35f;
constexpr float kKnock = 0.65f;        // Share of the speed that two balls give back.
constexpr float kTopSlope = 0.35f;     // Steeper contacts than this count as on top.
// A normal push stays well below this speed. It takes a throw or a very quick push to bring down a snowman.
constexpr float kToppleSpeed = 1850.0f;
constexpr float kSnowmanFit = 1.35f;   // How much larger an upper ball may be.
constexpr float kBallOverlap = 0.84f;  // Stacked balls sink into each other.
constexpr float kSwingSpeed = 24.0f;
constexpr float kSwingFade = 3.2f;

// Only a calm sweep to one side makes a ball. Quick or restless movements just brush the snow away.
constexpr float kGatherLength = 200.0f;
constexpr float kGatherSpeed = 1500.0f;
constexpr float kGatherSlope = 0.7f;   // How much the hand may move up and down along the way.
constexpr float kRestlessSeconds = 0.6f;
constexpr float kStrayRadius = 28.0f;  // Smaller balls melt when nobody plays with them.
constexpr float kStraySeconds = 12.0f;
constexpr float kStrayMelting = 9.0f;
constexpr float kThinSnow = 0.7f;      // Share of a full layer that a ball finds even in light snow.
constexpr float kTrackSnow = 0.3f;     // What is left for it on its own track.
constexpr float kSnowPacking = 0.9f;
constexpr float kHeapLooseness = 1.25f;  // Loose snow takes more room than a ball.
constexpr float kHeapSeconds = 240.0f;
constexpr float kSmallestHeap = 1600.0f;
constexpr float kLowestHeap = 11.0f;     // Below that it cannot be told from the snow around it.
constexpr float kHandful = 44.0f;      // Radius of the ball that is taken out of a heap.
constexpr float kDigRadius = 34.0f;
constexpr float kDigShare = 0.8f;
constexpr float kDugBall = 24.0f;
constexpr float kDugToBall = 0.45f;    // The rest falls to the ground.

// A snowman swings its arm back, lets go and returns to rest.
constexpr float kWindUp = 0.20f;
constexpr float kFollowThrough = 0.12f;
constexpr float kThrowSeconds = 0.60f;
constexpr float kThrownGravity = 1500.0f;
constexpr float kShortestThrow = 260.0f;
constexpr float kLongestThrow = 1150.0f;
constexpr float kCrumbSeconds = 0.035f;

float Area(float radius) { return kPi * radius * radius; }
float RadiusOf(float area) { return std::sqrt(area / kPi); }

float Volume(const SnowBody& body) {
    return body.IsHeap() ? body.pile.Volume() / kHeapLooseness
                         : std::accumulate(body.radii.begin(), body.radii.begin() + static_cast<std::ptrdiff_t>(body.balls), 0.0f,
                                           [](float sum, float radius) { return sum + Area(radius); });
}

float HeapHeight(const SnowBody& heap, float x) {
    return heap.pile.At(x - heap.base.x);
}

// How close a ball may get to a snowman from the side at a height. Zero above and on top of it.
float SideReach(const SnowBody& snowman, float centerY, float radius) {
    const std::size_t top = snowman.balls - 1;
    if (snowman.Center(top).y - centerY > (snowman.radii[top] + radius) * kTopSlope) {
        return 0.0f;
    }
    float reach = 0.0f;
    for (std::size_t i = 0; i < snowman.balls; ++i) {
        const float sum = snowman.radii[i] + radius;
        const float rise = snowman.Center(i).y - centerY;
        reach = std::max(reach, std::sqrt(std::max(sum * sum - rise * rise, 0.0f)));
    }
    return reach;
}

}  // namespace

Point SnowBody::Center(std::size_t ball) const noexcept {
    float y = base.y - radii[0];
    for (std::size_t i = 1; i <= ball; ++i) {
        y -= (radii[i - 1] + radii[i]) * kBallOverlap;
    }
    return {base.x, y};
}

float SnowBody::Lean() const noexcept {
    return swing * std::exp(-kSwingFade * swingAge) * std::sin(kSwingSpeed * swingAge);
}

float SnowBody::ArmRaise() const noexcept {
    if (throwSide == 0.0f) {
        return 0.0f;
    }
    const auto ease = [](float t) { return t * t * (3.0f - 2.0f * t); };
    if (throwAge < kWindUp) {
        return ease(throwAge / kWindUp);
    }
    const float after = throwAge - kWindUp;
    if (after < kFollowThrough) {
        return 1.0f - 1.7f * ease(after / kFollowThrough);
    }
    const float rest = (after - kFollowThrough) / (kThrowSeconds - kWindUp - kFollowThrough);
    return -0.7f * (1.0f - ease(std::min(rest, 1.0f)));
}

float SnowBody::Handful() const noexcept {
    const float size = std::clamp(radii[balls > 2 ? 1 : 0] * 0.36f, 11.0f, 18.0f);
    return throwSide != 0.0f && throwAge < kWindUp ? size : 0.0f;
}

Box SnowBody::Bounds() const noexcept {
    if (IsHeap()) {
        return {base.x - pile.Width() / 2, base.y - pile.Peak(), pile.Width(), pile.Peak()};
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
        contacts_[static_cast<std::size_t>(body - bodies_.data())] = {};
    }
    return body;
}

void Snowballs::Clear() noexcept {
    bodies_ = {};
    contacts_ = {};
    thrown_ = {};
    held_ = nullptr;
    pulled_ = nullptr;
    gathered_ = 0.0f;
    dug_ = 0.0f;
}

bool Snowballs::Any() const noexcept {
    return std::any_of(bodies_.begin(), bodies_.end(), [](const SnowBody& body) { return body.alive; }) ||
           std::any_of(thrown_.begin(), thrown_.end(), [](const ThrownBall& ball) { return ball.alive; });
}

// A pointer that sweeps along a ledge gathers snow until there is enough for a ball.
void Snowballs::Gather(const Frame& frame, float seconds, Point from, Point to) noexcept {
    const float travel = to.x - from.x;
    restless_ = std::max(restless_ - seconds, 0.0f);
    const SnowLedge* ground = nullptr;
    for (const auto& ledge : frame.ledges) {
        if (ledge.solid && ledge.field && to.x > ledge.Left() && to.x < ledge.Left() + ledge.Length()) {
            const float above = ledge.Height(to.x) - to.y;
            if (above > -kPushDepth && above < kPushHeight) {
                ground = &ledge;
            }
        }
    }
    if (!ground || std::fabs(to.y - from.y) > kPushHeight) {
        gathered_ = 0.0f;
        climbed_ = 0.0f;
        return;
    }
    const bool turned = gathered_ * travel < 0.0f;
    if (turned || std::hypot(pointerSpeed_.x, pointerSpeed_.y) > kGatherSpeed) {
        restless_ = kRestlessSeconds;
    }
    if (restless_ > 0.0f) {
        // Keeps the direction, so the next turn is noticed as well.
        gathered_ = travel != 0.0f ? std::copysign(0.01f, travel) : gathered_;
        climbed_ = 0.0f;
        return;
    }
    gathered_ += travel;
    climbed_ += std::fabs(to.y - from.y);
    if (std::fabs(gathered_) < kGatherLength) {
        return;
    }
    const bool calm = climbed_ < std::fabs(gathered_) * kGatherSlope;
    gathered_ = 0.0f;
    climbed_ = 0.0f;
    if (!calm) {
        return;
    }

    const float side = travel > 0.0f ? 1.0f : -1.0f;
    const float x = to.x + side * (kSmallest + kPointerRadius);
    const float surface = ground->Height(x);
    // Snow goes to the ball that is already on the way.
    const bool taken = std::any_of(bodies_.begin(), bodies_.end(), [&](const SnowBody& body) {
        const float ahead = (body.base.x - to.x) * side;
        const bool rolling = contacts_[static_cast<std::size_t>(&body - bodies_.data())].push == side;
        const bool close = ahead > -20.0f && ahead < body.Bounds().width / 2 + 90.0f;
        return body.alive && std::fabs(body.base.y - surface) < kPushHeight && (rolling || close);
    });
    if (taken || x < ground->Left() || x > ground->Left() + ground->Length()) {
        return;
    }
    ground->field->Take(x - ground->Left(), ground->Length(), 30.0f, 0.8f);
    if (SnowBody* ball = Add({x, surface}, kSmallest)) {
        ball->velocity.x = std::clamp(pointerSpeed_.x, -kPushLimit, kPushLimit);
        ball->grounded = true;
        contacts_[static_cast<std::size_t>(ball - bodies_.data())].push = side;
    }
}

std::optional<Snowballs::Grip> Snowballs::GripAt(Point position) const noexcept {
    std::optional<Grip> best;
    float nearest = kPointerRadius + kPointerMargin;
    for (std::size_t i = 0; i < kCapacity; ++i) {
        const SnowBody& body = bodies_[i];
        // A ball that is being rolled moves too fast to be caught on purpose.
        if (!body.alive || (contacts_[i].push != 0.0f && std::fabs(body.velocity.x) > 60.0f)) {
            continue;
        }
        const float below = position.y - (body.base.y - HeapHeight(body, position.x));
        if (body.IsHeap() && below > 0.0f && position.y < body.base.y && nearest > 0.0f) {
            nearest = 0.0f;
            best = Grip{i, 0};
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

SnowBody* Snowballs::TakeFrom(SnowBody& body, std::size_t ball, Point position) noexcept {
    const float radius = body.IsHeap() ? std::min(kHandful, RadiusOf(Volume(body))) : body.radii[ball];
    const Point center = body.IsHeap() ? position : body.Center(ball);
    // Making room must not remove the body that the ball comes from.
    const bool full = std::all_of(bodies_.begin(), bodies_.end(), [](const SnowBody& other) { return other.alive; });
    const SnowBody* room = full ? FreeSlot() : nullptr;
    if (full && (!room || room == &body)) {
        return nullptr;
    }
    SnowBody* taken = Add({center.x, center.y + radius}, radius);
    if (!taken) {
        return nullptr;
    }
    if (body.IsHeap()) {
        body.pile.TakeOut(position.x - body.base.x, Area(radius) * kHeapLooseness);
    } else {
        body.radii[ball] = 0.0f;
        --body.balls;
        taken->settled = 1.0f;
        contacts_[static_cast<std::size_t>(&body - bodies_.data())] = {0.0f, true};
    }
    return taken;
}

bool Snowballs::Lift(Point position) noexcept {
    const auto grip = GripAt(position);
    if (!grip) {
        return false;
    }
    SnowBody* body = &bodies_[grip->body];
    if (body->IsSnowman()) {
        pulled_ = body;
        pulledBall_ = grip->ball;
        target_ = position;
        return true;
    }
    if (body->IsHeap()) {
        body = TakeFrom(*body, grip->ball, position);
        if (!body) {
            return false;
        }
    }
    Hold(*body, position);
    return true;
}

void Snowballs::Hold(SnowBody& ball, Point position) noexcept {
    held_ = &ball;
    grip_ = {held_->base.x - position.x, held_->base.y - position.y};
    target_ = held_->base;
    held_->velocity = {};
    held_->grounded = false;
}

void Snowballs::Carry(Point position) noexcept {
    if (pulled_) {
        constexpr float kTug = 14.0f;
        if (std::hypot(position.x - target_.x, position.y - target_.y) <= kTug) {
            return;
        }
        SnowBody& snowman = *std::exchange(pulled_, nullptr);
        if (!snowman.alive || !snowman.IsSnowman()) {
            return;
        }
        if (pulledBall_ + 1 < snowman.balls) {
            snowman.toppled = true;
        } else if (SnowBody* head = TakeFrom(snowman, pulledBall_, target_)) {
            Hold(*head, target_);
            target_ = {position.x + grip_.x, position.y + grip_.y};
        }
        return;
    }
    target_ = {position.x + grip_.x, position.y + grip_.y};
}

void Snowballs::Release() noexcept {
    if (SnowBody* clicked = std::exchange(pulled_, nullptr)) {
        StartThrow(*clicked);
    }
    if (held_) {
        const float speed = std::hypot(held_->velocity.x, held_->velocity.y);
        const float share = std::min(1.0f, kThrowLimit / std::max(speed, 1.0f));
        held_->velocity = {held_->velocity.x * share, held_->velocity.y * share};
        // The pointer is still inside. It must leave before it can push.
        contacts_[static_cast<std::size_t>(held_ - bodies_.data())] = {0.0f, true};
        held_ = nullptr;
    }
}

void Snowballs::Advance(float seconds, std::span<const SnowLedge> ledges, float snowShare, const Box& area,
                        std::optional<Point> pointer, bool reaching, ParticlePool& powder) noexcept {
    const auto previous = std::exchange(pointer_, pointer);
    if (seconds <= 0.0f) {
        return;
    }
    const Frame frame{ledges, std::max(snowShare, kThinSnow), snowShare, area, powder};
    const bool moving = pointer && previous;
    const Point travel = moving ? Point{pointer->x - previous->x, pointer->y - previous->y} : Point{};
    // A jump means that the pointer was somewhere else in between.
    const bool jumped = std::hypot(travel.x, travel.y) > kFastestPointer * std::max(seconds, 0.016f);
    const float ease = 1.0f - std::exp(-seconds * kPointerEase);
    const Point speed = jumped ? Point{} : Point{travel.x / seconds, travel.y / seconds};
    pointerSpeed_ = {pointerSpeed_.x + (speed.x - pointerSpeed_.x) * ease,
                     pointerSpeed_.y + (speed.y - pointerSpeed_.y) * ease};
    reaching_ = reaching;
    if (jumped) {
        contacts_ = {};
    }

    // A quick pointer takes more steps, otherwise it would jump over a small ball.
    const float carried = held_ ? std::hypot(target_.x - held_->base.x, target_.y - held_->base.y) : 0.0f;
    const float reach = std::max(jumped ? 0.0f : std::fabs(travel.x), carried);
    const float fineness = std::max(seconds / kLongestStep, reach / kPointerRadius);
    const int steps = std::clamp(static_cast<int>(std::ceil(fineness)), 1, kMostSteps);
    const float step = seconds / static_cast<float>(steps);
    for (int i = 1; i <= steps && Any(); ++i) {
        std::optional<Point> at;
        if (moving && !jumped) {
            const float t = static_cast<float>(i) / static_cast<float>(steps);
            at = Point{previous->x + travel.x * t, previous->y + travel.y * t};
        }
        Step(frame, step, at);
    }
    for (auto& body : bodies_) {
        if (body.alive && body.balls > 1) {
            const float follow = pointer ? std::clamp((pointer->x - body.base.x) / 260.0f, -1.0f, 1.0f) : 0.35f;
            const float goal = body.throwSide != 0.0f ? body.throwSide : follow;
            body.look += (goal - body.look) * (1.0f - std::exp(-seconds * 6.0f));
        }
    }
    // Last, so that a new ball starts in front of the place that the pointer has reached.
    if (moving && !jumped && !reaching && !Carrying()) {
        Gather(frame, seconds, *previous, *pointer);
    } else {
        gathered_ = 0.0f;
        climbed_ = 0.0f;
    }
}

void Snowballs::Step(const Frame& frame, float seconds, std::optional<Point> pointer) noexcept {
    for (std::size_t i = 0; i < kCapacity; ++i) {
        SnowBody& body = bodies_[i];
        if (!body.alive) {
            continue;
        }
        body.age += seconds;
        if (std::exchange(body.toppled, false)) {
            const auto pieces = body.radii;
            Collapse(body, pieces, 0.0f, frame.powder);
        }
        body.settled = std::min(body.settled + seconds * 2.2f, 1.0f);
        body.pushed = false;
        body.blocked = false;
        body.swingAge += seconds;
        if (body.throwSide != 0.0f) {
            const float before = std::exchange(body.throwAge, body.throwAge + seconds);
            if (body.IsSnowman() && before < kWindUp && body.throwAge >= kWindUp) {
                Throw(frame, body);
            }
            if (!body.IsSnowman() || body.throwAge >= kThrowSeconds) {
                body.throwSide = 0.0f;
            }
        }
        if (&body == held_) {
            body.age = 0.0f;
            const float follow = 1.0f - std::exp(-seconds * 45.0f);
            const Point move{(target_.x - body.base.x) * follow, (target_.y - body.base.y) * follow};
            body.base = {body.base.x + move.x, body.base.y + move.y};
            body.velocity = {move.x / seconds, move.y / seconds};
            MeetSnowmen(body, {body.base.x - move.x, body.base.y - move.y}, frame.powder);
            continue;
        }
        const Point previous = body.base;
        if (pointer && !held_) {
            if (body.IsHeap()) {
                Dig(frame, body, seconds, *pointer);
            } else if (body.balls == 1) {
                PushWithPointer(i, seconds, *pointer);
            }
        }
        Fall(frame, body, seconds, previous);
        if (!body.alive || (body.balls == 1 && !MeetSnowmen(body, previous, frame.powder))) {
            continue;
        }
        if (body.pushed) {
            body.age = 0.0f;
        } else if (body.balls == 1 && body.radii[0] < kStrayRadius && body.age > kStraySeconds) {
            body.radii[0] -= kStrayMelting * seconds;
            body.alive = body.alive && body.radii[0] > 3.0f;
        }
        if (body.IsHeap()) {
            ShapeHeap(body, seconds);
        }
    }
    // The second round passes a stop on to the balls behind.
    for (int round = 0; round < 2; ++round) {
        for (std::size_t i = 0; i < kCapacity; ++i) {
            for (std::size_t j = i + 1; j < kCapacity; ++j) {
                if (bodies_[i].alive && bodies_[j].alive && &bodies_[i] != held_ && &bodies_[j] != held_) {
                    Collide(bodies_[i], bodies_[j], frame.powder);
                }
            }
        }
    }
    for (auto& ball : thrown_) {
        if (ball.alive) {
            Fly(frame, ball, seconds);
        }
    }
    // A crowded corner must not press anybody out of the picture.
    for (auto& body : bodies_) {
        body.base.x = std::clamp(body.base.x, frame.area.left, frame.area.Right());
    }
}

// The pointer only gives a ball speed, it does not hold it. The ball may run ahead or fall behind, and a large one is
// harder to get going. From above, or slowly, the pointer rests on the ball and can lift it.
void Snowballs::PushWithPointer(std::size_t index, float seconds, Point pointer) noexcept {
    SnowBody& body = bodies_[index];
    Contact& contact = contacts_[index];
    const float radius = body.radii[0];
    const float reach = radius + kPointerRadius;
    const float offset = body.base.x - pointer.x;
    const float height = body.base.y - pointer.y;
    // The pointer keeps pushing on its way through the ball.
    const float away = contact.push != 0.0f ? offset * contact.push : std::fabs(offset);
    if (away > reach + kPointerMargin || height < -kPushDepth - kPointerMargin ||
        height > std::max(2.0f * reach, kPushHeight) + kPointerMargin) {
        contact = {};
        return;
    }
    if (away > reach) {
        return;
    }
    if (contact.push == 0.0f && !contact.resting && !reaching_) {
        const bool sideways = std::fabs(pointerSpeed_.x) > std::fabs(pointerSpeed_.y);
        const bool low = height < std::max(radius * 1.3f, kPushHeight);
        const bool brisk = std::fabs(pointerSpeed_.x) > kSlowApproach && offset * pointerSpeed_.x > 0.0f;
        if (sideways && low && brisk) {
            contact.push = std::copysign(1.0f, offset);
        } else {
            contact.resting = true;
        }
    }
    if (away < -reach) {
        contact = {};
        return;
    }
    const float wanted = std::min(pointerSpeed_.x * contact.push * kPushGain, kPushLimit);
    const float missing = wanted - body.velocity.x * contact.push;
    if (contact.push != 0.0f && missing > 0.0f) {
        const float grip = kPushGrip * std::min(kStrayRadius / radius, 1.0f);
        body.velocity.x += contact.push * missing * (1.0f - std::exp(-seconds * grip));
        body.pushed = true;
    }
}

// Sweeping through a heap flattens it. Part of the snow rolls on as a ball, the rest falls to the ground.
void Snowballs::Dig(const Frame& frame, SnowBody& heap, float seconds, Point pointer) noexcept {
    const float speed = std::hypot(pointerSpeed_.x, pointerSpeed_.y);
    const float column = HeapHeight(heap, pointer.x);
    if (reaching_ || speed < 30.0f || column <= 0.0f || pointer.y < heap.base.y - column - kStepUp || pointer.y > heap.base.y + kPushDepth) {
        return;
    }
    const float share = std::min(speed * seconds / kDigRadius * kDigShare, 0.8f);
    const float taken = heap.pile.Take(pointer.x - heap.base.x, kDigRadius, share) / kHeapLooseness;
    const float side = pointerSpeed_.x >= 0.0f ? 1.0f : -1.0f;

    float loose = taken * (1.0f - kDugToBall);
    const auto rolling = std::find_if(bodies_.begin(), bodies_.end(), [&](const SnowBody& body) {
        return body.alive && body.balls == 1 && contacts_[static_cast<std::size_t>(&body - bodies_.data())].push == side;
    });
    if (rolling != bodies_.end()) {
        const float grown = Area(rolling->radii[0]) + taken * kDugToBall;
        rolling->radii[0] = std::min(RadiusOf(grown), kLargest);
        loose += std::max(grown - Area(kLargest), 0.0f);
    } else {
        dug_ += taken * kDugToBall;
    }
    if (dug_ > Area(kDugBall)) {
        dug_ = 0.0f;
        const float start = pointer.x + side * (kDugBall + kPointerRadius);
        if (SnowBody* ball = Add({start, heap.base.y - HeapHeight(heap, start) * 0.7f}, kDugBall)) {
            ball->grounded = true;
            ball->velocity.x = std::clamp(pointerSpeed_.x, -kPushLimit, kPushLimit);
            contacts_[static_cast<std::size_t>(ball - bodies_.data())].push = side;
        }
        frame.powder.Scatter(pointer, 14.0f, {side * 90.0f, -120.0f}, 5);
    }
    for (const auto& ledge : frame.ledges) {
        const float at = pointer.x + side * kPushHeight - ledge.Left();
        if (ledge.solid && ledge.field && at > 0.0f && at < ledge.Length() &&
            std::fabs(ledge.Height(pointer.x) - heap.base.y) < kStepUp) {
            ledge.field->Add(at, ledge.Length(), 110.0f, loose / ledge.depth);
        }
    }
}

Snowballs::Ground Snowballs::GroundAt(const Frame& frame, const SnowBody& body, float x, float previousY) noexcept {
    Ground ground;
    for (const auto& ledge : frame.ledges) {
        if (!ledge.solid || x < ledge.Left() || x > ledge.Left() + ledge.Length()) {
            continue;
        }
        const float y = ledge.Height(x);
        if (previousY <= y + kStepUp && (!ground.ledge || y < ground.floor)) {
            ground = {&ledge, nullptr, y, y};
        }
    }
    if (!ground.ledge || body.IsHeap()) {
        return ground;
    }
    const float ledgeY = ground.floor;
    if (ground.ledge->field) {
        // A small ball does not reach the floor of deep snow, otherwise it could not be seen.
        const float thickness = ground.ledge->Snow(x) * frame.cover;
        ground.floor -= std::max(thickness - body.radii[0] * kMostCovered, 0.0f);
        ground.top = ground.floor;
    }
    for (auto& heap : bodies_) {
        const bool here = heap.alive && heap.IsHeap() && std::fabs(heap.base.y - ledgeY) < kStepUp;
        const float top = here ? heap.base.y - HeapHeight(heap, x) : ground.top;
        if (top < ground.top) {
            ground.heap = &heap;
            ground.top = top;
        }
    }
    return ground;
}

void Snowballs::Fall(const Frame& frame, SnowBody& body, float seconds, Point previous) noexcept {
    if (body.velocity.y < kFallLimit) {
        body.velocity.y = std::min(body.velocity.y + kGravity * seconds, kFallLimit);
    }
    body.base.x += body.velocity.x * seconds;
    body.base.y += body.velocity.y * seconds;

    const float radius = body.IsHeap() ? 0.0f : body.radii[0];
    const float left = frame.area.left + radius;
    const float right = frame.area.Right() - radius;
    if (body.base.x < left || body.base.x > right) {
        body.base.x = std::clamp(body.base.x, left, right);
        body.velocity.x *= -kBounce;
    }

    const Ground ground = GroundAt(frame, body, body.base.x, previous.y);
    if (!ground.ledge) {
        body.grounded = false;
        body.buried = 0.0f;
        if (body.base.y > frame.area.Bottom() + 400.0f) {
            body.alive = false;
        }
        return;
    }
    if (!body.grounded) {
        body.sunk = std::lerp(kGentleDepth, kDeepest, std::clamp(body.velocity.y / kFallLimit, 0.0f, 1.0f));
    }
    const auto restingPlace = [&](const Ground& place) {
        return std::min(place.top + radius * body.sunk, place.floor);
    };
    const float rest = restingPlace(ground);
    const float stick = body.grounded ? (ground.heap ? kStickToHeap : kStickToSlope) : 0.0f;
    if (body.velocity.y < 0.0f || body.base.y < rest - stick) {
        body.grounded = false;
        body.buried = 0.0f;
        return;
    }

    if (!body.grounded) {
        Land(frame, body, ground, body.velocity.y);
    }
    body.velocity.y = 0.0f;
    body.grounded = true;
    // Snow that slides over a resting body buries it a little further. A body that moves works its way up again.
    const bool moving = std::fabs(body.velocity.x) > kCrawl;
    const float deepest = std::min(ground.top + radius * kMostBuried, ground.floor);
    const float place = moving ? rest : std::max(rest, std::min(previous.y, deepest));
    const float climb = (kClimbSpeed + std::fabs(body.velocity.x) * 1.5f) * seconds;
    body.base.y = std::max(place, std::min(previous.y, ground.floor) - climb);
    if (moving) {
        body.sunk += (kGentleDepth - body.sunk) * (1.0f - std::exp(-seconds * 5.0f));
    }

    if (body.IsHeap()) {
        body.velocity.x *= std::exp(-9.0f * seconds);
        body.pile.LimitWidth(ground.ledge->Length() * 0.9f);
        return;
    }
    body.buried = ground.heap ? std::max(body.base.y - ground.top, 0.0f) : 0.0f;
    if (!ground.heap && ground.ledge->field) {
        body.buried = std::min(ground.ledge->Snow(body.base.x) * frame.cover, radius * kMostCovered);
        // Snow drifts against whatever stands still.
        if (!moving) {
            RaiseSnow(frame, *ground.ledge, body.base.x, radius * kDriftReach, radius * kDriftHeight, kDriftSpeed * seconds);
        }
    }
    if (body.IsSnowman()) {
        body.velocity.x *= std::exp(-9.0f * seconds);
        return;
    }

    if (!body.pushed) {
        constexpr float kReach = 5.0f;
        const float ahead = restingPlace(GroundAt(frame, body, body.base.x + kReach, body.base.y));
        const float behind = restingPlace(GroundAt(frame, body, body.base.x - kReach, body.base.y));
        const float slope = std::clamp((ahead - behind) / (2.0f * kReach), -1.5f, 1.5f);
        body.velocity.x += kGravity * 0.5f * slope / (1.0f + slope * slope) * seconds;
        const float loss = (ground.heap ? kHeapLoss : kRollingLoss) * seconds;
        const float speed = body.velocity.x * std::exp(-kFriction * seconds);
        const bool held = ground.heap && !moving && std::fabs(slope) < kHoldingSlope;
        body.velocity.x = held || std::fabs(speed) <= loss ? 0.0f : speed - std::copysign(loss, speed);
    }

    const float travelled = body.base.x - previous.x;
    body.turn = std::fmod(body.turn + travelled / radius, 2.0f * kPi);
    if (!ground.heap && ground.ledge->field && travelled != 0.0f) {
        // Rolling picks up the snow below, so a ball grows and leaves a track.
        const float length = ground.ledge->Length();
        const float reach = std::max(radius * 0.6f, 12.0f);
        const float share = std::min(std::fabs(travelled) / reach, 1.0f) * 0.7f;
        const float taken = ground.ledge->field->Take(body.base.x - ground.ledge->Left(), length, reach, share, kTrackFloor);
        const float snow = std::max(taken, kTrackSnow * std::fabs(travelled));
        const float picked = snow * ground.ledge->depth * frame.snowShare * kSnowPacking;
        body.radii[0] = std::min(RadiusOf(Area(radius) + picked), kLargest);
    }
}

// Heaps snow up to a height, by no more than the given step.
void Snowballs::RaiseSnow(const Frame& frame, const SnowLedge& ledge, float x, float reach, float height, float step) noexcept {
    const float full = ledge.depth * ledge.amount * ledge.Shape(x - ledge.Left()) * frame.cover;
    const float missing = std::min(height - ledge.Snow(x) * frame.cover, step);
    if (missing > 0.0f && full > 1.0f) {
        ledge.field->Add(x - ledge.Left(), ledge.Length(), reach, missing / full * reach);
    }
}

// The faster a body comes down, the more snow it throws up and the deeper it ends up between its own rims.
void Snowballs::Land(const Frame& frame, SnowBody& body, const Ground& ground, float speed) noexcept {
    const float strength = std::clamp((speed - 250.0f) / (kFallLimit - 250.0f), 0.0f, 1.0f);
    if (strength <= 0.0f) {
        return;
    }
    body.settled = std::min(body.settled, 1.0f - 0.6f * strength);
    const float radius = body.IsHeap() ? 30.0f : body.radii[0];
    const int pieces = 2 + static_cast<int>(strength * (3.0f + radius * 0.12f));
    for (const float side : {-1.0f, 1.0f}) {
        frame.powder.Scatter({body.base.x + side * radius * 0.7f, ground.top}, radius * 0.25f,
                             {side * 120.0f * strength, -90.0f - 190.0f * strength}, pieces);
    }
    if (body.IsHeap()) {
        return;
    }
    body.velocity.x *= 1.0f - 0.7f * strength;

    if (ground.heap) {
        SnowPile& pile = ground.heap->pile;
        const float at = body.base.x - ground.heap->base.x;
        const float moved = pile.Take(at, radius, 0.35f * strength);
        pile.Drop(at - radius * 1.2f, moved / 2);
        pile.Drop(at + radius * 1.2f, moved / 2);
    } else if (ground.ledge->field) {
        const float height = radius * std::lerp(kDriftHeight, kImpactHeight, strength);
        for (const float side : {-1.0f, 1.0f}) {
            RaiseSnow(frame, *ground.ledge, body.base.x + side * radius * 1.3f, radius * 1.3f, height * 1.1f, height);
        }
        RaiseSnow(frame, *ground.ledge, body.base.x, radius * kDriftReach, height, height);
    }
}

void Snowballs::Collide(SnowBody& a, SnowBody& b, ParticlePool& powder) noexcept {
    // Balls lie on heaps like on any other ground.
    if (a.IsHeap() != b.IsHeap()) {
        return;
    }
    if (a.IsHeap()) {
        SnowBody& heap = Volume(a) >= Volume(b) ? a : b;
        SnowBody& other = &heap == &a ? b : a;
        if (HeapHeight(heap, other.base.x) > 0.0f && std::fabs(other.base.y - heap.base.y) < kStepUp) {
            heap.pile.Drop(other.base.x - heap.base.x, Volume(other) * kHeapLooseness);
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
    if (std::fabs(normal.y) > kTopSlope && onTop && !upper.grounded && upper.velocity.y >= 0.0f) {
        Stack(lower, upper, powder);
        return;
    }

    const float side = normal.x >= 0.0f ? 1.0f : -1.0f;
    const float closing = (a.velocity.x - b.velocity.x) * side;
    // Everything stands on the ground, so bodies only give way to the side.
    const float reach = a.radii[ballA] + b.radii[ballB];
    const float rise = gap * normal.y;
    const float across = std::sqrt(std::max(reach * reach - rise * rise, 0.0f)) - std::fabs(gap * normal.x);
    const auto hold = [](const SnowBody& body) { return body.IsSnowman() ? 2 : body.blocked ? 1 : 0; };
    if (hold(a) != hold(b)) {
        const bool fixedA = hold(a) > hold(b);
        SnowBody& ball = fixedA ? b : a;
        const float away = fixedA ? side : -side;
        ball.base.x += away * across;
        StopAt(fixedA ? a : b, ball, away, closing, powder);
        return;
    }
    const float shareA = Volume(b) / (Volume(a) + Volume(b));
    a.base.x -= side * across * shareA;
    b.base.x += side * across * (1.0f - shareA);
    if (closing > 0.0f) {
        // The ball that hits slows down and passes its momentum on. A light ball is sent further than a heavy one.
        const float impulse = closing * (1.0f + kKnock);
        a.velocity.x = std::clamp(a.velocity.x - side * impulse * shareA, -kThrowLimit, kThrowLimit);
        b.velocity.x = std::clamp(b.velocity.x + side * impulse * (1.0f - shareA), -kThrowLimit, kThrowLimit);
        constexpr float kDusty = 350.0f;
        if (closing > kDusty) {
            const Point center = a.Center(ballA);
            powder.Scatter({center.x + normal.x * a.radii[ballA], center.y + normal.y * a.radii[ballA]}, 8.0f, {0.0f, -60.0f},
                           std::clamp(static_cast<int>(closing / 300.0f), 1, 6));
        }
    }
}

// Checks the whole way of a ball, so not even the quickest one ends up behind a snowman. Returns false when the ball
// broke it and is gone.
bool Snowballs::MeetSnowmen(SnowBody& ball, Point from, ParticlePool& powder) noexcept {
    const float radius = ball.radii[0];
    for (auto& snowman : bodies_) {
        if (!snowman.alive || !snowman.IsSnowman()) {
            continue;
        }
        const float before = SideReach(snowman, from.y - radius, radius);
        const float now = SideReach(snowman, ball.base.y - radius, radius);
        const float side = from.x >= snowman.base.x ? 1.0f : -1.0f;
        const float distance = (ball.base.x - snowman.base.x) * side;
        // A head that is lifted off, or a ball that is let go in front of the snowman, starts inside.
        const bool inside = (from.x - snowman.base.x) * side < before - 1.0f;
        if (now <= 0.0f || distance >= now || (inside && &ball == held_)) {
            continue;
        }
        const float closing = -ball.velocity.x * side;
        if (&ball == held_) {
            held_ = nullptr;
        }
        if (closing * std::min(radius / snowman.radii[0], 1.0f) > kToppleSpeed) {
            const std::array<float, 4> pieces{snowman.radii[0], snowman.radii[1], snowman.radii[2], radius};
            ball.alive = false;
            Collapse(snowman, pieces, -side, powder);
            return false;
        }
        ball.base.x = snowman.base.x + side * now;
        StopAt(snowman, ball, side, closing, powder);
    }
    return true;
}

// A snowman stays where it was built. The pointer loses the ball there, so it cannot be squeezed through.
void Snowballs::StopAt(SnowBody& obstacle, SnowBody& ball, float side, float closing, ParticlePool& powder) noexcept {
    ball.blocked = true;
    ball.pushed = false;
    restless_ = kRestlessSeconds;
    contacts_[static_cast<std::size_t>(&ball - bodies_.data())] = {0.0f, true};
    if (closing <= 0.0f) {
        return;
    }
    ball.velocity.x = side * closing * kBounce;
    constexpr float kGentle = 60.0f;
    if (!obstacle.IsSnowman() || closing < kGentle) {
        return;
    }
    Knock(obstacle, -side, std::clamp(closing / 1100.0f, 0.25f, 1.0f), powder);
}

void Snowballs::Knock(SnowBody& snowman, float direction, float strength, ParticlePool& powder) noexcept {
    if (strength <= std::fabs(snowman.swing) * std::exp(-kSwingFade * snowman.swingAge)) {
        return;
    }
    snowman.swing = direction * strength;
    snowman.swingAge = 0.0f;
    const Box bounds = snowman.Bounds();
    powder.Scatter({snowman.base.x, bounds.top + bounds.height * 0.3f}, bounds.width * 0.4f, {0.0f, -30.0f},
                   static_cast<int>(strength * 8.0f));
}

void Snowballs::StartThrow(SnowBody& snowman) noexcept {
    if (snowman.alive && snowman.IsSnowman() && snowman.throwSide == 0.0f) {
        snowman.throwSide = Random() < 0.5f ? -1.0f : 1.0f;
        snowman.throwAge = 0.0f;
    }
}

// Picks where the ball comes down and how high it flies, the speed follows from that.
void Snowballs::Throw(const Frame& frame, const SnowBody& snowman) noexcept {
    const auto free = std::find_if(thrown_.begin(), thrown_.end(), [](const ThrownBall& ball) { return !ball.alive; });
    if (free == thrown_.end()) {
        return;
    }
    const std::size_t chest = snowman.balls > 2 ? 1 : 0;
    const float size = snowman.radii[chest];
    const Point center = snowman.Center(chest);
    // Where the shader draws the raised hand.
    const Point hand{center.x + snowman.throwSide * size * 0.90f, center.y - size * 1.22f};

    const float distance = std::lerp(kShortestThrow, kLongestThrow, Random());
    const float rise = 50.0f + distance * std::lerp(0.12f, 0.24f, Random());
    const float up = std::sqrt(2.0f * kThrownGravity * rise);
    const float drop = std::max(snowman.base.y - hand.y, 0.0f);
    const float airborne = (up + std::sqrt(up * up + 2.0f * kThrownGravity * drop)) / kThrownGravity;
    *free = {hand, {snowman.throwSide * distance / airborne, -up}, std::clamp(size * 0.36f, 11.0f, 18.0f), 0.0f, 0.0f, &snowman, true};
    frame.powder.Scatter(hand, free->radius * 0.6f, {snowman.throwSide * 80.0f, -40.0f}, 3);
}

void Snowballs::Fly(const Frame& frame, ThrownBall& ball, float seconds) noexcept {
    const Point previous = ball.position;
    ball.velocity.y += kThrownGravity * seconds;
    ball.position.x += ball.velocity.x * seconds;
    ball.position.y += ball.velocity.y * seconds;
    ball.turn = std::fmod(ball.turn + ball.velocity.x * seconds / (ball.radius * 3.0f), 2.0f * kPi);
    ball.shed -= seconds;
    if (ball.shed <= 0.0f) {
        ball.shed += kCrumbSeconds;
        frame.powder.Shed(ball.position, ball.radius, {ball.velocity.x * 0.25f, ball.velocity.y * 0.25f});
    }

    if (ball.position.x < frame.area.left - ball.radius || ball.position.x > frame.area.Right() + ball.radius ||
        ball.position.y > frame.area.Bottom() + ball.radius) {
        ball.alive = false;
        return;
    }
    if (HitBody(frame, ball)) {
        frame.powder.Scatter(ball.position, ball.radius * 0.7f, {-ball.velocity.x * 0.12f, -50.0f}, 9);
        ball.alive = false;
        return;
    }
    if (ball.velocity.y <= 0.0f) {
        return;
    }
    for (const auto& ledge : frame.ledges) {
        const float along = ball.position.x - ledge.Left();
        if (!ledge.solid || along < 0.0f || along > ledge.Length()) {
            continue;
        }
        const float top = ledge.Height(ball.position.x) - ledge.Snow(ball.position.x) * frame.cover;
        if (previous.y <= top + kStepUp && ball.position.y >= top) {
            // It goes back into the snow that it was made of.
            frame.powder.Scatter({ball.position.x, top}, ball.radius * 0.7f, {ball.velocity.x * 0.15f, -110.0f}, 7);
            if (ledge.field) {
                const float full = std::max(ledge.depth * ledge.amount * frame.cover, 1.0f);
                ledge.field->Add(along, ledge.Length(), ball.radius * 2.5f, Area(ball.radius) * 0.7f / full);
            }
            ball.alive = false;
            return;
        }
    }
}

// Small balls push what they hit a little, but they never break a snowman.
bool Snowballs::HitBody(const Frame& frame, const ThrownBall& ball) noexcept {
    const float direction = std::copysign(1.0f, ball.velocity.x);
    for (auto& body : bodies_) {
        if (!body.alive || &body == ball.thrower) {
            continue;
        }
        if (body.IsHeap()) {
            const float height = HeapHeight(body, ball.position.x);
            if (height > 0.0f && ball.position.y >= body.base.y - height && ball.position.y < body.base.y) {
                body.pile.Drop(ball.position.x - body.base.x, Area(ball.radius));
                return true;
            }
            continue;
        }
        for (std::size_t i = 0; i < body.balls; ++i) {
            const Point center = body.Center(i);
            if (std::hypot(center.x - ball.position.x, center.y - ball.position.y) > body.radii[i] + ball.radius * 0.6f) {
                continue;
            }
            if (body.IsSnowman()) {
                Knock(body, direction, 0.45f, frame.powder);
            } else if (&body != held_) {
                const float share = Area(ball.radius) / Volume(body);
                body.velocity.x = std::clamp(body.velocity.x + ball.velocity.x * std::min(share * 2.5f, 0.8f), -kThrowLimit, kThrowLimit);
            }
            return true;
        }
    }
    return false;
}

void Snowballs::Stack(SnowBody& lower, SnowBody& upper, ParticlePool& powder) noexcept {
    std::array<float, 6> radii{};
    const auto middle = std::copy_n(lower.radii.begin(), lower.balls, radii.begin());
    const auto end = std::copy_n(upper.radii.begin(), upper.balls, middle);
    // Balls of nearly the same size are allowed in any order and settle with the largest one below.
    const bool fits = std::adjacent_find(radii.begin(), end, [](float below, float above) {
                          return above > below * kSnowmanFit;
                      }) == end;
    const std::size_t balls = lower.balls + upper.balls;
    upper.alive = false;
    if (!fits || balls > lower.radii.size()) {
        Collapse(lower, radii, 0.0f, powder);
        return;
    }
    powder.Scatter({lower.base.x, lower.Center(lower.balls - 1).y - lower.radii[lower.balls - 1]}, 12.0f,
                   {0.0f, -60.0f}, 5);
    std::copy_n(radii.begin(), lower.radii.size(), lower.radii.begin());
    std::sort(lower.radii.begin(), lower.radii.end(), std::greater<>());
    lower.balls = balls;
    lower.velocity.x = 0.0f;
    lower.swing = 0.0f;
    lower.turn = 0.0f;
    lower.settled = 0.0f;
    lower.age = 0.0f;
}

// Every ball breaks into a few lumps that land around the place, further on in the direction of the hit.
void Snowballs::Collapse(SnowBody& body, std::span<const float> radii, float direction, ParticlePool& powder) noexcept {
    const Box bounds = body.Bounds();
    powder.Scatter({body.base.x, body.base.y - bounds.height / 2}, bounds.height / 3, {direction * 140.0f, -160.0f}, 18);
    body.balls = 0;
    body.radii = {};
    body.velocity = {};
    body.age = 0.0f;
    body.settled = 0.0f;
    body.pile = SnowPile(Random() * 97.0f);

    const float spread = std::sqrt(std::accumulate(radii.begin(), radii.end(), 0.0f, [](float sum, float radius) {
        return sum + Area(radius);
    }));
    float fall = 0.0f;  // Upper balls fall further away.
    for (const float radius : radii) {
        if (radius <= 0.0f) {
            continue;
        }
        const float center = (Random() - 0.5f + direction * 0.5f) * spread * fall;
        for (const float share : {0.5f, 0.3f, 0.2f}) {
            const float offset = (Random() - 0.5f) * (spread * 0.8f + radius) * (1.3f - share);
            body.pile.Drop(center + offset, Area(radius) * share * kHeapLooseness);
        }
        fall += 0.45f;
    }
    // Most of the way down happens inside the cloud of powder, the rest can be watched.
    constexpr int kHiddenSlides = 800;
    for (int i = 0; i < kHiddenSlides; ++i) {
        body.pile.Slide();
    }
}

float Snowballs::Random() noexcept {
    random_ = random_ * 1664525u + 1013904223u;
    return static_cast<float>(random_ >> 8) / static_cast<float>(1u << 24);
}

// A heap comes to rest and then slowly sinks into the snow around it.
void Snowballs::ShapeHeap(SnowBody& heap, float seconds) noexcept {
    constexpr int kSlidesPerStep = 3;
    for (int i = 0; i < kSlidesPerStep; ++i) {
        heap.pile.Slide();
    }
    const float volume = heap.pile.Volume();
    heap.pile.Sink((volume + 4000.0f) * seconds / kHeapSeconds);
    heap.alive = volume > kSmallestHeap && heap.pile.Peak() > kLowestHeap;
}

}  // namespace costume
