#include "app/WallpaperWindow.h"

#include "core/Error.h"

namespace costume {
namespace {

constexpr wchar_t kClassName[] = L"CostumeThemeWallpaper";

LRESULT CALLBACK WallpaperProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    switch (message) {
        case WM_NCHITTEST:
            return HTTRANSPARENT;
        case WM_ERASEBKGND:
            return 1;
        case WM_PAINT:
            ValidateRect(window, nullptr);
            return 0;
        default:
            return DefWindowProcW(window, message, wParam, lParam);
    }
}

}  // namespace

bool WallpaperWindow::Create() {
    Destroy();
    const HINSTANCE instance = GetModuleHandleW(nullptr);
    WNDCLASSEXW windowClass{};
    windowClass.cbSize = sizeof(windowClass);
    windowClass.lpfnWndProc = WallpaperProc;
    windowClass.hInstance = instance;
    windowClass.lpszClassName = kClassName;
    RegisterClassExW(&windowClass);

    // The layered style is required by the per-pixel composed desktop of Windows 11 24H2 and harmless before it.
    window_ = CreateWindowExW(WS_EX_LAYERED | WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW, kClassName, L"", WS_POPUP, 0, 0, 1,
                              1, nullptr, nullptr, instance, nullptr);
    return window_ && SetLayeredWindowAttributes(window_, 0, 255, LWA_ALPHA);
}

void WallpaperWindow::ReleaseGraphics() noexcept {
    frameReady_.reset();
    target_.Reset();
    swapChain_.Reset();
    scene_.reset();
    graphics_.reset();
}

void WallpaperWindow::Destroy() noexcept {
    ReleaseGraphics();
    if (window_) {
        // Fails silently when Explorer already took the window down with its own desktop.
        DestroyWindow(window_);
        window_ = nullptr;
    }
}

void WallpaperWindow::StartRendering(const Settings& settings, UINT taskbarHeight) {
    ReleaseGraphics();

    RECT client{};
    GetClientRect(window_, &client);
    const UINT width = static_cast<UINT>(std::max(client.right, 1L));
    const UINT height = static_cast<UINT>(std::max(client.bottom, 1L));

    graphics_ = std::make_unique<GraphicsDevice>();
    scene_ = std::make_unique<SceneRenderer>(*graphics_, width, height, taskbarHeight, settings);
    swapChain_ = graphics_->CreateSwapChain(window_, width, height);

    ComPtr<IDXGISwapChain2> paced;
    if (SUCCEEDED(swapChain_.As(&paced)) && SUCCEEDED(paced->SetMaximumFrameLatency(1))) {
        frameReady_.reset(paced->GetFrameLatencyWaitableObject());
    }

    ComPtr<ID3D11Texture2D> buffer;
    ThrowIfFailed(swapChain_->GetBuffer(0, IID_PPV_ARGS(&buffer)), "GetBuffer");
    ThrowIfFailed(graphics_->Device()->CreateRenderTargetView(buffer.Get(), nullptr, &target_),
                  "CreateRenderTargetView");
}

void WallpaperWindow::RenderFrame(const FrameInput& input, UINT syncInterval) {
    scene_->Render(target_.Get(), input);
    const HRESULT result = swapChain_->Present(syncInterval, 0);
    if (result == DXGI_ERROR_DEVICE_REMOVED || result == DXGI_ERROR_DEVICE_RESET) {
        throw HResultError(result, "Present");
    }
}

void WallpaperWindow::TrimMemory() const {
    if (graphics_) {
        graphics_->Trim();
    }
}

}  // namespace costume
