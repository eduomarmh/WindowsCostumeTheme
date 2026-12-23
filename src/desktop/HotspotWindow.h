#pragma once

#include "core/Win.h"

#include <functional>

namespace costume {

// Invisible mouse target. The wallpaper sits below the icon view and never receives mouse input itself,
// so the artwork is drawn by the renderer and this window only reports the interaction.
class HotspotWindow {
public:
    // Every callback is optional. Positions are screen coordinates.
    struct Callbacks {
        std::function<void()> clicked;
        std::function<void(bool hovered)> hoverChanged;
        std::function<void(POINT)> pressed;
        std::function<void(POINT)> dragged;
        std::function<void(POINT)> released;
    };

    explicit HotspotWindow(Callbacks callbacks, const wchar_t* cursor = IDC_HAND)
        : callbacks_(std::move(callbacks)), cursor_(LoadCursorW(nullptr, cursor)) {}
    ~HotspotWindow() { Destroy(); }

    HotspotWindow(const HotspotWindow&) = delete;
    HotspotWindow& operator=(const HotspotWindow&) = delete;

    bool Create();
    void Destroy() noexcept;

    // Call once the window is attached. Windows caches a value that is set earlier, ignores the repeated call
    // and then draws the window as an opaque rectangle.
    bool MakeInvisible() const noexcept;

    // Moves an attached window to an area of the screen and lets it receive the mouse or not.
    void Place(const RECT& screenRect, bool enabled) const noexcept;

    HWND Handle() const noexcept { return window_; }

private:
    static LRESULT CALLBACK WindowProc(HWND, UINT, WPARAM, LPARAM);
    LRESULT Handle(UINT message, WPARAM wParam, LPARAM lParam);
    void SetHovered(bool hovered);
    void Release(POINT position);

    Callbacks callbacks_;
    HCURSOR cursor_;
    HWND window_ = nullptr;
    bool hovered_ = false;
    bool pressed_ = false;
};

}  // namespace costume
