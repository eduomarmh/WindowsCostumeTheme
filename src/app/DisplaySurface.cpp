#include "app/DisplaySurface.h"

#include "core/Error.h"
#include "desktop/AppWindows.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <utility>

namespace costume {
namespace {

constexpr int kRelaxedFrameRate = 30;
constexpr ULONGLONG kPlayMs = 3000;  // After the last movement above the desktop.

constexpr std::size_t kMaxSnowyWindows = 8;
constexpr float kWindowSnowSeconds = 90.0f;
constexpr float kShakeOffSeconds = 0.35f;

SHORT PrimaryButtonState() { return GetAsyncKeyState(GetSystemMetrics(SM_SWAPBUTTON) ? VK_RBUTTON : VK_LBUTTON); }

}  // namespace

DisplaySurface::DisplaySurface(const DisplayInfo& display, Callbacks callbacks)
    : display_(display),
      callbacks_(std::move(callbacks)),
      button_({callbacks_.iconButtonClicked,
               [this](bool hovered) {
                   window_.Scene()->SetButtonHovered(hovered);
                   RedrawIfIdle();
               },
               nullptr, nullptr, nullptr}),
      music_({nullptr, nullptr, [this](POINT position) { PressMusicCard(position); },
              [this](POINT position) { DragMusicCard(position); },
              [this](POINT position) { ReleaseMusicCard(position); }},
             IDC_SIZEALL),
      snow_({nullptr, nullptr, [this](POINT position) { window_.Scene()->Balls().Lift(ToArtwork(position)); },
             [this](POINT position) { window_.Scene()->Balls().Carry(ToArtwork(position)); },
             [this](POINT position) {
                 // The last movement may be reported by the release alone.
                 window_.Scene()->Balls().Carry(ToArtwork(position));
                 window_.Scene()->Balls().Release();
             }}) {}

void DisplaySurface::RedrawIfIdle() noexcept {
    if (activity_ != Activity::Idle) {
        return;
    }
    try {
        DrawStill();
    } catch (const HResultError&) {
        // Must not leave a window procedure. The next regular frame reports the lost device.
    }
}

bool DisplaySurface::StartOnDesktop(const DesktopHost& desktop, const Settings& settings, bool iconsVisible) {
    if (!window_.Create() || !desktop.AttachWallpaper(window_.Handle(), display_.bounds)) {
        return false;
    }
    Begin(settings, iconsVisible, display_.taskbarHeight);
    PlaceButton(desktop, settings);
    AttachMusicCard(desktop);
    AttachSnowTarget(desktop);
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
    buttonArea_ = area;
    button_.MakeInvisible();
}

void DisplaySurface::AttachMusicCard(const DesktopHost& desktop) {
    if (!music_.Create()) {
        return;
    }
    desktop.AttachOverlay(music_.Handle(), display_.bounds);
    music_.MakeInvisible();
    music_.Place(display_.bounds, false);
}

// Keeps the mouse target of the music card where the card is drawn, and out of the way while there is none.
void DisplaySurface::UpdateMusicTarget() {
    if (!music_.Handle() || window_.Scene()->Music().Held()) {
        return;
    }
    const auto& card = window_.Scene()->Music();
    const bool enabled = card.Opacity() > 0.5f;
    RECT area = window_.Scene()->ToPixels(card.Area());
    OffsetRect(&area, display_.bounds.left, display_.bounds.top);
    if (enabled != musicTargetEnabled_ || (enabled && !EqualRect(&area, &musicArea_))) {
        musicTargetEnabled_ = enabled;
        musicArea_ = area;
        music_.Place(area, enabled);
    }
}

void DisplaySurface::AttachSnowTarget(const DesktopHost& desktop) {
    if (!snow_.Create()) {
        return;
    }
    desktop.AttachOverlay(snow_.Handle(), display_.bounds);
    snow_.MakeInvisible();
    snow_.Place(display_.bounds, false);
}

// Balls can lie anywhere, so one mouse target follows the ball below the pointer. Icons keep every other click.
void DisplaySurface::UpdateSnowTarget(const FrameInput& input) {
    const auto& balls = window_.Scene()->Balls();
    // Windows looks for the target of a press when the message is read. Hiding the target before that loses the press.
    if (!snow_.Handle() || balls.Carrying() || (PrimaryButtonState() & 0x8000) != 0) {
        return;
    }
    POINT cursor{};
    GetCursorPos(&cursor);
    const bool taken = (musicTargetEnabled_ && PtInRect(&musicArea_, cursor)) ||
                       (button_.Handle() && PtInRect(&buttonArea_, cursor));
    const SnowBody* body = input.pointerOnDesktop && !taken ? balls.LiftableAt(ToArtwork(cursor)) : nullptr;
    RECT area = snowArea_;
    if (body) {
        constexpr float kMargin = 12.0f;
        area = window_.Scene()->ToPixels(body->Bounds().Inflated(kMargin));
        OffsetRect(&area, display_.bounds.left, display_.bounds.top);
    }
    const bool enabled = body != nullptr;
    // Moving a window costs more than a frame, so a rolling ball keeps its target until the pointer reaches the edge.
    if (enabled && snowTargetEnabled_ && PtInRect(&snowArea_, cursor) && std::fabs(body->velocity.x) > 1.0f) {
        return;
    }
    // Snow that drifts around a body moves it by less than the margin.
    constexpr LONG kSlack = 5;
    const bool moved = std::abs(area.left - snowArea_.left) > kSlack || std::abs(area.top - snowArea_.top) > kSlack ||
                       std::abs(area.right - snowArea_.right) > kSlack || std::abs(area.bottom - snowArea_.bottom) > kSlack;
    if (enabled != snowTargetEnabled_ || (enabled && moved)) {
        snowTargetEnabled_ = enabled;
        snowArea_ = area;
        snow_.Place(area, enabled);
    }
}

Point DisplaySurface::ToArtwork(POINT position) const {
    return window_.Scene()->ToArtwork({static_cast<float>(position.x - display_.bounds.left),
                                       static_cast<float>(position.y - display_.bounds.top)});
}

void DisplaySurface::PressMusicCard(POINT position) {
    auto& card = window_.Scene()->Music();
    const Point at = ToArtwork(position);
    pressedCommand_ = card.CommandAt(at);
    if (!pressedCommand_) {
        const Box area = card.Area();
        grip_ = {at.x - area.left, at.y - area.top};
        card.SetHeld(true);
    }
}

void DisplaySurface::DragMusicCard(POINT position) {
    if (!window_.Scene()->Music().Held()) {
        return;
    }
    const Point at = ToArtwork(position);
    window_.Scene()->MoveMusicCard({at.x - grip_.x, at.y - grip_.y});
    RedrawIfIdle();
}

void DisplaySurface::ReleaseMusicCard(POINT position) {
    auto& card = window_.Scene()->Music();
    if (const auto command = std::exchange(pressedCommand_, std::nullopt)) {
        // Letting go somewhere else cancels the click.
        if (card.CommandAt(ToArtwork(position)) == command) {
            callbacks_.mediaButtonClicked(*command);
        }
        return;
    }
    if (card.Held()) {
        // The last movement may be reported by the release alone.
        DragMusicCard(position);
        card.SetHeld(false);
        const Box area = card.Area();
        callbacks_.musicCardMoved({area.left, area.top});
        RedrawIfIdle();
    }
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

// Whatever follows the pointer needs every frame, no matter which window has the focus.
void DisplaySurface::FollowPlay() {
    const bool playing = lastPlayed_ != 0 && GetTickCount64() - lastPlayed_ < kPlayMs;
    if (playing_ != playing) {
        playing_ = playing;
        ConfigurePacer();
    }
}

void DisplaySurface::ConfigurePacer() {
    pacer_.Configure(display_.refreshRate, relaxed_ && !playing_ ? std::min(frameRate_, kRelaxedFrameRate) : frameRate_);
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
    input.pointerOnTaskbar = DesktopHost::IsTaskbar(below);
    if (input.pointerOnDesktop && (cursor.x != lastCursor_.x || cursor.y != lastCursor_.y)) {
        lastPlayed_ = GetTickCount64();
    }
    lastCursor_ = cursor;

    // The low bit reports a click that was shorter than a frame.
    const SHORT state = PrimaryButtonState();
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
    FollowPlay();

    // Snow keeps settling while the wallpaper is paused.
    const ULONGLONG tick = GetTickCount64();
    input.sinceLastFrame = lastDraw_ ? static_cast<float>(tick - lastDraw_) / 1000.0f : 0.0f;
    lastDraw_ = tick;
    SettleSnowOnWindows(input.sinceLastFrame);
    window_.RenderFrame(input, pacer_.SyncInterval());
    UpdateMusicTarget();
    UpdateSnowTarget(input);
}

}  // namespace costume
