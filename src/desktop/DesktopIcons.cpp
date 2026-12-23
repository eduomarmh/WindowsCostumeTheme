#include "desktop/DesktopIcons.h"

namespace costume {
namespace {

constexpr WPARAM kToggleDesktopIcons = 0x7402;
constexpr ULONGLONG kShellDelayMs = 1500;

}  // namespace

bool DesktopIcons::Visible() const noexcept {
    if (GetTickCount64() < requestedUntil_) {
        return requested_;
    }
    const HWND list = FindWindowExW(iconView_, nullptr, L"SysListView32", nullptr);
    return !iconView_ || !list || (GetWindowLongPtrW(list, GWL_STYLE) & WS_VISIBLE) != 0;
}

void DesktopIcons::SetVisible(bool visible) noexcept {
    if (!iconView_ || Visible() == visible) {
        return;
    }
    if (PostMessageW(iconView_, WM_COMMAND, kToggleDesktopIcons, 0)) {
        requested_ = visible;
        requestedUntil_ = GetTickCount64() + kShellDelayMs;
    }
}

}  // namespace costume
