#include "audio/BeatTracker.h"
#include "core/Settings.h"
#include "core/Strings.h"
#include "core/Text.h"
#include "media/Track.h"
#include "render/Crystal.h"
#include "render/SceneLayout.h"
#include "render/SnowField.h"
#include "render/Snowballs.h"
#include "render/TextOutliner.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cwchar>
#include <initializer_list>
#include <iterator>
#include <utility>
#include <vector>

using namespace costume;

namespace {

int g_failures = 0;

#define CHECK(condition)                                                     \
    do {                                                                     \
        if (!(condition)) {                                                  \
            std::printf("%s:%d: %s\n", __FILE__, __LINE__, #condition);      \
            ++g_failures;                                                    \
        }                                                                    \
    } while (false)

// Feeds a tone that is audible for the given share of every half second.
SoundLevels Listen(BeatTracker& tracker, float hertz, float volume, float share, float seconds) {
    constexpr float kRate = 48000.0f;
    for (int i = 0; i < static_cast<int>(seconds * kRate); ++i) {
        const float time = static_cast<float>(i) / kRate;
        const bool on = std::fmod(time, 0.5f) < 0.5f * share;
        tracker.Feed(on ? volume * std::sin(6.2831853f * hertz * time) : 0.0f);
    }
    return tracker.Levels();
}

void BeatsStandOutAtAnyVolume() {
    for (const float volume : {0.05f, 0.8f}) {
        BeatTracker tracker(48000.0f);
        Listen(tracker, 60.0f, volume, 0.25f, 4.0f);
        const float hit = Listen(tracker, 60.0f, volume, 1.0f, 0.1f).bass;
        const float rest = Listen(tracker, 60.0f, volume, 0.0f, 0.9f).bass;
        CHECK(hit > 0.6f);
        CHECK(rest < 0.05f);
    }
    BeatTracker whistle(48000.0f);
    Listen(whistle, 6000.0f, 0.5f, 0.25f, 4.0f);
    const auto levels = Listen(whistle, 6000.0f, 0.5f, 1.0f, 0.1f);
    CHECK(levels.treble > 0.6f && levels.bass < 0.2f);

    BeatTracker silence(48000.0f);
    CHECK(Listen(silence, 60.0f, 0.0005f, 1.0f, 2.0f).bass == 0.0f);
}

void SpectrumFindsTheNote() {
    Spectrum spectrum(48000.0f);
    const auto loudestAt = [&spectrum](float hertz) {
        for (int i = 0; i < 4096; ++i) {
            spectrum.Feed(0.3f * std::sin(6.2831853f * hertz * static_cast<float>(i) / 48000.0f));
        }
        spectrum.Rest(10.0f);
        for (int i = 0; i < 10; ++i) {
            spectrum.Update(0.01f);
        }
        const auto& bars = spectrum.Bars();
        return std::max_element(bars.begin(), bars.end()) - bars.begin();
    };
    const auto low = loudestAt(80.0f);
    const auto middle = loudestAt(1000.0f);
    const auto high = loudestAt(9000.0f);
    CHECK(low < 6 && middle > 14 && middle < 24 && high > 30);
}

void TrackPositionStopsAtTheEnd() {
    Track track;
    track.playing = true;
    track.duration = 100;
    track.position = 95;
    track.measuredAt = 1000;
    CHECK(track.PositionAt(3000) == 97.0);
    CHECK(track.PositionAt(60000) == 100.0);
    track.playing = false;
    CHECK(track.PositionAt(60000) == 95.0);
}

void CrystalEdgesRunFromLeftToRight() {
    for (const auto& edge : crystal::kEdges) {
        for (std::size_t i = 1; i < edge.count; ++i) {
            CHECK(edge.points[i].x > edge.points[i - 1].x);
        }
    }
    CHECK(crystal::Contains(crystal::kCore));
    CHECK(layout::kMusicCard.left == kDefaultMusicLeft && layout::kMusicCard.top == kDefaultMusicTop);
    CHECK(!crystal::Contains({layout::kClockPanel.left, layout::kClockPanel.top}));
}

void PushedSnowHeapsUpAheadAndReturns() {
    constexpr float kLength = 1000.0f;
    SnowField field;
    float fallen = 0.0f;
    for (float x = 200.0f; x < 500.0f; x += 20.0f) {
        fallen += field.Push(x, x + 20.0f, kLength, 34.0f);
    }
    CHECK(field.At(350.0f, kLength) < 0.1f);
    CHECK(field.At(560.0f, kLength) > 1.2f);
    CHECK(field.At(100.0f, kLength) == 1.0f);
    CHECK(fallen > 0.0f);
    for (const float level : field.Levels()) {
        CHECK(level >= 0.0f && level <= 2.21f);
    }
    field.Settle(120.0f);
    CHECK(field.At(350.0f, kLength) == 1.0f);
    CHECK(field.At(560.0f, kLength) == 1.0f);
}

// A flat, snowy floor with everything that acts on it.
struct Winter {
    SnowField field;
    std::array<SnowLedge, 1> ledges{};
    ParticlePool powder{620.0f};
    Snowballs balls;
    Point pointer{1000, 0};

    Winter() {
        ledges[0].points = {{{0, 1000}, {2752, 1000}}};
        ledges[0].count = 2;
        ledges[0].depth = 17.0f;
        ledges[0].field = &field;
        ledges[0].solid = true;
    }

    void Run(float seconds) {
        for (float time = 0; time < seconds; time += 1.0f / 60.0f) {
            balls.Advance(1.0f / 60.0f, ledges, 1.0f, {0, 0, 2752, 1000}, pointer, false, powder);
        }
    }

    // Moves the pointer along the ground and brushes the snow like the scene does.
    void Sweep(float from, float to, float speed) {
        constexpr float kFrame = 1.0f / 60.0f;
        pointer = {from, 400};
        Run(kFrame);
        pointer.y = 988;
        Run(kFrame);
        const float step = (to > from ? speed : -speed) * kFrame;
        while ((to - pointer.x) * step > 0.0f) {
            const float previous = pointer.x;
            pointer.x += step;
            balls.Advance(kFrame, ledges, 1.0f, {0, 0, 2752, 1000}, pointer, false, powder);
            field.Push(previous, pointer.x, 2752, 34.0f);
        }
        pointer = {pointer.x, 0};
    }

    std::vector<SnowBody> Alive() const {
        std::vector<SnowBody> alive;
        std::copy_if(balls.All().begin(), balls.All().end(), std::back_inserter(alive),
                     [](const SnowBody& body) { return body.alive; });
        return alive;
    }

    std::vector<SnowBody> Stack(std::initializer_list<float> radii) {
        balls.Clear();
        for (const float radius : radii) {
            balls.Add({1500, 600}, radius);
            Run(1.5f);
        }
        return Alive();
    }
};

void RolledSnowBecomesAGrowingBall() {
    Winter winter;
    winter.Sweep(300, 700, 500);
    CHECK(winter.Alive().size() == 1);
    const float early = winter.Alive()[0].radii[0];
    winter.Sweep(winter.Alive()[0].base.x - 60, 1700, 500);
    CHECK(winter.Alive().size() == 1);
    CHECK(winter.Alive()[0].radii[0] > early && winter.Alive()[0].radii[0] > 50.0f);
    CHECK(winter.Alive()[0].radii[0] <= Snowballs::kLargest);
    winter.Run(6.0f);
    CHECK(winter.Alive()[0].velocity.x == 0.0f && winter.Alive()[0].grounded);
}

void SmallMovementsDoNotMakeBalls() {
    Winter winter;
    for (int i = 0; i < 40; ++i) {
        winter.Sweep(300.0f + static_cast<float>(i) * 16.0f, 316.0f + static_cast<float>(i) * 16.0f, 300);
        winter.Run(0.3f);
    }
    CHECK(winter.Alive().empty());
}

void BallsStackIntoSnowmenAndHeaps() {
    Winter winter;
    CHECK(winter.Stack({50, 38}).size() == 1 && winter.Alive()[0].balls == 2);
    CHECK(winter.Stack({50, 38, 28}).size() == 1 && winter.Alive()[0].balls == 3);
    const float tall = winter.Alive()[0].Bounds().height;
    CHECK(winter.Stack({30, 22, 16})[0].Bounds().height < tall * 0.7f);

    // A larger ball on a smaller one, or a fourth ball, ends in a heap that reflects the amount of snow.
    CHECK(winter.Stack({25, 45}).size() == 1 && winter.Alive()[0].IsHeap());
    const float low = winter.Alive()[0].pile.Volume();
    CHECK(winter.Stack({55, 45, 35, 25}).size() == 1 && winter.Alive()[0].IsHeap());
    CHECK(winter.Alive()[0].pile.Volume() > low * 1.7f);
    winter.Run(700.0f);
    CHECK(winter.Alive().empty());
}

// Moves like a hand: uneven speed, and up and down by far more than a small ball is high.
void AnUnsteadyHandRollsABall() {
    for (const float speed : {250.0f, 700.0f, 1800.0f}) {
        Winter winter;
        winter.pointer = {300, 960};
        winter.Run(0.05f);
        const bool calm = speed < 1000.0f;
        if (!calm) {
            winter.balls.Add({400, 1000}, 20);
        }
        float formedAt = 0.0f;
        float largestStep = 0.0f;
        float lastStep = 0.0f;
        float lastBall = 0.0f;
        for (int frame = 0; winter.pointer.x < 2300.0f; ++frame) {
            const float time = static_cast<float>(frame) / 60.0f;
            winter.pointer.x += std::round(speed / 60.0f * (1.0f + 0.35f * std::sin(time * 9.0f)) + (frame % 3 == 0 ? 2.0f : -1.0f));
            winter.pointer.y = 965.0f + 22.0f * std::sin(time * std::min(speed / 50.0f, 13.0f));
            winter.balls.Advance(1.0f / 60.0f, winter.ledges, 0.2f, {0, 0, 2752, 1000}, winter.pointer, false, winter.powder);
            const auto alive = winter.Alive();
            if (alive.empty()) {
                continue;
            }
            CHECK(alive.size() == 1);
            const float x = alive[0].base.x;
            if (formedAt == 0.0f) {
                formedAt = winter.pointer.x;
            } else {
                if (winter.pointer.x > formedAt + 300.0f) {
                    largestStep = std::max(largestStep, std::fabs(x - lastBall - lastStep));
                }
                lastStep = x - lastBall;
            }
            lastBall = x;
        }
        CHECK(!calm || (formedAt > 0.0f && formedAt < 300.0f + 240.0f));
        CHECK(winter.Alive().size() == 1 && winter.Alive()[0].radii[0] > 45.0f);
        // The ball moves more evenly than the hand.
        CHECK(largestStep < 3.0f + speed / 60.0f * 0.2f);
    }
}

void ThePointerOnlyGivesABallSpeed() {
    const auto roll = [](float radius, float speed) {
        Winter winter;
        winter.balls.Add({600, 1000}, radius);
        winter.Sweep(500, 900, speed);
        const float early = winter.Alive()[0].base.x;
        winter.Run(3.0f);
        return std::pair{early, winter.Alive()[0].base.x};
    };
    // It rolls on after the pointer has left, and falls behind a hand that is too quick for it.
    const auto [ahead, end] = roll(30, 800);
    CHECK(ahead > 860.0f && end > ahead + 80.0f);
    const auto [behind, stop] = roll(60, 6000);
    CHECK(behind < 850.0f && stop > behind + 20.0f);
}

void QuickHandsNeitherTearNorPass() {
    // Whatever the hand does, a ball moves without leaps and never ends up behind a snowman that still stands.
    for (const float frame : {1.0f / 144.0f, 1.0f / 60.0f, 1.0f / 25.0f}) {
        for (const float speed : {600.0f, 1500.0f, 3000.0f, 6000.0f, 12000.0f, 30000.0f}) {
            for (const float radius : {20.0f, 40.0f, 60.0f}) {
                for (const bool carried : {false, true}) {
                    Winter winter;
                    winter.Stack({50, 40, 30});
                    winter.balls.Add({900, 1000}, radius);
                    winter.pointer = {carried ? 900.0f : 840.0f, 1000.0f - radius};
                    winter.Run(0.1f);
                    if (carried) {
                        CHECK(winter.balls.Lift(winter.pointer));
                    }
                    float last = 900.0f;
                    for (float time = 0; time < 1.5f; time += frame) {
                        winter.pointer.x = std::min(winter.pointer.x + speed * frame, 2300.0f);
                        if (carried) {
                            winter.balls.Carry(winter.pointer);
                        }
                        winter.balls.Advance(frame, winter.ledges, 1.0f, {0, 0, 2752, 1000}, winter.pointer, false, winter.powder);
                        const auto alive = winter.Alive();
                        const bool stands = std::any_of(alive.begin(), alive.end(), [](const SnowBody& body) { return body.IsSnowman(); });
                        CHECK(!stands || std::none_of(alive.begin(), alive.end(), [](const SnowBody& body) {
                            return body.balls == 1 && body.base.x > 1500.0f;
                        }));
                        const auto ball = std::find_if(alive.begin(), alive.end(), [](const SnowBody& body) { return body.balls == 1; });
                        if (ball != alive.end() && !carried) {
                            CHECK(std::fabs(ball->base.x - last) < 2700.0f * frame + 2.0f);
                            last = ball->base.x;
                        }
                    }
                }
            }
        }
    }
}

void RestlessMovementsOnlyBrushTheSnow() {
    constexpr float kFrame = 1.0f / 60.0f;
    for (const float speed : {900.0f, 2000.0f, 5000.0f}) {
        for (const float width : {120.0f, 300.0f, 700.0f}) {
            Winter winter;
            winter.pointer = {1300, 970};
            float side = 1.0f;
            // The first stroke of a scribble looks like a calm sweep unless it is short or quick.
            if (speed < 1500.0f && width > 200.0f) {
                continue;
            }
            for (int frame = 0; frame < 600; ++frame) {
                const Point previous = winter.pointer;
                if (std::fabs(winter.pointer.x + side * speed * kFrame - 1300.0f) > width / 2) {
                    side = -side;
                }
                winter.pointer.x += side * speed * kFrame;
                winter.pointer.y = 970.0f + 35.0f * std::sin(static_cast<float>(frame) * 0.31f);
                winter.balls.Advance(kFrame, winter.ledges, 1.0f, {0, 0, 2752, 1000}, winter.pointer, false, winter.powder);
                winter.field.Push(previous.x, winter.pointer.x, 2752, 34.0f);
            }
            CHECK(winter.Alive().empty());
            CHECK(winter.field.At(1300, 2752) < 0.3f);
        }
    }
}

void SmallBallsMeltWhenTheyAreLeftAlone() {
    Winter winter;
    winter.balls.Add({800, 1000}, 20);
    winter.balls.Add({1400, 1000}, 45);
    winter.Run(8.0f);
    CHECK(winter.Alive().size() == 2);
    winter.Run(10.0f);
    CHECK(winter.Alive().size() == 1 && winter.Alive()[0].radii[0] >= 45.0f);
}

void BallsPassTheirMomentumOn() {
    struct Result {
        float first, second;
    };
    // Speeds of both balls right after they met.
    const auto meet = [](float first, float second, float speed) {
        Winter winter;
        winter.balls.Add({1000, 1000}, first)->velocity.x = speed;
        winter.balls.Add({1000 + first + second + 6, 1000}, second);
        for (int i = 0; i < 30 && winter.Alive().size() == 2 && winter.Alive()[1].velocity.x == 0.0f; ++i) {
            winter.Run(1.0f / 60.0f);
        }
        const auto alive = winter.Alive();
        CHECK(alive.size() == 2);
        const Result result{alive[0].velocity.x, alive[1].velocity.x};
        winter.Run(1.0f);
        CHECK(winter.Alive().size() == 2);
        CHECK(winter.Alive()[1].base.x - winter.Alive()[0].base.x >= winter.Alive()[0].radii[0] + winter.Alive()[1].radii[0] - 1.0f);
        return result;
    };
    float before = 0.0f;
    for (const float speed : {300.0f, 800.0f, 1500.0f, 2100.0f}) {
        const auto [first, second] = meet(40, 40, speed);
        CHECK(first < speed * 0.3f && second > speed * 0.6f && second > before);
        before = second;
    }
    // A large ball rolls on and sends a small one away, a small one bounces off and hardly moves a large one.
    const auto heavy = meet(60, 25, 800);
    CHECK(heavy.first > 400.0f && heavy.second > 850.0f);
    const auto light = meet(25, 60, 800);
    CHECK(light.first < 0.0f && light.second < 350.0f && light.second > 50.0f);
}

void OnlyAThrowBringsASnowmanDown() {
    const auto hit = [](float speed) {
        Winter winter;
        winter.Stack({50, 40, 30});
        winter.balls.Add({1300, 1000}, 46)->velocity.x = speed;
        winter.Run(1.5f);
        const auto alive = winter.Alive();
        return std::any_of(alive.begin(), alive.end(), [](const SnowBody& body) { return body.IsHeap(); });
    };
    CHECK(!hit(400) && !hit(900) && !hit(1400));
    CHECK(hit(2050));

    // Otherwise it stays in its place, shakes and stops the ball, even with other balls or a quick mouse behind it.
    Winter winter;
    for (const float speed : {400.0f, 1200.0f, 1700.0f}) {
        winter.Stack({50, 40, 30});
        const float place = winter.Alive()[0].base.x;
        winter.balls.Add({1200, 1000}, 40);
        winter.balls.Add({1000, 1000}, 30);
        winter.Sweep(850, 1600, speed);
        float lean = 0.0f;
        for (int i = 0; i < 60; ++i) {
            winter.Run(1.0f / 60.0f);
            for (const auto& body : winter.Alive()) {
                CHECK(body.IsSnowman() ? body.base.x == place : body.base.x < place - 80.0f);
                lean = std::max(lean, std::fabs(body.IsSnowman() ? body.Lean() : 0.0f));
            }
        }
        const auto alive = winter.Alive();
        CHECK(std::any_of(alive.begin(), alive.end(), [](const SnowBody& body) { return body.balls == 3; }));
        CHECK(lean < 0.9f);
        winter.Run(3.0f);
    }
    winter.Stack({50, 40, 30});
    winter.balls.Add({1300, 1000}, 40)->velocity.x = 900;
    winter.Run(0.25f);
    CHECK(std::any_of(winter.balls.All().begin(), winter.balls.All().end(),
                      [](const SnowBody& body) { return body.alive && std::fabs(body.swing) > 0.5f; }));

    // A slightly larger ball on top is still a snowman, with the larger one below.
    const auto close = winter.Stack({40, 48});
    CHECK(close.size() == 1 && close[0].balls == 2 && close[0].radii[0] == 48.0f);
}

void BallsAreLiftedAndDropped() {
    Winter winter;
    winter.balls.Add({600, 1000}, 50);
    winter.balls.Add({1000, 1000}, 36);
    winter.pointer = {1000, 964};
    winter.Run(0.5f);
    CHECK(!winter.balls.Lift({1300, 964}));
    CHECK(winter.balls.Lift({1000, 964}));
    for (int i = 0; i <= 40; ++i) {
        const float t = static_cast<float>(i) / 40.0f;
        winter.pointer = {1000 - 390 * t, 964 - 160 * t};
        winter.balls.Carry(winter.pointer);
        winter.Run(1.0f / 60.0f);
    }
    winter.Run(0.3f);
    winter.balls.Release();
    winter.Run(1.5f);
    CHECK(winter.Alive().size() == 1 && winter.Alive()[0].balls == 2);

    // Nothing below: whatever stood on a window falls down and leaves.
    winter.ledges[0].solid = false;
    winter.Run(3.0f);
    CHECK(winter.Alive().empty());
}

void SnowmenAreTakenApartFromTheTop() {
    Winter winter;
    const SnowBody whole = winter.Stack({50, 38, 28})[0];
    CHECK(winter.balls.Lift(whole.Center(2)));
    winter.balls.Carry({whole.base.x + 300, whole.Center(2).y});
    winter.Run(0.5f);
    winter.balls.Release();
    winter.Run(1.5f);
    CHECK(winter.Alive().size() == 2);
    for (const auto& body : winter.Alive()) {
        CHECK(body.balls == (body.radii[0] > 40.0f ? 2u : 1u));
    }

    // Letting go of the head at once puts it back.
    const SnowBody again = winter.Stack({50, 38, 28})[0];
    CHECK(winter.balls.Lift(again.Center(2)));
    winter.balls.Release();
    winter.Run(1.0f);
    CHECK(winter.Alive().size() == 1 && winter.Alive()[0].balls == 3);

    // A click on a lower ball leaves it in place, but pulling it brings everything down.
    CHECK(winter.balls.Lift(again.Center(0)));
    winter.balls.Release();
    winter.Run(0.5f);
    CHECK(winter.Alive()[0].balls == 3);
    CHECK(winter.balls.Lift(again.Center(1)));
    winter.balls.Carry({again.base.x + 40, again.Center(1).y});
    winter.Run(0.5f);
    CHECK(winter.Alive().size() == 1 && winter.Alive()[0].IsHeap());
    CHECK(!winter.balls.Carrying());
}

void ClickedSnowmenThrow() {
    const auto flying = [](const Winter& winter) {
        const auto& thrown = winter.balls.Thrown();
        return std::count_if(thrown.begin(), thrown.end(), [](const ThrownBall& ball) { return ball.alive; });
    };
    const auto click = [](Winter& winter, const SnowBody& snowman) {
        CHECK(winter.balls.Lift(snowman.Center(1)));
        winter.balls.Release();
    };

    // The balls come down at different places on both sides and dissolve.
    Winter winter;
    const SnowBody snowman = winter.Stack({50, 38, 28})[0];
    float left = snowman.base.x, right = snowman.base.x;
    for (int i = 0; i < 12; ++i) {
        click(winter, snowman);
        winter.Run(0.3f);
        CHECK(flying(winter) == 1);
        float last = 0.0f;
        for (int step = 0; step < 240 && flying(winter) > 0; ++step) {
            for (const auto& ball : winter.balls.Thrown()) {
                last = ball.alive ? ball.position.x : last;
            }
            winter.Run(1.0f / 60.0f);
        }
        CHECK(flying(winter) == 0);
        CHECK(std::fabs(last - snowman.base.x) > 200.0f && std::fabs(last - snowman.base.x) < 1300.0f);
        left = std::min(left, last);
        right = std::max(right, last);
        winter.Run(0.5f);
    }
    CHECK(left < snowman.base.x - 250.0f && right > snowman.base.x + 250.0f);
    CHECK(winter.Alive().size() == 1 && winter.Alive()[0].balls == 3);

    // Restless clicking never fills the air.
    for (int i = 0; i < 200; ++i) {
        click(winter, snowman);
        winter.Run(0.05f);
        CHECK(flying(winter) <= static_cast<std::ptrdiff_t>(Snowballs::kMostThrown));
    }

    // Whatever is hit reacts, and a snowman stays whole.
    bool rolled = false, shaken = false;
    Winter target;
    const SnowBody thrower = target.Stack({50, 38})[0];
    for (const float x : {1150.0f, 1850.0f}) {
        for (const float radius : {46.0f, 36.0f}) {
            target.balls.Add({x, 600}, radius);
            target.Run(1.5f);
        }
        for (int i = 1; i < 5; ++i) {
            target.balls.Add({x + std::copysign(130.0f * static_cast<float>(i), x - 1500.0f), 1000}, 40);
        }
    }
    target.Run(2.0f);
    for (int i = 0; i < 16; ++i) {
        click(target, thrower);
        for (int step = 0; step < 90; ++step) {
            target.Run(1.0f / 60.0f);
            for (const auto& body : target.Alive()) {
                rolled = rolled || (body.balls == 1 && std::fabs(body.velocity.x) > 20.0f);
                shaken = shaken || (body.IsSnowman() && body.swing != 0.0f);
                CHECK(!body.IsHeap());
            }
        }
    }
    CHECK(rolled && shaken);
}

void HeapsAreTakenApart() {
    // Handfuls become balls that are as useful as any other, until nothing is left.
    Winter winter;
    winter.Stack({30, 55});
    CHECK(winter.Alive().size() == 1 && winter.Alive()[0].IsHeap());
    int handfuls = 0;
    for (; handfuls < 10 && winter.Alive()[0].IsHeap(); ++handfuls) {
        const SnowBody heap = winter.Alive()[0];
        const Point grip{heap.base.x, heap.base.y - heap.pile.At(0) * 0.4f};
        CHECK(winter.balls.LiftableAt(grip) != nullptr);
        if (!winter.balls.Lift(grip)) {
            break;
        }
        winter.balls.Carry({500.0f + static_cast<float>(handfuls) * 200.0f, 900});
        winter.Run(0.4f);
        winter.balls.Release();
        winter.Run(1.0f);
    }
    CHECK(handfuls >= 2 && handfuls <= 5);
    for (const auto& body : winter.Alive()) {
        CHECK(body.balls == 1);
    }

    // A few sweeps bring it down: the snow lies on the ground and in the balls.
    Winter other;
    other.Stack({30, 55});
    const SnowBody heap = other.Alive()[0];
    other.Sweep(heap.base.x - 300, heap.base.x + 300, 700);
    const auto after = other.Alive();
    const auto ball = std::find_if(after.begin(), after.end(), [](const SnowBody& body) { return body.balls == 1; });
    CHECK(ball != after.end() && ball->base.x > heap.base.x + 200.0f && ball->radii[0] > 30.0f);
    for (int i = 0; i < 3; ++i) {
        other.Sweep(heap.base.x + 300, heap.base.x - 300, 700);
        other.Sweep(heap.base.x - 300, heap.base.x + 300, 700);
    }
    const auto end = other.Alive();
    CHECK(std::none_of(end.begin(), end.end(), [](const SnowBody& body) { return body.IsHeap(); }));
}

void BallsSinkIntoLooseSnow() {
    const auto depth = [](float from, float speed) {
        Winter winter;
        const SnowBody heap = winter.Stack({60, 58, 50, 45})[0];
        SnowBody* ball = winter.balls.Add({heap.base.x, heap.base.y - heap.pile.At(0) - from}, 30);
        ball->velocity.y = speed;
        winter.Run(1.5f);
        const auto alive = winter.Alive();
        const auto snow = std::find_if(alive.begin(), alive.end(), [](const SnowBody& body) { return body.IsHeap(); });
        const auto lying = std::find_if(alive.begin(), alive.end(), [](const SnowBody& body) { return !body.IsHeap(); });
        CHECK(alive.size() == 2 && lying->grounded);
        return lying->base.y - (snow->base.y - snow->pile.At(lying->base.x - snow->base.x));
    };
    const float gentle = depth(5, 0);
    const float thrown = depth(300, 1700);
    CHECK(gentle > 5.0f && gentle < 20.0f);
    CHECK(thrown > 24.0f && thrown < 45.0f);

    // A thrown ball piles the snow up around it, a rolling one leaves a packed track.
    Winter winter;
    winter.balls.Add({1400, 300}, 40)->velocity.y = 1600;
    winter.Run(0.8f);
    CHECK(winter.Alive().size() == 1 && winter.field.At(1400, 2752) > 1.2f);
    CHECK(winter.Alive()[0].buried > 17.0f);
    winter.Run(0.1f);
    CHECK(winter.Alive()[0].buried < winter.Alive()[0].radii[0]);

    Winter rolling;
    rolling.balls.Add({1000, 1000}, 40)->velocity.x = 900;
    rolling.Run(0.6f);
    CHECK(rolling.field.At(1200, 2752) < 0.8f && rolling.field.At(1200, 2752) > 0.4f);
}

void HeapsCarryBallsAndSnowmen() {
    Winter winter;
    const SnowBody heap = winter.Stack({60, 58, 50, 45})[0];
    winter.balls.Add({heap.base.x, 500}, 34);
    winter.Run(1.5f);
    winter.balls.Add({heap.base.x, 500}, 26);
    winter.Run(1.5f);
    const auto alive = winter.Alive();
    const auto snowman = std::find_if(alive.begin(), alive.end(), [](const SnowBody& body) { return body.IsSnowman(); });
    CHECK(snowman != alive.end() && snowman->base.y < heap.base.y - 40.0f);

    // It comes down with the snow below it.
    for (int i = 0; i < 4; ++i) {
        winter.Sweep(heap.base.x - 300, heap.base.x + 300, 700);
        winter.Sweep(heap.base.x + 300, heap.base.x - 300, 700);
    }
    winter.Run(1.0f);
    const auto after = winter.Alive();
    const auto lowered = std::find_if(after.begin(), after.end(), [](const SnowBody& body) { return body.IsSnowman(); });
    CHECK(lowered != after.end() && lowered->base.y > heap.base.y - 30.0f);
}

void HeapsLookLikeWhatFellDown() {
    const auto collapse = [](std::initializer_list<float> radii, int earlier) {
        Winter winter;
        for (int i = 0; i < earlier; ++i) {
            winter.Stack({25, 45});
        }
        return winter.Stack(radii)[0].pile;
    };
    const SnowPile low = collapse({22, 40}, 0);
    const SnowPile high = collapse({60, 58, 50, 45}, 0);
    CHECK(high.Peak() > low.Peak() * 1.3f && high.Peak() < 260.0f);

    // No two are alike, even when they are made of the same balls.
    const SnowPile other = collapse({60, 58, 50, 45}, 1);
    float difference = 0.0f;
    for (float x = -250.0f; x <= 250.0f; x += 10.0f) {
        difference = std::max(difference, std::fabs(high.At(x) - other.At(x)));
    }
    CHECK(difference > 15.0f);

    // The top is round: next to it the snow is almost as high.
    for (const SnowPile& pile : {low, high, other}) {
        float top = 0.0f;
        for (float x = -400.0f; x <= 400.0f; x += 2.0f) {
            top = pile.At(x) > pile.At(top) ? x : top;
        }
        const float beside = pile.Peak() * 0.2f;
        CHECK(pile.At(top - beside) > pile.Peak() * 0.85f && pile.At(top + beside) > pile.Peak() * 0.85f);
    }
}

void PilesKeepTheirSnow() {
    SnowPile pile;
    pile.Drop(0, 9000);
    pile.Drop(140, 4000);
    for (int i = 0; i < 1500; ++i) {
        pile.Slide();
    }
    CHECK(std::fabs(pile.Volume() - 13000.0f) < 700.0f);
    const float before = pile.Volume();
    const float left = pile.At(-60);
    pile.TakeOut(120, 3000);
    CHECK(std::fabs(before - pile.Volume() - 3000.0f) < 60.0f);
    CHECK(pile.At(-60) > left * 0.9f && pile.At(120) < pile.At(0));
    for (const float height : pile.Heights()) {
        CHECK(height >= 0.0f && std::isfinite(height));
    }
}

void ManyBallsStayInOrder() {
    Winter winter;
    for (int i = 0; i < 400; ++i) {
        const float at = static_cast<float>(i * 397 % 2700);
        if (SnowBody* ball = winter.balls.Add({at, 700}, 13.0f + static_cast<float>(i * 31 % 50))) {
            ball->velocity = {static_cast<float>(i * 733 % 4000 - 2000), static_cast<float>(i * 211 % 900 - 450)};
        }
        winter.Run(0.1f);
        for (const auto& body : winter.Alive()) {
            CHECK(std::isfinite(body.base.x) && std::isfinite(body.base.y) && std::isfinite(body.radii[0]));
            CHECK(body.base.x >= 0.0f && body.base.x <= 2752.0f && body.base.y <= 1001.0f);
        }
    }
}

void SettingsSurviveRoundTrip() {
    Settings original;
    original.language = Language::Arabic;
    original.displayName = L"\u0639\u0645\u0631 = Omar";
    original.accent = 3;
    original.frameRate = 30;
    original.winter = true;
    original.musicLeft = -120;
    original.musicTop = 77;
    original.snowfall = 35;
    original.snowballs = false;
    original.pausePolicy = PausePolicy::WhenCovered;
    original.showSeconds = true;
    CHECK(ParseSettings(SerializeSettings(original)) == original);
}

void DamagedSettingsFallBack() {
    CHECK(ParseSettings("") == Settings{});
    CHECK(ParseSettings("no separator\n=\n==\nunknown=5\n") == Settings{});
    CHECK(ParseSettings("motion=abc\nglow=12x\n") == Settings{});
    CHECK(ParseSettings("accent=99999999999999999999") == Settings{});

    Settings defaults;
    defaults.displayName = L"Sara";
    CHECK(ParseSettings("motion=40", defaults).displayName == L"Sara");

    const auto clamped = ParseSettings("accent=400\r\nmotion=-7\r\nframe_rate=47\r\nlanguage=9");
    CHECK(clamped.accent == static_cast<int>(kAccents.size()) - 1);
    CHECK(clamped.motion == 0);
    CHECK(clamped.frameRate == 60 || clamped.frameRate == 30);
    CHECK(clamped.language == Language::Arabic);
}

void NamesAreSanitized() {
    CHECK(SanitizeName(L"  Eng.\n Omar\t ", 24) == L"Eng. Omar");
    CHECK(SanitizeName(L"   ", 24).empty());
    CHECK(SanitizeName(L"abcdef", 3) == L"abc");
    CHECK(SanitizeName(L"ab\xD83D\xDE00", 3) == L"ab");
}

void EveryStringIsTranslated() {
    for (int i = 0; i < static_cast<int>(Str::Count); ++i) {
        for (const auto language : {Language::English, Language::Arabic}) {
            const wchar_t* text = Text(static_cast<Str>(i), language);
            CHECK(text && std::wcslen(text) > 0);
            for (const wchar_t* c = text; c && *c; ++c) {
                const bool diacritic = *c >= 0x064B && *c <= 0x0652;
                CHECK(!diacritic);
            }
        }
    }
}

void TextFitsItsBox() {
    const TextOutliner outliner;
    const Box box{100, 50, 400, 80};
    for (const wchar_t* text : {L"Eng. Omar", L"WWWWWWWWWWWWWWWWWWWWWWWW", L"\u0627\u0644\u0623\u0631\u0628\u0639\u0627\u0621"}) {
        const auto ink = outliner.OutlineInBox(text, 120, box).Bounds();
        CHECK(ink.width > 0 && ink.height > 0);
        CHECK(ink.left >= box.left - 0.5f && ink.Right() <= box.Right() + 0.5f);
        CHECK(ink.top >= box.top - 0.5f && ink.Bottom() <= box.Bottom() + 0.5f);
    }
    CHECK(outliner.OutlineInBox(L"", 120, box).contours.empty());
}

void EssentialAreaIsAlwaysVisible() {
    constexpr float kSizes[][2] = {{1920, 1080}, {1920, 1200}, {2560, 1440}, {3440, 1440}, {5120, 1440},
                                   {1280, 1024}, {1080, 1920}, {1366, 768},  {800, 600}};
    for (const auto& [width, height] : kSizes) {
        const auto [scale, offset] = layout::FitArtwork(width, height);
        const auto& area = layout::kEssential;
        CHECK(area.left * scale + offset.x >= -0.5f && area.Right() * scale + offset.x <= width + 0.5f);
        CHECK(area.top * scale + offset.y >= -0.5f && area.Bottom() * scale + offset.y <= height + 0.5f);
    }
}

}  // namespace

int main() {
    BeatsStandOutAtAnyVolume();
    SpectrumFindsTheNote();
    TrackPositionStopsAtTheEnd();
    CrystalEdgesRunFromLeftToRight();
    PushedSnowHeapsUpAheadAndReturns();
    RolledSnowBecomesAGrowingBall();
    SmallMovementsDoNotMakeBalls();
    BallsStackIntoSnowmenAndHeaps();
    AnUnsteadyHandRollsABall();
    ThePointerOnlyGivesABallSpeed();
    QuickHandsNeitherTearNorPass();
    RestlessMovementsOnlyBrushTheSnow();
    SmallBallsMeltWhenTheyAreLeftAlone();
    BallsPassTheirMomentumOn();
    OnlyAThrowBringsASnowmanDown();
    BallsAreLiftedAndDropped();
    SnowmenAreTakenApartFromTheTop();
    ClickedSnowmenThrow();
    HeapsAreTakenApart();
    BallsSinkIntoLooseSnow();
    HeapsCarryBallsAndSnowmen();
    HeapsLookLikeWhatFellDown();
    PilesKeepTheirSnow();
    ManyBallsStayInOrder();
    SettingsSurviveRoundTrip();
    DamagedSettingsFallBack();
    NamesAreSanitized();
    EveryStringIsTranslated();
    TextFitsItsBox();
    EssentialAreaIsAlwaysVisible();
    std::printf("%s\n", g_failures == 0 ? "All tests passed" : "Tests failed");
    return g_failures == 0 ? 0 : 1;
}
