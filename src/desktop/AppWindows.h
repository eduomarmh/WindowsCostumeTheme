#pragma once

#include "core/Win.h"

#include <cstddef>
#include <optional>
#include <vector>

namespace costume {

// True for windows the user works in. Overlays, launchers and the desktop itself do not count.
bool IsApplicationWindow(HWND window);

// Visible frame of a window that floats above the desktop, without its invisible resize border.
// Empty when the window is closed, minimized or maximized.
std::optional<RECT> FloatingFrame(HWND window);

// Floating windows on a display, from front to back. Includes the windows of this program.
std::vector<HWND> FindFloatingWindows(HMONITOR display, std::size_t limit);

}  // namespace costume
