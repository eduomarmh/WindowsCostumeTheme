#pragma once

#include "core/Win.h"
#include "render/SceneRenderer.h"

#include <memory>

namespace costume {

// Output surface of the renderer. Input passes through to the desktop.
class WallpaperWindow {
public:
    WallpaperWindow() = default;
    ~WallpaperWindow() { Destroy(); }

    WallpaperWindow(const WallpaperWindow&) = delete;
    WallpaperWindow& operator=(const WallpaperWindow&) = delete;

    bool Create();
    void Destroy() noexcept;

    // Creates the device, the scene and the swap chain. The window has its final size at this point.
    void StartRendering(const Settings& settings);

    // Returns false when the graphics device is gone and StartRendering has to be called again.
    bool RenderFrame(const FrameInput& input, UINT syncInterval);

    // Signaled when the display is ready for another frame. Null when the system does not support it.
    HANDLE FrameReady() const noexcept { return frameReady_.get(); }

    void TrimMemory() const;

    HWND Handle() const noexcept { return window_; }
    bool Alive() const noexcept { return window_ && IsWindow(window_); }
    SceneRenderer* Scene() const noexcept { return scene_.get(); }

private:
    void ReleaseGraphics() noexcept;

    HWND window_ = nullptr;
    std::unique_ptr<GraphicsDevice> graphics_;
    std::unique_ptr<SceneRenderer> scene_;
    ComPtr<IDXGISwapChain1> swapChain_;
    ComPtr<ID3D11RenderTargetView> target_;
    UniqueHandle frameReady_;
};

}  // namespace costume
