#include "audio/BeatTracker.h"
#include "core/Settings.h"
#include "core/Strings.h"
#include "core/Text.h"
#include "media/Track.h"
#include "render/Crystal.h"
#include "render/SceneLayout.h"
#include "render/SnowField.h"
#include "render/TextOutliner.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cwchar>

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
    SettingsSurviveRoundTrip();
    DamagedSettingsFallBack();
    NamesAreSanitized();
    EveryStringIsTranslated();
    TextFitsItsBox();
    EssentialAreaIsAlwaysVisible();
    std::printf("%s\n", g_failures == 0 ? "All tests passed" : "Tests failed");
    return g_failures == 0 ? 0 : 1;
}
