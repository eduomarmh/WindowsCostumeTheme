#include "desktop/ActivityMonitor.h"

#include "desktop/DesktopHost.h"

#include <dwmapi.h>
#include <wtsapi32.h>

namespace costume {
namespace {

// {6FE69556-704A-47A0-8F24-C28D936FDA47}, declared here because not every SDK exports the symbol.
constexpr GUID kConsoleDisplayState{0x6fe69556, 0x704a, 0x47a0, {0x8f, 0x24, 0xc2, 0x8d, 0x93, 0x6f, 0xda, 0x47}};

// WinEvent callbacks carry no user pointer, and only one monitor exists per process.
HWND g_target = nullptr;
UINT g_message = 0;

bool IsCloaked(HWND window) {
    DWORD cloaked = 0;
    return SUCCEEDED(DwmGetWindowAttribute(window, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) && cloaked != 0;
}

bool IsApplicationWindow(HWND window) {
    if (!IsWindowVisible(window) || IsIconic(window) || DesktopHost::IsDesktopWindow(window)) {
        return false;
    }
    constexpr LONG_PTR kUtilityStyles = WS_EX_TOOLWINDOW | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE;
    const auto extended = GetWindowLongPtrW(window, GWL_EXSTYLE);
    if (extended & kUtilityStyles) {
        return false;
    }
    // Performance overlays and launchers keep invisible frameless layers above the desktop.
    const bool framed = (GetWindowLongPtrW(window, GWL_STYLE) & WS_CAPTION) == WS_CAPTION;
    if (!framed && (extended & WS_EX_LAYERED)) {
        return false;
    }
    DWORD process = 0;
    GetWindowThreadProcessId(window, &process);
    return process != GetCurrentProcessId() && !IsCloaked(window);
}

struct ScreenScan {
    HMONITOR monitor = nullptr;
    HRGN visible = nullptr;  // What the windows above leave of the desktop.
    bool anyWindow = false;
    bool covered = false;
};

BOOL CALLBACK ScanWindow(HWND window, LPARAM param) {
    auto& scan = *reinterpret_cast<ScreenScan*>(param);
    if (!IsApplicationWindow(window) || MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST) != scan.monitor) {
        return TRUE;
    }
    RECT rect{};
    GetWindowRect(window, &rect);
    if (IsRectEmpty(&rect)) {
        return TRUE;
    }
    scan.anyWindow = true;
    const HRGN region = CreateRectRgnIndirect(&rect);
    scan.covered = CombineRgn(scan.visible, scan.visible, region, RGN_DIFF) == NULLREGION;
    DeleteObject(region);
    return scan.covered ? FALSE : TRUE;
}

ScreenScan ScanDisplay(HMONITOR monitor) {
    ScreenScan scan;
    scan.monitor = monitor;
    MONITORINFO info{};
    info.cbSize = sizeof(info);
    GetMonitorInfoW(scan.monitor, &info);
    scan.visible = CreateRectRgnIndirect(&info.rcWork);
    EnumWindows(ScanWindow, reinterpret_cast<LPARAM>(&scan));
    DeleteObject(scan.visible);
    scan.visible = nullptr;
    return scan;
}

bool OnBattery() {
    SYSTEM_POWER_STATUS status{};
    return GetSystemPowerStatus(&status) && status.ACLineStatus == 0;
}

}  // namespace

bool ActivityMonitor::DesktopHasFocus() {
    const HWND foreground = GetForegroundWindow();
    if (DesktopHost::IsDesktopWindow(foreground)) {
        return true;
    }
    // Our own settings window counts, so changes can be watched live.
    DWORD process = 0;
    GetWindowThreadProcessId(foreground, &process);
    return process == GetCurrentProcessId();
}

ActivityMonitor::ActivityMonitor(HWND notifyWindow, UINT changeMessage) : notifyWindow_(notifyWindow) {
    g_target = notifyWindow;
    g_message = changeMessage;

    constexpr DWORD kFlags = WINEVENT_OUTOFCONTEXT | WINEVENT_SKIPOWNPROCESS;
    const auto hook = [](DWORD first, DWORD last) {
        return SetWinEventHook(first, last, nullptr, OnShellEvent, 0, 0, kFlags);
    };
    hooks_ = {hook(EVENT_SYSTEM_FOREGROUND, EVENT_SYSTEM_FOREGROUND),
              hook(EVENT_SYSTEM_MOVESIZEEND, EVENT_SYSTEM_MOVESIZEEND),
              hook(EVENT_SYSTEM_MINIMIZESTART, EVENT_SYSTEM_MINIMIZEEND)};

    displayNotification_ =
        RegisterPowerSettingNotification(notifyWindow, &kConsoleDisplayState, DEVICE_NOTIFY_WINDOW_HANDLE);
    WTSRegisterSessionNotification(notifyWindow, NOTIFY_FOR_THIS_SESSION);
}

ActivityMonitor::~ActivityMonitor() {
    for (const HWINEVENTHOOK hook : hooks_) {
        if (hook) {
            UnhookWinEvent(hook);
        }
    }
    if (displayNotification_) {
        UnregisterPowerSettingNotification(displayNotification_);
    }
    WTSUnRegisterSessionNotification(notifyWindow_);
    g_target = nullptr;
}

void CALLBACK ActivityMonitor::OnShellEvent(HWINEVENTHOOK, DWORD, HWND, LONG object, LONG, DWORD, DWORD) {
    if (object == OBJID_WINDOW && g_target) {
        PostMessageW(g_target, g_message, 0, 0);
    }
}

Activity ActivityMonitor::Evaluate(const Settings& settings, HMONITOR display) const {
    if (!ScreenVisible()) {
        return Activity::Suspended;
    }

    const auto scan = ScanDisplay(display);
    if (scan.covered) {
        return Activity::Suspended;
    }
    if (settings.pauseOnBattery && OnBattery()) {
        return Activity::Idle;
    }
    if (settings.pausePolicy == PausePolicy::WhenCovered) {
        return Activity::Running;
    }
    return !scan.anyWindow || DesktopHasFocus() ? Activity::Running : Activity::Idle;
}

bool ActivityMonitor::HandleMessage(UINT message, WPARAM wParam, LPARAM lParam) {
    if (message == WM_WTSSESSION_CHANGE) {
        if (wParam == WTS_SESSION_LOCK) {
            sessionLocked_ = true;
        } else if (wParam == WTS_SESSION_UNLOCK) {
            sessionLocked_ = false;
        }
        return true;
    }
    if (message != WM_POWERBROADCAST) {
        return false;
    }
    if (wParam == PBT_POWERSETTINGCHANGE) {
        const auto& setting = *reinterpret_cast<const POWERBROADCAST_SETTING*>(lParam);
        if (IsEqualGUID(setting.PowerSetting, kConsoleDisplayState)) {
            displayOn_ = setting.Data[0] != 0;
        }
    }
    return true;
}

}  // namespace costume
