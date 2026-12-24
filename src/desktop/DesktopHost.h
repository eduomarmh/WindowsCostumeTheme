#pragma once

#include "core/Win.h"

namespace costume {

// Locates the shell windows that make up the desktop and places our windows between them.
class DesktopHost {
public:
    // Returns false while the shell is still starting; the caller is expected to retry.
    bool Locate();

    // Puts the window behind the icons and in front of the static wallpaper.
    bool AttachWallpaper(HWND window, const RECT& screenRect) const;

    // Puts the window above the icons, still inside the desktop, so Win+D never hides it.
    bool AttachOverlay(HWND window, const RECT& screenRect) const;

    void RepaintDesktop() const;

    HWND IconView() const noexcept { return iconView_; }

    static bool IsDesktopWindow(HWND window) noexcept;
    static bool IsTaskbar(HWND window) noexcept;

private:
    HWND progman_ = nullptr;
    HWND iconView_ = nullptr;
    HWND wallpaperLayer_ = nullptr;
    bool layeredShell_ = false;
};

}  // namespace costume
