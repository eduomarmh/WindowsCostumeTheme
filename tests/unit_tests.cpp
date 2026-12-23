#include "core/Settings.h"
#include "core/Strings.h"
#include "core/Text.h"
#include "render/SceneLayout.h"
#include "render/SnowField.h"
#include "render/TextOutliner.h"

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
