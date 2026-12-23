#pragma once

#include "core/Settings.h"
#include "core/Win.h"

#include <array>

namespace costume {

enum class Activity {
    Running,    // Full animation.
    Idle,       // Still image; only the clock is refreshed.
    Suspended,  // Nobody can see the screen, so nothing is drawn.
};

// Decides when the wallpaper may animate. State changes arrive as events, there is no polling loop.
class ActivityMonitor {
public:
    // The notify window receives changeMessage whenever the answer of Evaluate may have changed.
    ActivityMonitor(HWND notifyWindow, UINT changeMessage);
    ~ActivityMonitor();

    ActivityMonitor(const ActivityMonitor&) = delete;
    ActivityMonitor& operator=(const ActivityMonitor&) = delete;

    Activity Evaluate(const Settings& settings, HMONITOR display) const;

    static bool DesktopHasFocus();

    // False while the session is locked or the displays are asleep.
    bool ScreenVisible() const noexcept { return displayOn_ && !sessionLocked_; }

    // Feeds WM_POWERBROADCAST and WM_WTSSESSION_CHANGE. Returns true when the state may have changed.
    bool HandleMessage(UINT message, WPARAM wParam, LPARAM lParam);

private:
    static void CALLBACK OnShellEvent(HWINEVENTHOOK, DWORD, HWND, LONG object, LONG, DWORD, DWORD);

    HWND notifyWindow_;
    std::array<HWINEVENTHOOK, 3> hooks_{};
    HPOWERNOTIFY displayNotification_ = nullptr;
    bool displayOn_ = true;
    bool sessionLocked_ = false;
};

}  // namespace costume
