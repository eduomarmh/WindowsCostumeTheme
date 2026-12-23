#include "desktop/DesktopIcons.h"

namespace costume {
namespace {

constexpr WPARAM kToggleDesktopIcons = 0x7402;
constexpr UINT kShellTimeoutMs = 1000;

}  // namespace

bool DesktopIcons::Visible() const noexcept {
    const HWND list = FindWindowExW(iconView_, nullptr, L"SysListView32", nullptr);
    return !iconView_ || !list || (GetWindowLongPtrW(list, GWL_STYLE) & WS_VISIBLE) != 0;
}

void DesktopIcons::SetVisible(bool visible) const noexcept {
    if (!iconView_ || Visible() == visible) {
        return;
    }
    DWORD_PTR ignored = 0;
    SendMessageTimeoutW(iconView_, WM_COMMAND, kToggleDesktopIcons, 0, SMTO_ABORTIFHUNG, kShellTimeoutMs, &ignored);
}

}  // namespace costume
