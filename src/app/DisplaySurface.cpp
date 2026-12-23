#include "app/DisplaySurface.h"

#include "core/Error.h"
#include "desktop/AppWindows.h"

#include <algorithm>
#include <utility>

namespace costume {
namespace {

constexpr int kRelaxedFrameRate = 30;

constexpr std::size_t kMaxSnowyWindows = 8;
constexpr float kWindowSnowSeconds = 90.0f;
constexpr float kShakeOffSeconds = 0.35f;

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
    Draw(0, false, {});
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

void DisplaySurface::SetTrack(const Track& track) {
    window_.Scene()->SetTrack(track);
    if (activity_ == Activity::Idle) {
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

void DisplaySurface::FindSnowLedges() {
    std::vector<SnowyWindow> found;
    if (window_.Scene()->Winter()) {
        for (const HWND window : FindFloatingWindows(display_.monitor, kMaxSnowyWindows)) {
            const auto known = std::find_if(snowyWindows_.begin(), snowyWindows_.end(),
                                            [window](const SnowyWindow& snowy) { return snowy.window == window; });
            found.push_back(known != snowyWindows_.end() ? *known : SnowyWindow{window, {}, 0.0f});
        }
    }
    snowyWindows_ = std::move(found);
}

void DisplaySurface::SettleSnowOnWindows(float seconds) {
    std::vector<WindowSnow> snow;
    for (auto& snowy : snowyWindows_) {
        const auto frame = FloatingFrame(snowy.window);
        if (!frame) {
            snowy.amount = 0.0f;
            continue;
        }
        // Moving a window shakes the snow off.
        const bool moved = !EqualRect(&*frame, &snowy.frame);
        snowy.amount += moved ? -seconds / kShakeOffSeconds : seconds / kWindowSnowSeconds;
        snowy.amount = std::clamp(snowy.amount, 0.0f, 1.0f);
        snowy.frame = *frame;
        if (snowy.amount > 0.0f) {
            snow.push_back({static_cast<float>(frame->left - display_.bounds.left),
                            static_cast<float>(frame->right - display_.bounds.left),
                            static_cast<float>(frame->top - display_.bounds.top), snowy.amount,
                            reinterpret_cast<std::uintptr_t>(snowy.window)});
        }
    }
    window_.Scene()->SetWindowSnow(snow);
}

// The icon layer of the shell receives the mouse messages of the desktop, so the pointer is asked directly. This only
// happens while the wallpaper is animated, and clicks count only where no other window is below the pointer.
void DisplaySurface::ReadPointer(FrameInput& input) {
    POINT cursor{};
    GetCursorPos(&cursor);
    const auto relative = [](LONG value, LONG low, LONG high) {
        const float position = static_cast<float>(value - low) / static_cast<float>(high - low);
        return std::clamp(position * 2 - 1, -1.0f, 1.0f);
    };
    input.pointer = {relative(cursor.x, display_.bounds.left, display_.bounds.right),
                     relative(cursor.y, display_.bounds.top, display_.bounds.bottom)};
    if (input.still || !PtInRect(&display_.bounds, cursor)) {
        return;
    }
    const HWND below = GetAncestor(WindowFromPoint(cursor), GA_ROOT);
    input.pointerOnDesktop = below == window_.Handle() || DesktopHost::IsDesktopWindow(below);

    // The low bit reports a click that was shorter than a frame.
    const SHORT state = GetAsyncKeyState(GetSystemMetrics(SM_SWAPBUTTON) ? VK_RBUTTON : VK_LBUTTON);
    const bool down = (state & 0x8000) != 0;
    input.clicked = input.pointerOnDesktop && !buttonDown_ && (down || (state & 1) != 0);
    buttonDown_ = down;
}

void DisplaySurface::Draw(float deltaSeconds, bool still, const SoundLevels& sound) {
    SYSTEMTIME now{};
    GetLocalTime(&now);
    window_.Scene()->UpdateClock(now);

    FrameInput input;
    input.deltaSeconds = deltaSeconds;
    input.still = still;
    input.sound = sound;
    ReadPointer(input);

    // Snow keeps settling while the wallpaper is paused.
    const ULONGLONG tick = GetTickCount64();
    input.sinceLastFrame = lastDraw_ ? static_cast<float>(tick - lastDraw_) / 1000.0f : 0.0f;
    lastDraw_ = tick;
    SettleSnowOnWindows(input.sinceLastFrame);
    window_.RenderFrame(input, pacer_.SyncInterval());
}

}  // namespace costume
