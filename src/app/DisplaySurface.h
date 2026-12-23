#pragma once

#include "app/Timing.h"
#include "app/WallpaperWindow.h"
#include "desktop/ActivityMonitor.h"
#include "desktop/DesktopHost.h"
#include "desktop/Displays.h"
#include "desktop/HotspotWindow.h"

#include <functional>
#include <optional>
#include <vector>

namespace costume {

// The wallpaper of one display: its window, its icon button and its own frame pacing.
class DisplaySurface {
public:
    DisplaySurface(const DisplayInfo& display, std::function<void()> iconButtonClicked);

    // Both functions place the window and start rendering. They return false when the desktop is not ready yet
    // and throw HResultError when the graphics device cannot be used.
    bool StartOnDesktop(const DesktopHost& desktop, const Settings& settings, bool iconsVisible);
    bool StartPreview(const Settings& settings);

    void ApplySettings(const DesktopHost& desktop, const Settings& settings);
    void SetIconsVisible(bool visible);

    // Returns true when the state changed. An idle surface shows a current still image afterwards.
    bool SetActivity(Activity activity);
    // Fewer frames are enough while the user works in another window.
    void SetRelaxed(bool relaxed);

    // Looks for windows that can catch snow. Their positions are followed on every frame.
    void FindSnowLedges();

    Activity State() const noexcept { return activity_; }

    // Draws the next frame of the animation, or refreshes a still image. Both throw when the device is lost.
    void SetTrack(const Track& track);
    // The button of the music card that was clicked since the last call.
    std::optional<MediaCommand> TakeMediaCommand() { return window_.Scene()->TakeMediaCommand(); }

    void DrawNextFrame(const SoundLevels& sound) { Draw(pacer_.Step(), false, sound); }
    void DrawStill() { Draw(0, true, {}); }

    HANDLE FrameReady() const noexcept { return window_.FrameReady(); }
    DWORD FrameMilliseconds() const noexcept { return pacer_.FrameMilliseconds(); }
    bool Alive() const noexcept { return window_.Alive(); }
    const DisplayInfo& Display() const noexcept { return display_; }

private:
    struct SnowyWindow {
        HWND window;
        RECT frame;
        float amount;
    };

    void Begin(const Settings& settings, bool iconsVisible, int taskbarHeight);
    void ConfigurePacer();
    void SettleSnowOnWindows(float seconds);
    void PlaceButton(const DesktopHost& desktop, const Settings& settings);
    void Draw(float deltaSeconds, bool still, const SoundLevels& sound);
    void ReadPointer(FrameInput& input);

    DisplayInfo display_;
    WallpaperWindow window_;
    HotspotWindow button_;
    FramePacer pacer_;
    std::vector<SnowyWindow> snowyWindows_;
    ULONGLONG lastDraw_ = 0;
    int frameRate_ = 0;
    bool relaxed_ = false;
    bool buttonDown_ = false;
    Activity activity_ = Activity::Suspended;
};

}  // namespace costume
