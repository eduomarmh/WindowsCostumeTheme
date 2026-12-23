#pragma once

#include "app/Timing.h"
#include "app/WallpaperWindow.h"
#include "core/Settings.h"
#include "desktop/ActivityMonitor.h"
#include "desktop/DesktopHost.h"
#include "desktop/DesktopIcons.h"
#include "desktop/HotspotWindow.h"
#include "desktop/TrayIcon.h"
#include "ui/SettingsWindow.h"

#include <memory>

namespace costume {

inline constexpr wchar_t kControllerClass[] = L"CostumeThemeController";

// Sent by a second instance to the running one.
enum class RemoteCommand : WPARAM { OpenSettings = 1, Quit = 2 };
UINT RemoteCommandMessage() noexcept;

struct LaunchOptions {
    bool preview = false;       // Draws into a normal window instead of the desktop.
    bool openSettings = false;
};

class Application final : private ui::SettingsHost {
public:
    explicit Application(const LaunchOptions& options);
    ~Application() override;

    int Run();

private:
    static LRESULT CALLBACK ControllerProc(HWND, UINT, WPARAM, LPARAM);
    LRESULT Handle(UINT message, WPARAM wParam, LPARAM lParam);

    // ui::SettingsHost
    const Settings& Current() const override { return settings_; }
    void Change(const Settings& settings) override;
    bool IconsVisible() const override { return icons_.Visible(); }
    void SetIconsVisible(bool visible) override;
    void SettingsClosed() override;
    void Quit() override;

    void CreateController();
    void StartWallpaper();
    void StopWallpaper();
    bool AttachToDesktop();
    void PlaceHotspot();
    void RetryLater();
    void HandleGraphicsFailure(const char* operation);

    void UpdateActivity();
    void ConfigurePacer();
    void OnClock();
    void OnFrameDue();
    void DrawFrame(float deltaSeconds);
    void ScheduleClock();

    void OpenSettings();
    void ShowTrayMenu(POINT position);

    LaunchOptions options_;
    SettingsStore store_{SettingsStore::DefaultPath()};
    Settings settings_;

    HWND controller_ = nullptr;
    UINT taskbarCreated_ = 0;
    HICON icon_ = nullptr;

    DesktopHost desktop_;
    DesktopIcons icons_;
    WallpaperWindow wallpaper_;
    HotspotWindow hotspot_;
    ClockTimer clock_;
    FramePacer pacer_;
    std::unique_ptr<ActivityMonitor> monitor_;
    std::unique_ptr<TrayIcon> tray_;
    std::unique_ptr<ui::SettingsWindow> settingsWindow_;

    Activity activity_ = Activity::Suspended;
    int framesUntilCheck_ = 0;
    int graphicsFailures_ = 0;
    bool iconsHiddenByUs_ = false;
    bool quitting_ = false;
};

}  // namespace costume
