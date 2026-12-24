#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <string>
#include <string_view>

namespace costume {

enum class Language : int { English, Arabic };
enum class PausePolicy : int { DesktopOnly, WhenCovered };

struct Rgb {
    float r, g, b;
};

// Accents replace the cyan energy of the artwork, so each one keeps a strong dominant channel.
inline constexpr std::array<Rgb, 6> kAccents{{
    {0.00f, 1.00f, 1.00f},
    {0.16f, 0.52f, 1.00f},
    {0.62f, 0.32f, 1.00f},
    {1.00f, 0.24f, 0.56f},
    {1.00f, 0.55f, 0.12f},
    {0.24f, 1.00f, 0.46f},
}};

inline constexpr std::array<int, 3> kFrameRates{30, 60, 120};
inline constexpr std::size_t kMaxNameLength = 24;

// Upper left corner of the music card in units of the artwork. Below the clock by default.
inline constexpr int kDefaultMusicLeft = 2196;
inline constexpr int kDefaultMusicTop = 428;
inline constexpr int kMusicPositionLimit = 8000;

struct Settings {
    Language language = Language::English;
    bool wallpaperEnabled = true;
    bool allDisplays = true;

    std::wstring displayName = L"Your Name";
    bool showName = true;

    bool showClock = true;
    bool showDate = true;
    bool use24Hour = false;
    bool showSeconds = false;
    Language clockLanguage = Language::English;

    int accent = 0;
    int motion = 100;
    int glow = 100;
    int particles = 100;
    bool pointerParallax = true;
    bool soundReactive = true;
    bool showMusic = true;
    int musicLeft = kDefaultMusicLeft;
    int musicTop = kDefaultMusicTop;
    bool winter = false;
    int snowfall = 60;
    bool snowballs = true;
    bool showIconButton = true;

    int frameRate = 60;
    PausePolicy pausePolicy = PausePolicy::DesktopOnly;
    bool pauseOnBattery = false;

    bool operator==(const Settings&) const = default;
};

std::string SerializeSettings(const Settings& settings);

// Keys that are missing keep the value of defaults. Unknown keys are ignored and out-of-range values are clamped,
// so a damaged file never blocks startup.
Settings ParseSettings(std::string_view text, Settings defaults = {});

class SettingsStore {
public:
    explicit SettingsStore(std::filesystem::path file) : file_(std::move(file)) {}

    static std::filesystem::path DefaultPath();

    Settings Load(const Settings& defaults = {}) const;
    bool Save(const Settings& settings) const;

private:
    std::filesystem::path file_;
};

}  // namespace costume
