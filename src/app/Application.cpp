#include "app/Application.h"

#include "core/Error.h"
#include "core/Strings.h"
#include "resource.h"

#include <shellapi.h>

#include <array>
#include <utility>

namespace costume {
namespace {

constexpr UINT kActivityChanged = WM_APP + 1;
constexpr UINT kTrayEvent = WM_APP + 2;
constexpr UINT kCloseSettings = WM_APP + 3;

constexpr UINT_PTR kRetryTimer = 1;
constexpr UINT_PTR kSaveTimer = 2;
constexpr UINT_PTR kCoverTimer = 3;
constexpr UINT kRetryDelayMs = 1500;
constexpr UINT kSaveDelayMs = 400;
constexpr UINT kCoverCheckMs = 1000;

// Longer than any frame, so it only matters when the display stops reporting.
constexpr DWORD kFrameReadyTimeoutMs = 250;

constexpr int kMaxGraphicsFailures = 5;

enum MenuCommand : UINT { kMenuToggle = 1, kMenuIcons, kMenuSettings, kMenuQuit };

Point PointerPosition() {
    POINT cursor{};
    GetCursorPos(&cursor);
    const float halfWidth = static_cast<float>(GetSystemMetrics(SM_CXSCREEN)) / 2;
    const float halfHeight = static_cast<float>(GetSystemMetrics(SM_CYSCREEN)) / 2;
    return {std::clamp(static_cast<float>(cursor.x) / halfWidth - 1, -1.0f, 1.0f),
            std::clamp(static_cast<float>(cursor.y) / halfHeight - 1, -1.0f, 1.0f)};
}

SYSTEMTIME LocalTime() {
    SYSTEMTIME now{};
    GetLocalTime(&now);
    return now;
}

// Decoration should never compete with real work for processor time.
void RunInBackgroundMode() {
    SetPriorityClass(GetCurrentProcess(), BELOW_NORMAL_PRIORITY_CLASS);
    PROCESS_POWER_THROTTLING_STATE throttling{};
    throttling.Version = PROCESS_POWER_THROTTLING_CURRENT_VERSION;
    throttling.ControlMask = PROCESS_POWER_THROTTLING_EXECUTION_SPEED;
    throttling.StateMask = PROCESS_POWER_THROTTLING_EXECUTION_SPEED;
    SetProcessInformation(GetCurrentProcess(), ProcessPowerThrottling, &throttling, sizeof(throttling));
}

}  // namespace

UINT RemoteCommandMessage() noexcept {
    static const UINT message = RegisterWindowMessageW(L"CostumeTheme.RemoteCommand");
    return message;
}

Application::Application(const LaunchOptions& options)
    : options_(options),
      settings_(store_.Load()),
      hotspot_({[this] { SetIconsVisible(!icons_.Visible()); },
                [this](bool hovered) {
                    if (auto* scene = wallpaper_.Scene()) {
                        scene->SetButtonHovered(hovered);
                    }
                    if (activity_ == Activity::Idle) {
                        DrawFrame(0);
                    }
                }}) {
    RunInBackgroundMode();
    CreateController();
    tray_ = std::make_unique<TrayIcon>(controller_, kTrayEvent, icon_, Text(Str::AppName, Language::English));
    monitor_ = std::make_unique<ActivityMonitor>(controller_, kActivityChanged);

    if (desktop_.Locate()) {
        icons_.Bind(desktop_.IconView());
    }
    if (settings_.wallpaperEnabled) {
        StartWallpaper();
    }
    if (options_.openSettings) {
        OpenSettings();
    }
}

Application::~Application() {
    settingsWindow_.reset();
    StopWallpaper();
    if (iconsHiddenByUs_) {
        icons_.SetVisible(true);
    }
    store_.Save(settings_);
    monitor_.reset();
    tray_.reset();
    SetWindowLongPtrW(controller_, GWLP_USERDATA, 0);
    DestroyWindow(controller_);
}

void Application::CreateController() {
    const HINSTANCE instance = GetModuleHandleW(nullptr);
    icon_ = static_cast<HICON>(LoadImageW(instance, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON, 0, 0,
                                          LR_DEFAULTSIZE | LR_SHARED));
    taskbarCreated_ = RegisterWindowMessageW(L"TaskbarCreated");

    WNDCLASSEXW windowClass{};
    windowClass.cbSize = sizeof(windowClass);
    windowClass.lpfnWndProc = ControllerProc;
    windowClass.hInstance = instance;
    windowClass.hIcon = icon_;
    windowClass.lpszClassName = kControllerClass;
    RegisterClassExW(&windowClass);

    // A hidden top-level window, because message-only windows do not receive the TaskbarCreated broadcast.
    controller_ = CreateWindowExW(WS_EX_TOOLWINDOW, kControllerClass, L"", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr,
                                  instance, this);
    if (!controller_) {
        throw HResultError(HRESULT_FROM_WIN32(GetLastError()), "CreateController");
    }
}

int Application::Run() {
    MSG message{};
    while (!quitting_) {
        // While animating, the display itself sets the pace. Otherwise the thread sleeps until something happens.
        const bool running = activity_ == Activity::Running;
        const std::array<HANDLE, 2> handles{clock_.Handle(), wallpaper_.FrameReady()};
        const DWORD count = running && handles[1] ? 2 : 1;
        const DWORD timeout = !running ? INFINITE : handles[1] ? kFrameReadyTimeoutMs : pacer_.FrameMilliseconds();
        const DWORD wake = MsgWaitForMultipleObjectsEx(count, handles.data(), timeout, QS_ALLINPUT, MWMO_INPUTAVAILABLE);

        while (PeekMessageW(&message, nullptr, 0, 0, PM_REMOVE)) {
            if (message.message == WM_QUIT) {
                return static_cast<int>(message.wParam);
            }
            if (settingsWindow_ && settingsWindow_->PreTranslate(message)) {
                continue;
            }
            TranslateMessage(&message);
            DispatchMessageW(&message);
        }
        if (wake == WAIT_OBJECT_0) {
            OnClock();
        } else if (wake == WAIT_TIMEOUT || (count == 2 && wake == WAIT_OBJECT_0 + 1)) {
            OnFrameDue();
        }
    }
    return 0;
}

void Application::ConfigurePacer() {
    DEVMODEW mode{};
    mode.dmSize = sizeof(mode);
    EnumDisplaySettingsW(nullptr, ENUM_CURRENT_SETTINGS, &mode);
    pacer_.Configure(static_cast<int>(mode.dmDisplayFrequency), settings_.frameRate);
}

void Application::StartWallpaper() {
    if (!wallpaper_.Create() || !AttachToDesktop()) {
        RetryLater();
        return;
    }
    try {
        wallpaper_.StartRendering(settings_);
    } catch (const HResultError& error) {
        HandleGraphicsFailure(error.what());
        return;
    }
    wallpaper_.Scene()->SetIconsVisible(icons_.Visible());
    PlaceHotspot();
    ConfigurePacer();

    // The first frame is drawn immediately, so the desktop never shows an empty surface.
    DrawFrame(0);
    activity_ = Activity::Suspended;
    UpdateActivity();
}

void Application::StopWallpaper() {
    KillTimer(controller_, kRetryTimer);
    KillTimer(controller_, kCoverTimer);
    clock_.Stop();
    hotspot_.Destroy();
    wallpaper_.Destroy();
    activity_ = Activity::Suspended;
    desktop_.RepaintDesktop();
}

bool Application::AttachToDesktop() {
    if (options_.preview) {
        constexpr int kWidth = 1280;
        constexpr int kHeight = 720;
        return SetWindowPos(wallpaper_.Handle(), HWND_TOP, 0, 0, kWidth, kHeight, SWP_SHOWWINDOW) != 0;
    }
    if (!desktop_.Locate()) {
        return false;
    }
    icons_.Bind(desktop_.IconView());
    return desktop_.AttachWallpaper(wallpaper_.Handle(), DesktopHost::PrimaryMonitorRect());
}

void Application::PlaceHotspot() {
    hotspot_.Destroy();
    if (options_.preview || !settings_.showIconButton || !wallpaper_.Scene()) {
        return;
    }
    if (hotspot_.Create()) {
        desktop_.AttachOverlay(hotspot_.Handle(), wallpaper_.Scene()->ToPixels(layout::kIconButton));
    }
}

void Application::RetryLater() {
    clock_.Stop();
    SetTimer(controller_, kRetryTimer, kRetryDelayMs, nullptr);
}

void Application::HandleGraphicsFailure(const char* operation) {
    OutputDebugStringA(operation);
    StopWallpaper();
    if (++graphicsFailures_ < kMaxGraphicsFailures) {
        RetryLater();
        return;
    }
    settings_.wallpaperEnabled = false;
    MessageBoxW(nullptr, Text(Str::ErrorGraphics, settings_.language), Text(Str::AppName, settings_.language),
                MB_OK | MB_ICONWARNING);
}

void Application::UpdateActivity() {
    if (!wallpaper_.Scene()) {
        return;
    }
    if (!wallpaper_.Alive()) {
        StopWallpaper();
        RetryLater();
        return;
    }

    framesUntilCheck_ = settings_.frameRate;
    const Activity next = options_.preview ? Activity::Running : monitor_->Evaluate(settings_);
    if (next == activity_) {
        return;
    }
    const Activity previous = std::exchange(activity_, next);

    // No event is raised when a window is maximized without changing focus, so this policy checks once a second.
    if (settings_.pausePolicy == PausePolicy::WhenCovered && next == Activity::Suspended) {
        SetTimer(controller_, kCoverTimer, kCoverCheckMs, nullptr);
    } else {
        KillTimer(controller_, kCoverTimer);
    }

    switch (next) {
        case Activity::Running:
            clock_.Stop();
            pacer_.Restart();
            break;
        case Activity::Idle:
            DrawFrame(0);
            ScheduleClock();
            break;
        case Activity::Suspended:
            clock_.Stop();
            break;
    }
    if (previous == Activity::Running) {
        wallpaper_.TrimMemory();
    }
}

void Application::OnClock() {
    if (activity_ == Activity::Idle) {
        DrawFrame(0);
        ScheduleClock();
    }
}

void Application::OnFrameDue() {
    if (activity_ != Activity::Running) {
        return;
    }
    DrawFrame(pacer_.Step());
    if (--framesUntilCheck_ <= 0) {
        UpdateActivity();
    }
}

void Application::DrawFrame(float deltaSeconds) {
    auto* scene = wallpaper_.Scene();
    if (!scene) {
        return;
    }
    try {
        scene->UpdateClock(LocalTime());
        if (wallpaper_.RenderFrame({deltaSeconds, PointerPosition()}, pacer_.SyncInterval())) {
            if (deltaSeconds > 0) {
                graphicsFailures_ = 0;
            }
            return;
        }
        HandleGraphicsFailure("Present");
    } catch (const HResultError& error) {
        HandleGraphicsFailure(error.what());
    }
}

void Application::ScheduleClock() {
    if (!settings_.showClock) {
        clock_.Stop();
        return;
    }
    const auto now = LocalTime();
    const int second = 1000 - now.wMilliseconds;
    clock_.ScheduleAfter(settings_.showSeconds ? second : (59 - now.wSecond) * 1000 + second);
}

void Application::Change(const Settings& settings) {
    if (settings == settings_) {
        return;
    }
    const Settings previous = std::exchange(settings_, settings);

    // Dragging a slider produces many changes, the file is written once the values settle.
    SetTimer(controller_, kSaveTimer, kSaveDelayMs, nullptr);

    if (previous.wallpaperEnabled != settings_.wallpaperEnabled) {
        graphicsFailures_ = 0;
        settings_.wallpaperEnabled ? StartWallpaper() : StopWallpaper();
        return;
    }
    auto* scene = wallpaper_.Scene();
    if (!scene) {
        return;
    }
    try {
        scene->ApplySettings(settings_);
    } catch (const HResultError& error) {
        HandleGraphicsFailure(error.what());
        return;
    }
    if (previous.showIconButton != settings_.showIconButton) {
        PlaceHotspot();
    }
    ConfigurePacer();
    activity_ = activity_ == Activity::Running ? Activity::Running : Activity::Suspended;
    UpdateActivity();
}

void Application::SetIconsVisible(bool visible) {
    icons_.SetVisible(visible);
    iconsHiddenByUs_ = !visible;
    if (auto* scene = wallpaper_.Scene()) {
        scene->SetIconsVisible(icons_.Visible());
        if (activity_ == Activity::Idle) {
            DrawFrame(0);
        }
    }
    if (settingsWindow_) {
        settingsWindow_->Refresh();
    }
}

void Application::OpenSettings() {
    if (settingsWindow_) {
        settingsWindow_->BringToFront();
        return;
    }
    try {
        settingsWindow_ = std::make_unique<ui::SettingsWindow>(static_cast<ui::SettingsHost&>(*this), icon_);
    } catch (const HResultError& error) {
        OutputDebugStringA(error.what());
    }
}

void Application::SettingsClosed() { PostMessageW(controller_, kCloseSettings, 0, 0); }

void Application::Quit() { quitting_ = true; }

void Application::ShowTrayMenu(POINT position) {
    const Language language = settings_.language;
    const HMENU menu = CreatePopupMenu();
    AppendMenuW(menu, MF_STRING, kMenuSettings, Text(Str::TraySettings, language));
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, kMenuToggle,
                Text(settings_.wallpaperEnabled ? Str::TrayDisable : Str::TrayEnable, language));
    AppendMenuW(menu, MF_STRING, kMenuIcons,
                Text(icons_.Visible() ? Str::TrayHideIcons : Str::TrayShowIcons, language));
    AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(menu, MF_STRING, kMenuQuit, Text(Str::TrayQuit, language));
    SetMenuDefaultItem(menu, kMenuSettings, FALSE);

    // Without the foreground change the menu would stay open after a click elsewhere.
    SetForegroundWindow(controller_);
    const UINT direction = language == Language::Arabic ? TPM_LAYOUTRTL : 0;
    const auto command = static_cast<UINT>(TrackPopupMenuEx(menu, TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON | direction,
                                                            position.x, position.y, controller_, nullptr));
    DestroyMenu(menu);

    switch (command) {
        case kMenuSettings:
            OpenSettings();
            break;
        case kMenuToggle: {
            Settings next = settings_;
            next.wallpaperEnabled = !next.wallpaperEnabled;
            Change(next);
            if (settingsWindow_) {
                settingsWindow_->Refresh();
            }
            break;
        }
        case kMenuIcons:
            SetIconsVisible(!icons_.Visible());
            break;
        case kMenuQuit:
            Quit();
            break;
        default:
            break;
    }
}

LRESULT CALLBACK Application::ControllerProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    if (message == WM_NCCREATE) {
        const auto* create = reinterpret_cast<const CREATESTRUCTW*>(lParam);
        auto* self = static_cast<Application*>(create->lpCreateParams);
        self->controller_ = window;
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    auto* self = reinterpret_cast<Application*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    return self ? self->Handle(message, wParam, lParam) : DefWindowProcW(window, message, wParam, lParam);
}

LRESULT Application::Handle(UINT message, WPARAM wParam, LPARAM lParam) {
    if (message == taskbarCreated_) {
        // Explorer restarted and destroyed every window that lived inside its desktop.
        if (tray_) {
            tray_->Show();
        }
        if (settings_.wallpaperEnabled) {
            StopWallpaper();
            RetryLater();
        }
        return 0;
    }
    if (message == RemoteCommandMessage()) {
        wParam == static_cast<WPARAM>(RemoteCommand::Quit) ? Quit() : OpenSettings();
        return 0;
    }
    if (monitor_ && monitor_->HandleMessage(message, wParam, lParam)) {
        UpdateActivity();
        return TRUE;
    }

    switch (message) {
        case kActivityChanged:
            UpdateActivity();
            return 0;
        case kTrayEvent:
            if (LOWORD(lParam) == WM_CONTEXTMENU) {
                ShowTrayMenu({GET_X_LPARAM(wParam), GET_Y_LPARAM(wParam)});
            } else if (LOWORD(lParam) == NIN_SELECT || LOWORD(lParam) == NIN_KEYSELECT) {
                OpenSettings();
            }
            return 0;
        case kCloseSettings:
            settingsWindow_.reset();
            UpdateActivity();
            return 0;
        case WM_TIMER:
            if (wParam == kRetryTimer) {
                KillTimer(controller_, kRetryTimer);
                if (settings_.wallpaperEnabled) {
                    StartWallpaper();
                }
            } else if (wParam == kSaveTimer) {
                KillTimer(controller_, kSaveTimer);
                store_.Save(settings_);
            } else if (wParam == kCoverTimer) {
                UpdateActivity();
            }
            return 0;
        case WM_DISPLAYCHANGE:
            if (settings_.wallpaperEnabled) {
                StopWallpaper();
                RetryLater();
            }
            return 0;
        case WM_QUERYENDSESSION:
            return TRUE;
        case WM_ENDSESSION:
            if (wParam) {
                store_.Save(settings_);
            }
            return 0;
        case WM_CLOSE:
            Quit();
            return 0;
        default:
            return DefWindowProcW(controller_, message, wParam, lParam);
    }
}

}  // namespace costume
