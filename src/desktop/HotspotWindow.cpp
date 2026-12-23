#include "desktop/HotspotWindow.h"

namespace costume {
namespace {

constexpr wchar_t kClassName[] = L"CostumeThemeHotspot";

// Fully transparent layered windows let clicks through; the lowest visible alpha keeps them.
constexpr BYTE kHitTestAlpha = 1;

}  // namespace

bool HotspotWindow::Create() {
    const HINSTANCE instance = GetModuleHandleW(nullptr);
    WNDCLASSEXW windowClass{};
    windowClass.cbSize = sizeof(windowClass);
    windowClass.lpfnWndProc = WindowProc;
    windowClass.hInstance = instance;
    windowClass.hbrBackground = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
    windowClass.lpszClassName = kClassName;
    RegisterClassExW(&windowClass);

    window_ = CreateWindowExW(WS_EX_LAYERED | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, kClassName, L"", WS_POPUP, 0, 0, 1,
                              1, nullptr, nullptr, instance, this);
    return window_ != nullptr;
}

bool HotspotWindow::MakeInvisible() const noexcept {
    return SetLayeredWindowAttributes(window_, 0, kHitTestAlpha, LWA_ALPHA) != 0;
}

void HotspotWindow::Place(const RECT& screenRect, bool enabled) const noexcept {
    RECT local = screenRect;
    MapWindowPoints(HWND_DESKTOP, GetParent(window_), reinterpret_cast<POINT*>(&local), 2);
    SetWindowPos(window_, nullptr, local.left, local.top, local.right - local.left, local.bottom - local.top,
                 SWP_NOACTIVATE | SWP_NOZORDER | SWP_NOOWNERZORDER | (enabled ? SWP_SHOWWINDOW : SWP_HIDEWINDOW));
}

void HotspotWindow::Destroy() noexcept {
    if (window_) {
        DestroyWindow(window_);
        window_ = nullptr;
    }
    hovered_ = false;
    pressed_ = false;
}

void HotspotWindow::SetHovered(bool hovered) {
    if (hovered_ != hovered) {
        hovered_ = hovered;
        if (callbacks_.hoverChanged) {
            callbacks_.hoverChanged(hovered);
        }
    }
}

void HotspotWindow::Release(POINT position) {
    if (!pressed_) {
        return;
    }
    pressed_ = false;
    if (GetCapture() == window_) {
        ReleaseCapture();
    }
    if (callbacks_.released) {
        callbacks_.released(position);
    }
}

LRESULT CALLBACK HotspotWindow::WindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    if (message == WM_NCCREATE) {
        const auto* create = reinterpret_cast<const CREATESTRUCTW*>(lParam);
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(create->lpCreateParams));
    }
    auto* self = reinterpret_cast<HotspotWindow*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    if (message == WM_NCDESTROY && self) {
        SetWindowLongPtrW(window, GWLP_USERDATA, 0);
        self->window_ = nullptr;
    }
    return self && self->window_ ? self->Handle(message, wParam, lParam)
                                 : DefWindowProcW(window, message, wParam, lParam);
}

LRESULT HotspotWindow::Handle(UINT message, WPARAM wParam, LPARAM lParam) {
    const auto position = [this, lParam] {
        POINT point{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
        ClientToScreen(window_, &point);
        return point;
    };
    switch (message) {
        case WM_MOUSEACTIVATE:
            return MA_NOACTIVATE;
        case WM_SETCURSOR:
            SetCursor(cursor_);
            return TRUE;
        case WM_MOUSEMOVE: {
            TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, window_, 0};
            TrackMouseEvent(&track);
            SetHovered(true);
            if (pressed_ && callbacks_.dragged) {
                callbacks_.dragged(position());
            }
            return 0;
        }
        case WM_MOUSELEAVE:
            // While something is dragged, the mouse may leave the window without letting go.
            if (GetCapture() != window_) {
                pressed_ = false;
            }
            SetHovered(false);
            return 0;
        case WM_LBUTTONDOWN:
            pressed_ = true;
            if (callbacks_.pressed) {
                SetCapture(window_);
                callbacks_.pressed(position());
            }
            return 0;
        case WM_LBUTTONUP: {
            const bool complete = pressed_;
            Release(position());
            if (complete && callbacks_.clicked) {
                callbacks_.clicked();
            }
            return 0;
        }
        case WM_CAPTURECHANGED: {
            POINT cursor{};
            GetCursorPos(&cursor);
            Release(cursor);
            return 0;
        }
        default:
            return DefWindowProcW(window_, message, wParam, lParam);
    }
}

}  // namespace costume
