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
    windowClass.hCursor = LoadCursorW(nullptr, IDC_HAND);
    windowClass.hbrBackground = static_cast<HBRUSH>(GetStockObject(BLACK_BRUSH));
    windowClass.lpszClassName = kClassName;
    RegisterClassExW(&windowClass);

    window_ = CreateWindowExW(WS_EX_LAYERED | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, kClassName, L"", WS_POPUP, 0, 0, 1,
                              1, nullptr, nullptr, instance, this);
    return window_ && MakeInvisible();
}

bool HotspotWindow::MakeInvisible() const noexcept {
    return SetLayeredWindowAttributes(window_, 0, kHitTestAlpha, LWA_ALPHA) != 0;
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
        callbacks_.hoverChanged(hovered);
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
    switch (message) {
        case WM_MOUSEACTIVATE:
            return MA_NOACTIVATE;
        case WM_MOUSEMOVE: {
            TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, window_, 0};
            TrackMouseEvent(&track);
            SetHovered(true);
            return 0;
        }
        case WM_MOUSELEAVE:
            pressed_ = false;
            SetHovered(false);
            return 0;
        case WM_LBUTTONDOWN:
            pressed_ = true;
            return 0;
        case WM_LBUTTONUP:
            if (pressed_) {
                pressed_ = false;
                callbacks_.clicked();
            }
            return 0;
        default:
            return DefWindowProcW(window_, message, wParam, lParam);
    }
}

}  // namespace costume
