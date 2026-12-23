#include "desktop/AppWindows.h"

#include "desktop/DesktopHost.h"

#include <dwmapi.h>

namespace costume {
namespace {

bool IsCloaked(HWND window) {
    DWORD cloaked = 0;
    return SUCCEEDED(DwmGetWindowAttribute(window, DWMWA_CLOAKED, &cloaked, sizeof(cloaked))) && cloaked != 0;
}

struct FloatingSearch {
    HMONITOR display;
    std::size_t limit;
    std::vector<HWND> found;
};

BOOL CALLBACK CollectFloating(HWND window, LPARAM param) {
    auto& search = *reinterpret_cast<FloatingSearch*>(param);
    if (IsApplicationWindow(window) && MonitorFromWindow(window, MONITOR_DEFAULTTONULL) == search.display &&
        FloatingFrame(window)) {
        search.found.push_back(window);
    }
    return search.found.size() < search.limit;
}

}  // namespace

bool IsApplicationWindow(HWND window) {
    if (!IsWindowVisible(window) || IsIconic(window) || DesktopHost::IsDesktopWindow(window)) {
        return false;
    }
    constexpr LONG_PTR kUtilityStyles = WS_EX_TOOLWINDOW | WS_EX_TRANSPARENT | WS_EX_NOACTIVATE;
    const auto extended = GetWindowLongPtrW(window, GWL_EXSTYLE);
    if (extended & kUtilityStyles) {
        return false;
    }
    // Performance overlays, launchers and screen assistants keep see-through layers above the desktop.
    const bool framed = (GetWindowLongPtrW(window, GWL_STYLE) & WS_CAPTION) == WS_CAPTION;
    if ((extended & WS_EX_LAYERED) && (!framed || (extended & WS_EX_TOPMOST))) {
        return false;
    }
    return !IsCloaked(window);
}

std::optional<RECT> FloatingFrame(HWND window) {
    if (!IsWindowVisible(window) || IsIconic(window) || IsZoomed(window)) {
        return std::nullopt;
    }
    RECT frame{};
    if (FAILED(DwmGetWindowAttribute(window, DWMWA_EXTENDED_FRAME_BOUNDS, &frame, sizeof(frame))) ||
        IsRectEmpty(&frame)) {
        return std::nullopt;
    }
    return frame;
}

std::vector<HWND> FindFloatingWindows(HMONITOR display, std::size_t limit) {
    FloatingSearch search{display, limit, {}};
    EnumWindows(CollectFloating, reinterpret_cast<LPARAM>(&search));
    return std::move(search.found);
}

}  // namespace costume
