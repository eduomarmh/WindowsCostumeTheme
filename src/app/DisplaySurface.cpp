#include "app/DisplaySurface.h"

#include "core/Error.h"

#include <algorithm>
#include <utility>

namespace costume {
namespace {

constexpr int kRelaxedFrameRate = 30;

}  // namespace

DisplaySurface::DisplaySurface(const DisplayInfo& display, std::function<void()> iconButtonClicked)
    : display_(display),
      button_({std::move(iconButtonClicked), [this](bool hovered) {
                   window_.Scene()->SetButtonHovered(hovered);
                   if (activity_ != Activity::Idle) {
                       return;
                   }
                   try {
                       DrawStill();
                   } catch (const HResultError&) {
                       // Must not leave a window procedure. The next regular frame reports the lost device.
                   }
               }}) {}

bool DisplaySurface::StartOnDesktop(const DesktopHost& desktop, const Settings& settings, bool iconsVisible) {
    if (!window_.Create() || !desktop.AttachWallpaper(window_.Handle(), display_.bounds)) {
        return false;
    }
    Begin(settings, iconsVisible, display_.taskbarHeight);
    PlaceButton(desktop, settings);
    return true;
}

bool DisplaySurface::StartPreview(const Settings& settings) {
    constexpr int kWidth = 1280;
    constexpr int kHeight = 720;
    if (!window_.Create() ||
        !SetWindowPos(window_.Handle(), HWND_TOP, 0, 0, kWidth, kHeight, SWP_NOACTIVATE | SWP_SHOWWINDOW)) {
        return false;
    }
    Begin(settings, true, 0);
    return true;
}

void DisplaySurface::Begin(const Settings& settings, bool iconsVisible, int taskbarHeight) {
    window_.StartRendering(settings, static_cast<UINT>(std::max(taskbarHeight, 0)));
    window_.Scene()->SetIconsVisible(iconsVisible);
    frameRate_ = settings.frameRate;
    ConfigurePacer();
    // The first frame is drawn immediately, so the desktop never shows an empty surface.
    Draw(0, false);
}

void DisplaySurface::PlaceButton(const DesktopHost& desktop, const Settings& settings) {
    button_.Destroy();
    if (!settings.showIconButton || !button_.Create()) {
        return;
    }
    RECT area = window_.Scene()->ToPixels(layout::kIconButton);
    OffsetRect(&area, display_.bounds.left, display_.bounds.top);
    desktop.AttachOverlay(button_.Handle(), area);
    button_.MakeInvisible();
}

void DisplaySurface::ApplySettings(const DesktopHost& desktop, const Settings& settings) {
    window_.Scene()->ApplySettings(settings);
    frameRate_ = settings.frameRate;
    ConfigurePacer();
    if (desktop.IconView() && settings.showIconButton != (button_.Handle() != nullptr)) {
        PlaceButton(desktop, settings);
    }
    if (activity_ != Activity::Running) {
        DrawStill();
    }
}

void DisplaySurface::SetIconsVisible(bool visible) {
    window_.Scene()->SetIconsVisible(visible);
    if (activity_ != Activity::Running) {
        DrawStill();
    }
}

bool DisplaySurface::SetActivity(Activity activity) {
    if (activity_ == activity) {
        return false;
    }
    const Activity previous = std::exchange(activity_, activity);
    if (activity == Activity::Running) {
        pacer_.Restart();
    } else if (activity == Activity::Idle) {
        DrawStill();
    }
    if (previous == Activity::Running) {
        window_.TrimMemory();
    }
    return true;
}

void DisplaySurface::SetRelaxed(bool relaxed) {
    if (relaxed_ != relaxed) {
        relaxed_ = relaxed;
        ConfigurePacer();
    }
}

void DisplaySurface::ConfigurePacer() {
    pacer_.Configure(display_.refreshRate, relaxed_ ? std::min(frameRate_, kRelaxedFrameRate) : frameRate_);
}

Point DisplaySurface::PointerPosition() const {
    POINT cursor{};
    GetCursorPos(&cursor);
    const auto relative = [](LONG value, LONG low, LONG high) {
        const float position = static_cast<float>(value - low) / static_cast<float>(high - low);
        return std::clamp(position * 2 - 1, -1.0f, 1.0f);
    };
    return {relative(cursor.x, display_.bounds.left, display_.bounds.right),
            relative(cursor.y, display_.bounds.top, display_.bounds.bottom)};
}

void DisplaySurface::Draw(float deltaSeconds, bool still) {
    SYSTEMTIME now{};
    GetLocalTime(&now);
    window_.Scene()->UpdateClock(now);

    // Snow keeps settling while the wallpaper is paused.
    const ULONGLONG tick = GetTickCount64();
    const float sinceLastDraw = lastDraw_ ? static_cast<float>(tick - lastDraw_) / 1000.0f : 0.0f;
    lastDraw_ = tick;
    window_.RenderFrame({deltaSeconds, PointerPosition(), still, sinceLastDraw}, pacer_.SyncInterval());
}

}  // namespace costume
