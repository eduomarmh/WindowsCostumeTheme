#include "app/Application.h"

#include "core/Error.h"
#include "core/Strings.h"
#include "core/UserDefaults.h"
#include "desktop/Autostart.h"
#include "resource.h"

#include <shellapi.h>

#include <algorithm>
#include <cmath>
#include <utility>

namespace costume {
namespace {

constexpr UINT kActivityChanged = WM_APP + 1;
constexpr UINT kTrayEvent = WM_APP + 2;
constexpr UINT kCloseSettings = WM_APP + 3;
constexpr UINT kIconButtonClicked = WM_APP + 4;
constexpr UINT kTrackChanged = WM_APP + 5;
constexpr UINT kMusicCardMoved = WM_APP + 6;

constexpr UINT_PTR kRetryTimer = 1;
constexpr UINT_PTR kSaveTimer = 2;
constexpr UINT_PTR kCoverTimer = 3;
constexpr UINT_PTR kDisplayTimer = 4;
constexpr UINT kRetryDelayMs = 1500;
constexpr UINT kSignInDelayMs = 6000;
constexpr UINT kSaveDelayMs = 400;
constexpr UINT kCoverCheckMs = 1000;
constexpr UINT kDisplaySettleMs = 700;
constexpr ULONGLONG kActivityCheckMs = 1000;

// Longer than any frame, so it only matters when the display stops reporting.
constexpr DWORD kFrameReadyTimeoutMs = 250;

constexpr std::size_t kMaxWaitHandles = 16;
constexpr int kMaxGraphicsFailures = 5;

enum MenuCommand : UINT { kMenuToggle = 1, kMenuIcons, kMenuSettings, kMenuQuit };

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
      settings_(store_.Load(UserDefaults())) {
    RunInBackgroundMode();
    CreateController();
    tray_ = std::make_unique<TrayIcon>(controller_, kTrayEvent, icon_, Text(Str::AppName, Language::English));
    monitor_ = std::make_unique<ActivityMonitor>(controller_, kActivityChanged);
    media_ = std::make_unique<MediaMonitor>([window = controller_] { PostMessageW(window, kTrackChanged, 0, 0); });

    if (desktop_.Locate()) {
        icons_.Bind(desktop_.IconView());
    }
    autostart::Refresh();
    if (settings_.wallpaperEnabled) {
        if (options_.atSignIn) {
            // The regular wallpaper stays visible until the desktop has settled.
            SetTimer(controller_, kRetryTimer, kSignInDelayMs, nullptr);
        } else {
            StartWallpaper();
        }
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
    media_.reset();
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
    std::vector<HANDLE> handles;
    std::vector<DisplaySurface*> running;
    while (!quitting_) {
        // While animating, the displays set the pace. Otherwise the thread sleeps until something happens.
        handles.assign(1, clock_.Handle());
        running.clear();
        DWORD timeout = INFINITE;
        bool paced = true;
        for (const auto& surface : surfaces_) {
            if (surface->State() != Activity::Running || handles.size() == kMaxWaitHandles) {
                continue;
            }
            running.push_back(surface.get());
            if (const HANDLE ready = surface->FrameReady()) {
                handles.push_back(ready);
                timeout = std::min(timeout, kFrameReadyTimeoutMs);
            } else {
                paced = false;
                timeout = std::min(timeout, surface->FrameMilliseconds());
            }
        }
        if (!paced) {
            handles.resize(1);
        }

        const DWORD count = static_cast<DWORD>(handles.size());
        const DWORD wake =
            MsgWaitForMultipleObjectsEx(count, handles.data(), timeout, QS_ALLINPUT, MWMO_INPUTAVAILABLE);

        // Frames come first: handling a message may replace the surfaces collected above.
        if (wake == WAIT_OBJECT_0) {
            OnClock();
        } else if (wake > WAIT_OBJECT_0 && wake < WAIT_OBJECT_0 + count) {
            DrawFrame(*running[wake - WAIT_OBJECT_0 - 1]);
        } else if (wake == WAIT_TIMEOUT) {
            ForEachSurface([this](DisplaySurface& surface) {
                if (surface.State() == Activity::Running) {
                    surface.DrawNextFrame(sound_.Levels());
                }
            });
        }
        if (!running.empty() && GetTickCount64() >= nextActivityCheck_) {
            UpdateActivity();
        }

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
    }
    return 0;
}

template <typename Operation>
bool Application::ForEachSurface(Operation&& operation) {
    try {
        for (const auto& surface : surfaces_) {
            operation(*surface);
        }
        return true;
    } catch (const HResultError& error) {
        HandleGraphicsFailure(error.what());
        return false;
    }
}

void Application::StartWallpaper() {
    try {
        if (!CreateSurfaces()) {
            StopWallpaper();
            RetryLater();
            return;
        }
    } catch (const HResultError& error) {
        HandleGraphicsFailure(error.what());
        return;
    }
    OnTrackChanged();
    UpdateActivity();
}

std::vector<DisplayInfo> Application::WantedDisplays() const {
    auto displays = EnumerateDisplays();
    if (displays.size() > 1 && (options_.preview || !settings_.allDisplays)) {
        displays.resize(1);
    }
    return displays;
}

bool Application::CreateSurfaces() {
    surfaces_.clear();
    if (!options_.preview) {
        if (!desktop_.Locate()) {
            return false;
        }
        icons_.Bind(desktop_.IconView());
    }
    for (const auto& display : WantedDisplays()) {
        // Posted, because the actions may replace the window that is reporting them.
        auto surface = std::make_unique<DisplaySurface>(
            display, DisplaySurface::Callbacks{
                         [this] { PostMessageW(controller_, kIconButtonClicked, 0, 0); },
                         [this](MediaCommand command) { media_->Send(command); },
                         [this](Point corner) {
                             PostMessageW(controller_, kMusicCardMoved, static_cast<WPARAM>(std::lround(corner.x)),
                                          static_cast<LPARAM>(std::lround(corner.y)));
                         }});
        const bool started = options_.preview ? surface->StartPreview(settings_)
                                              : surface->StartOnDesktop(desktop_, settings_, icons_.Visible());
        if (!started) {
            return false;
        }
        surfaces_.push_back(std::move(surface));
    }
    return !surfaces_.empty();
}

void Application::StopWallpaper() {
    KillTimer(controller_, kRetryTimer);
    KillTimer(controller_, kCoverTimer);
    clock_.Stop();
    surfaces_.clear();
    UpdateSources();
    desktop_.RepaintDesktop();
}

void Application::OnDisplaysChanged() {
    const auto displays = WantedDisplays();
    const bool same = std::equal(surfaces_.begin(), surfaces_.end(), displays.begin(), displays.end(),
                                 [](const auto& surface, const DisplayInfo& display) {
                                     return surface->Alive() && surface->Display().SamePlacement(display);
                                 });
    if (settings_.wallpaperEnabled && !same) {
        StopWallpaper();
        StartWallpaper();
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
    if (surfaces_.empty()) {
        return;
    }
    nextActivityCheck_ = GetTickCount64() + kActivityCheckMs;

    bool changed = false;
    bool suspended = false;
    const bool drawn = ForEachSurface([&](DisplaySurface& surface) {
        if (!surface.Alive()) {
            throw HResultError(E_HANDLE, "The desktop was replaced");
        }
        const Activity next =
            options_.preview ? Activity::Running : monitor_->Evaluate(settings_, surface.Display().monitor);
        surface.SetRelaxed(!options_.preview && !ActivityMonitor::DesktopHasFocus());
        if (next != Activity::Suspended) {
            surface.FindSnowLedges();
        }
        changed |= surface.SetActivity(next);
        suspended |= next == Activity::Suspended;
    });
    if (!drawn) {
        return;
    }
    UpdateSources();

    // Restoring a window that covers a display does not always change the focus, which is the event we rely on.
    // Set on every check, because the displays may have been asleep when the state last changed.
    if (suspended && monitor_->ScreenVisible()) {
        SetTimer(controller_, kCoverTimer, kCoverCheckMs, nullptr);
    } else {
        KillTimer(controller_, kCoverTimer);
    }
    if (changed) {
        ScheduleClock();
    }
}

void Application::UpdateSources() {
    const auto any = [this](auto&& condition) {
        return std::any_of(surfaces_.begin(), surfaces_.end(),
                           [&](const auto& surface) { return condition(surface->State()); });
    };
    sound_.Enable(settings_.soundReactive && any([](Activity state) { return state == Activity::Running; }));
    media_->Enable(settings_.showMusic && any([](Activity state) { return state != Activity::Suspended; }));
}

void Application::OnTrackChanged() {
    ForEachSurface([track = media_->Current()](DisplaySurface& surface) { surface.SetTrack(track); });
}

void Application::OnClock() {
    ForEachSurface([](DisplaySurface& surface) {
        if (surface.State() == Activity::Idle) {
            surface.DrawStill();
        }
    });
    ScheduleClock();
}

void Application::DrawFrame(DisplaySurface& surface) {
    try {
        surface.DrawNextFrame(sound_.Levels());
        graphicsFailures_ = 0;
    } catch (const HResultError& error) {
        HandleGraphicsFailure(error.what());
    }
}

void Application::ScheduleClock() {
    const bool idle = std::any_of(surfaces_.begin(), surfaces_.end(),
                                  [](const auto& surface) { return surface->State() == Activity::Idle; });
    if (!settings_.showClock || !idle) {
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
    if (previous.allDisplays != settings_.allDisplays) {
        OnDisplaysChanged();
        return;
    }
    if (ForEachSurface([this](DisplaySurface& surface) { surface.ApplySettings(desktop_, settings_); })) {
        UpdateActivity();
        ScheduleClock();
    }
}

void Application::SetIconsVisible(bool visible) {
    icons_.SetVisible(visible);
    iconsHiddenByUs_ = !visible;
    ForEachSurface([this](DisplaySurface& surface) { surface.SetIconsVisible(icons_.Visible()); });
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
        case kIconButtonClicked:
            SetIconsVisible(!icons_.Visible());
            return 0;
        case kTrackChanged:
            OnTrackChanged();
            return 0;
        case kMusicCardMoved: {
            Settings next = settings_;
            next.musicLeft = static_cast<int>(static_cast<INT_PTR>(wParam));
            next.musicTop = static_cast<int>(lParam);
            Change(next);
            return 0;
        }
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
            } else if (wParam == kDisplayTimer) {
                KillTimer(controller_, kDisplayTimer);
                OnDisplaysChanged();
            }
            return 0;
        case WM_DISPLAYCHANGE:
            // Connecting a display raises several of these, the last one describes the final arrangement.
            SetTimer(controller_, kDisplayTimer, kDisplaySettleMs, nullptr);
            return 0;
        case WM_SETTINGCHANGE:
            // The taskbar was moved, resized or hidden.
            if (wParam == SPI_SETWORKAREA) {
                SetTimer(controller_, kDisplayTimer, kDisplaySettleMs, nullptr);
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
