#include "desktop/DesktopHost.h"

#include <cwchar>

namespace costume {
namespace {

// Undocumented Progman message that makes the shell create a separate layer for the wallpaper.
constexpr UINT kSpawnWallpaperLayer = 0x052C;
constexpr UINT kShellTimeoutMs = 1000;

bool HasClass(HWND window, const wchar_t* expected) noexcept {
    wchar_t name[64]{};
    return GetClassNameW(window, name, ARRAYSIZE(name)) > 0 && std::wcscmp(name, expected) == 0;
}

struct ShellSearch {
    HWND iconView = nullptr;
    HWND wallpaperLayer = nullptr;
};

BOOL CALLBACK FindSplitLayers(HWND window, LPARAM param) {
    auto& search = *reinterpret_cast<ShellSearch*>(param);
    const HWND iconView = FindWindowExW(window, nullptr, L"SHELLDLL_DefView", nullptr);
    if (!iconView) {
        return TRUE;
    }
    search.iconView = iconView;
    search.wallpaperLayer = FindWindowExW(nullptr, window, L"WorkerW", nullptr);
    return FALSE;
}

bool Attach(HWND window, HWND parent, HWND insertAfter, const RECT& screenRect) {
    const auto style = GetWindowLongPtrW(window, GWL_STYLE);
    SetWindowLongPtrW(window, GWL_STYLE, (style & ~static_cast<LONG_PTR>(WS_POPUP)) | WS_CHILD);
    if (!SetParent(window, parent)) {
        return false;
    }
    RECT local = screenRect;
    MapWindowPoints(HWND_DESKTOP, parent, reinterpret_cast<POINT*>(&local), 2);
    return SetWindowPos(window, insertAfter, local.left, local.top, local.right - local.left,
                        local.bottom - local.top, SWP_NOACTIVATE | SWP_SHOWWINDOW) != 0;
}

}  // namespace

bool DesktopHost::Locate() {
    *this = {};
    progman_ = FindWindowW(L"Progman", nullptr);
    if (!progman_) {
        return false;
    }

    DWORD_PTR ignored = 0;
    SendMessageTimeoutW(progman_, kSpawnWallpaperLayer, 0xD, 0x1, SMTO_ABORTIFHUNG, kShellTimeoutMs, &ignored);

    // Windows 11 24H2 keeps both layers as children of Progman and composes them with per-pixel alpha.
    layeredShell_ = (GetWindowLongPtrW(progman_, GWL_EXSTYLE) & WS_EX_NOREDIRECTIONBITMAP) != 0;
    if (layeredShell_) {
        iconView_ = FindWindowExW(progman_, nullptr, L"SHELLDLL_DefView", nullptr);
        wallpaperLayer_ = FindWindowExW(progman_, nullptr, L"WorkerW", nullptr);
        return iconView_ != nullptr;
    }

    ShellSearch search;
    EnumWindows(FindSplitLayers, reinterpret_cast<LPARAM>(&search));
    iconView_ = search.iconView;
    wallpaperLayer_ = search.wallpaperLayer;
    return iconView_ && wallpaperLayer_;
}

bool DesktopHost::AttachWallpaper(HWND window, const RECT& screenRect) const {
    if (!layeredShell_) {
        return Attach(window, wallpaperLayer_, HWND_TOP, screenRect);
    }
    if (!Attach(window, progman_, iconView_, screenRect)) {
        return false;
    }
    if (wallpaperLayer_) {
        SetWindowPos(wallpaperLayer_, window, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE);
    }
    return true;
}

bool DesktopHost::AttachOverlay(HWND window, const RECT& screenRect) const {
    return Attach(window, GetParent(iconView_), HWND_TOP, screenRect);
}

void DesktopHost::RepaintDesktop() const {
    const HWND target = wallpaperLayer_ ? wallpaperLayer_ : progman_;
    if (target) {
        RedrawWindow(target, nullptr, nullptr, RDW_INVALIDATE | RDW_ERASE | RDW_ALLCHILDREN);
    }
}

bool DesktopHost::IsDesktopWindow(HWND window) noexcept {
    return window && (HasClass(window, L"Progman") || HasClass(window, L"WorkerW"));
}

bool DesktopHost::IsTaskbar(HWND window) noexcept {
    return window && (HasClass(window, L"Shell_TrayWnd") || HasClass(window, L"Shell_SecondaryTrayWnd"));
}

}  // namespace costume
