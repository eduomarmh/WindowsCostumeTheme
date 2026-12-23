#pragma once

#include "app/DisplaySurface.h"
#include "app/Timing.h"
#include "audio/SoundMonitor.h"
#include "core/Settings.h"
#include "desktop/ActivityMonitor.h"
#include "desktop/DesktopHost.h"
#include "desktop/DesktopIcons.h"
#include "desktop/TrayIcon.h"
#include "media/MediaMonitor.h"
#include "ui/SettingsWindow.h"

#include <memory>
#include <vector>

namespace costume {

inline constexpr wchar_t kControllerClass[] = L"CostumeThemeController";

// Sent by a second instance to the running one.
enum class RemoteCommand : WPARAM { OpenSettings = 1, Quit = 2 };
UINT RemoteCommandMessage() noexcept;

struct LaunchOptions {
    bool preview = false;       // Draws into a normal window instead of the desktop.
    bool openSettings = false;
    bool atSignIn = false;      // Started by Windows, so the desktop is still busy loading.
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
    bool CreateSurfaces();
    std::vector<DisplayInfo> WantedDisplays() const;
    void OnDisplaysChanged();
    void RetryLater();
    void HandleGraphicsFailure(const char* operation);

    void UpdateActivity();
    void UpdateSources();
    void OnTrackChanged();
    void OnClock();
    void DrawFrame(DisplaySurface& surface);

    // Runs a drawing operation on every surface and recovers when the graphics device fails.
    template <typename Operation>
    bool ForEachSurface(Operation&& operation);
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
    std::vector<std::unique_ptr<DisplaySurface>> surfaces_;
    ClockTimer clock_;
    SoundMonitor sound_;
    std::unique_ptr<ActivityMonitor> monitor_;
    std::unique_ptr<MediaMonitor> media_;
    std::unique_ptr<TrayIcon> tray_;
    std::unique_ptr<ui::SettingsWindow> settingsWindow_;

    ULONGLONG nextActivityCheck_ = 0;
    int graphicsFailures_ = 0;
    bool iconsHiddenByUs_ = false;
    bool quitting_ = false;
};

}  // namespace costume
