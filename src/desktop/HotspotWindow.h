#pragma once

#include "core/Win.h"

#include <functional>

namespace costume {

// Invisible click target. The wallpaper sits below the icon view and never receives mouse input itself,
// so the button artwork is drawn by the renderer and this window only reports the interaction.
class HotspotWindow {
public:
    struct Callbacks {
        std::function<void()> clicked;
        std::function<void(bool hovered)> hoverChanged;
    };

    explicit HotspotWindow(Callbacks callbacks) : callbacks_(std::move(callbacks)) {}
    ~HotspotWindow() { Destroy(); }

    HotspotWindow(const HotspotWindow&) = delete;
    HotspotWindow& operator=(const HotspotWindow&) = delete;

    bool Create();
    void Destroy() noexcept;

    // Call once the window is attached. Windows caches a value that is set earlier, ignores the repeated call
    // and then draws the window as an opaque rectangle.
    bool MakeInvisible() const noexcept;

    HWND Handle() const noexcept { return window_; }

private:
    static LRESULT CALLBACK WindowProc(HWND, UINT, WPARAM, LPARAM);
    LRESULT Handle(UINT message, WPARAM wParam, LPARAM lParam);
    void SetHovered(bool hovered);

    Callbacks callbacks_;
    HWND window_ = nullptr;
    bool hovered_ = false;
    bool pressed_ = false;
};

}  // namespace costume
