#include "core/Settings.h"

#include "core/Text.h"
#include "core/Win.h"

#include <shlobj.h>

#include <algorithm>
#include <charconv>
#include <fstream>
#include <iterator>

namespace costume {
namespace {

constexpr std::uintmax_t kMaxFileSize = 64 * 1024;

std::string_view Trim(std::string_view text) {
    constexpr std::string_view kBlank = " \t\r";
    const auto first = text.find_first_not_of(kBlank);
    if (first == std::string_view::npos) {
        return {};
    }
    return text.substr(first, text.find_last_not_of(kBlank) - first + 1);
}

int ReadInt(std::string_view value, int fallback, int low, int high) {
    int parsed = 0;
    const auto [end, error] = std::from_chars(value.data(), value.data() + value.size(), parsed);
    if (error != std::errc{} || end != value.data() + value.size()) {
        return fallback;
    }
    return std::clamp(parsed, low, high);
}

// One table drives both reading and writing, which keeps the two formats from drifting apart.
template <typename Target, typename Visitor>
void VisitFields(Target& s, Visitor&& visit) {
    visit("language", s.language, 0, 1);
    visit("wallpaper_enabled", s.wallpaperEnabled, 0, 1);
    visit("all_displays", s.allDisplays, 0, 1);
    visit("display_name", s.displayName, 0, 0);
    visit("show_name", s.showName, 0, 1);
    visit("show_clock", s.showClock, 0, 1);
    visit("show_date", s.showDate, 0, 1);
    visit("use_24_hour", s.use24Hour, 0, 1);
    visit("show_seconds", s.showSeconds, 0, 1);
    visit("clock_language", s.clockLanguage, 0, 1);
    visit("accent", s.accent, 0, static_cast<int>(kAccents.size()) - 1);
    visit("motion", s.motion, 0, 100);
    visit("glow", s.glow, 0, 100);
    visit("particles", s.particles, 0, 100);
    visit("pointer_parallax", s.pointerParallax, 0, 1);
    visit("sound_reactive", s.soundReactive, 0, 1);
    visit("show_music", s.showMusic, 0, 1);
    visit("music_left", s.musicLeft, -kMusicPositionLimit, kMusicPositionLimit);
    visit("music_top", s.musicTop, -kMusicPositionLimit, kMusicPositionLimit);
    visit("winter", s.winter, 0, 1);
    visit("snowfall", s.snowfall, 0, 100);
    visit("snowballs", s.snowballs, 0, 1);
    visit("show_icon_button", s.showIconButton, 0, 1);
    visit("frame_rate", s.frameRate, kFrameRates.front(), kFrameRates.back());
    visit("pause_policy", s.pausePolicy, 0, 1);
    visit("pause_on_battery", s.pauseOnBattery, 0, 1);
}

struct Writer {
    std::string& out;

    void operator()(std::string_view key, const std::wstring& value, int, int) {
        out.append(key).append("=").append(ToUtf8(value)).append("\n");
    }

    template <typename Value>
    void operator()(std::string_view key, const Value& value, int, int) {
        out.append(key).append("=").append(std::to_string(static_cast<int>(value))).append("\n");
    }
};

struct Reader {
    std::string_view key;
    std::string_view value;

    void operator()(std::string_view name, std::wstring& target, int, int) {
        if (name == key) {
            target = SanitizeName(FromUtf8(value), kMaxNameLength);
        }
    }

    template <typename Value>
    void operator()(std::string_view name, Value& target, int low, int high) {
        if (name == key) {
            target = static_cast<Value>(ReadInt(value, static_cast<int>(target), low, high));
        }
    }
};

int NearestFrameRate(int requested) {
    return *std::min_element(kFrameRates.begin(), kFrameRates.end(), [requested](int a, int b) {
        return std::abs(a - requested) < std::abs(b - requested);
    });
}

}  // namespace

std::string SerializeSettings(const Settings& settings) {
    std::string out;
    VisitFields(settings, Writer{out});
    return out;
}

Settings ParseSettings(std::string_view text, Settings defaults) {
    Settings settings = std::move(defaults);
    while (!text.empty()) {
        const auto lineEnd = text.find('\n');
        const auto line = text.substr(0, lineEnd);
        text.remove_prefix(lineEnd == std::string_view::npos ? text.size() : lineEnd + 1);

        const auto separator = line.find('=');
        if (separator == std::string_view::npos) {
            continue;
        }
        VisitFields(settings, Reader{Trim(line.substr(0, separator)), Trim(line.substr(separator + 1))});
    }
    settings.frameRate = NearestFrameRate(settings.frameRate);
    return settings;
}

std::filesystem::path SettingsStore::DefaultPath() {
    PWSTR folder = nullptr;
    std::filesystem::path path;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, KF_FLAG_CREATE, nullptr, &folder))) {
        path = std::filesystem::path(folder) / L"WindowsCostumeTheme" / L"settings.ini";
    }
    CoTaskMemFree(folder);
    return path;
}

Settings SettingsStore::Load(const Settings& defaults) const {
    std::error_code error;
    const auto size = std::filesystem::file_size(file_, error);
    if (error || size > kMaxFileSize) {
        return defaults;
    }
    std::ifstream stream(file_, std::ios::binary);
    const std::string text{std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>()};
    return ParseSettings(text, defaults);
}

bool SettingsStore::Save(const Settings& settings) const {
    if (file_.empty()) {
        return false;
    }
    std::error_code error;
    std::filesystem::create_directories(file_.parent_path(), error);

    // Write beside the target and swap, so a power cut cannot leave a half-written file.
    auto temporary = file_;
    temporary += L".tmp";
    {
        std::ofstream stream(temporary, std::ios::binary | std::ios::trunc);
        const auto text = SerializeSettings(settings);
        stream.write(text.data(), static_cast<std::streamsize>(text.size()));
        stream.flush();
        if (!stream) {
            return false;
        }
    }
    return MoveFileExW(temporary.c_str(), file_.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
}

}  // namespace costume
