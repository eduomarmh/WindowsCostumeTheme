#include "ui/SettingsWindow.h"

#include "core/Text.h"
#include "core/UserDefaults.h"
#include "desktop/Autostart.h"
#include "resource.h"
#include "version.h"

#include <dwmapi.h>
#include <shellapi.h>

#include <cmath>

namespace costume::ui {
namespace {

constexpr wchar_t kClassName[] = L"CostumeThemeSettings";
constexpr DWORD kWindowStyle = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX | WS_CLIPCHILDREN;
constexpr int kNameFieldId = 100;

constexpr float kWidth = 900;
constexpr float kHeight = 610;
constexpr float kSidebar = 220;
constexpr float kContentLeft = kSidebar + 28;
constexpr float kContentRight = kWidth - 28;
constexpr float kRowsTop = 84;
constexpr float kRowGap = 8;
constexpr wchar_t kContactLink[] = L"https://wa.me/201559040904";

// Named in recent SDK headers only.
constexpr DWORD kUseDarkFrame = 20;
constexpr DWORD kCaptionColor = 35;

constexpr std::array kPageTitles{Str::NavGeneral, Str::NavIdentity, Str::NavAppearance, Str::NavEffects,
                                 Str::NavWinter, Str::NavPerformance, Str::NavAbout};

bool Contains(D2D1_RECT_F r, D2D1_POINT_2F p) {
    return p.x >= r.left && p.x < r.right && p.y >= r.top && p.y < r.bottom;
}

COLORREF ToColorRef(Color c) {
    const auto channel = [](float v) { return static_cast<BYTE>(std::lround(v * 255.0f)); };
    return RGB(channel(c.r), channel(c.g), channel(c.b));
}

}  // namespace

SettingsWindow::SettingsWindow(SettingsHost& host, HICON icon) : host_(host) {
    const HINSTANCE instance = GetModuleHandleW(nullptr);
    WNDCLASSEXW windowClass{};
    windowClass.cbSize = sizeof(windowClass);
    windowClass.lpfnWndProc = WindowProc;
    windowClass.hInstance = instance;
    windowClass.hIcon = icon;
    windowClass.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    windowClass.lpszClassName = kClassName;
    RegisterClassExW(&windowClass);

    fieldBrush_ = CreateSolidBrush(ToColorRef(palette::kControl));
    window_ = CreateWindowExW(0, kClassName, Text(Str::AppName, Language::English), kWindowStyle, CW_USEDEFAULT,
                              CW_USEDEFAULT, 100, 100, nullptr, nullptr, instance, this);

    const BOOL dark = TRUE;
    const COLORREF caption = ToColorRef(palette::kWindow);
    DwmSetWindowAttribute(window_, kUseDarkFrame, &dark, sizeof(dark));
    DwmSetWindowAttribute(window_, kCaptionColor, &caption, sizeof(caption));

    nameField_ = CreateWindowExW(0, L"EDIT", host_.Current().displayName.c_str(), WS_CHILD | ES_AUTOHSCROLL, 0, 0, 10,
                                 10, window_, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kNameFieldId)), instance,
                                 nullptr);
    SendMessageW(nameField_, EM_SETLIMITTEXT, kMaxNameLength, 0);

    ResizeForDpi(GetDpiForWindow(window_), nullptr);
    ShowPage(Page::General);
    ShowWindow(window_, SW_SHOWNORMAL);
    BringToFront();
}

SettingsWindow::~SettingsWindow() {
    if (window_) {
        SetWindowLongPtrW(window_, GWLP_USERDATA, 0);
        DestroyWindow(window_);
    }
    DeleteObject(nameFont_);
    DeleteObject(fieldBrush_);
}

void SettingsWindow::BringToFront() const {
    if (IsIconic(window_)) {
        ShowWindow(window_, SW_RESTORE);
    }
    SetForegroundWindow(window_);
}

void SettingsWindow::ResizeForDpi(UINT dpi, const RECT* suggested) {
    RECT frame{0, 0, MulDiv(static_cast<int>(kWidth), static_cast<int>(dpi), 96),
               MulDiv(static_cast<int>(kHeight), static_cast<int>(dpi), 96)};
    AdjustWindowRectExForDpi(&frame, kWindowStyle, FALSE, 0, dpi);
    const int width = frame.right - frame.left;
    const int height = frame.bottom - frame.top;

    POINT origin{(GetSystemMetrics(SM_CXSCREEN) - width) / 2, (GetSystemMetrics(SM_CYSCREEN) - height) / 2};
    if (suggested) {
        origin = {suggested->left, suggested->top};
    }
    SetWindowPos(window_, nullptr, origin.x, origin.y, width, height, SWP_NOZORDER | SWP_NOACTIVATE);

    DeleteObject(nameFont_);
    nameFont_ = CreateFontW(-MulDiv(14, static_cast<int>(dpi), 96), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                            DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                            DEFAULT_PITCH | FF_DONTCARE, L"Segoe UI");
    SendMessageW(nameField_, WM_SETFONT, reinterpret_cast<WPARAM>(nameFont_), TRUE);
    PlaceNameField();
}

template <typename Edit>
void SettingsWindow::Modify(Edit&& edit) {
    Settings next = host_.Current();
    edit(next);
    host_.Change(next);
    Refresh();
}

Toggle SettingsWindow::Bind(bool Settings::*member) {
    return {[this, member] { return host_.Current().*member; },
            [this, member](bool value) { Modify([&](Settings& s) { s.*member = value; }); }};
}

Slider SettingsWindow::Bind(int Settings::*member) {
    return {[this, member] { return host_.Current().*member; },
            [this, member](int value) { Modify([&](Settings& s) { s.*member = value; }); }};
}

template <typename Enum>
Choice SettingsWindow::Bind(Enum Settings::*member, Str first, Str second) {
    const Language language = host_.Current().language;
    return {{Text(first, language), Text(second, language)},
            [this, member] { return static_cast<int>(host_.Current().*member); },
            [this, member](int value) { Modify([&](Settings& s) { s.*member = static_cast<Enum>(value); }); }};
}

std::vector<Row> SettingsWindow::BuildRows() {
    switch (page_) {
        case Page::General: {
            Choice language = Bind(&Settings::language, Str::English, Str::Arabic);
            language.set = [this](int value) {
                Modify([&](Settings& s) { s.language = static_cast<Language>(value); });
                // The row that is handling this click must stay alive until the click is finished.
                PostMessageW(window_, WM_APP, 0, 0);
            };
            return {
                {Str::LanguageLabel, Str::LanguageHint, std::move(language)},
                {Str::EnabledLabel, Str::EnabledHint, Bind(&Settings::wallpaperEnabled)},
                {Str::AllDisplaysLabel, Str::AllDisplaysHint, Bind(&Settings::allDisplays)},
                {Str::StartupLabel, Str::StartupHint,
                 Toggle{[] { return autostart::IsEnabled(); },
                        [this](bool enabled) {
                            autostart::SetEnabled(enabled);
                            Refresh();
                        }}},
                {Str::IconButtonLabel, Str::IconButtonHint, Bind(&Settings::showIconButton)},
                {Str::DesktopIconsLabel, Str::DesktopIconsHint,
                 Toggle{[this] { return host_.IconsVisible(); },
                        [this](bool visible) {
                            host_.SetIconsVisible(visible);
                            Refresh();
                        }}},
            };
        }
        case Page::Identity:
            return {
                {Str::NameLabel, Str::NameHint, NameField{}},
                {Str::ShowNameLabel, Str::ShowNameHint, Bind(&Settings::showName)},
                {Str::ClockLabel, Str::ClockHint, Bind(&Settings::showClock)},
                {Str::DateLabel, Str::DateHint, Bind(&Settings::showDate)},
                {Str::TimeFormatLabel, Str::TimeFormatHint, Bind(&Settings::use24Hour, Str::Hours12, Str::Hours24)},
                {Str::SecondsLabel, Str::SecondsHint, Bind(&Settings::showSeconds)},
                {Str::ClockLanguageLabel, Str::ClockLanguageHint,
                 Bind(&Settings::clockLanguage, Str::English, Str::Arabic)},
            };
        case Page::Appearance: {
            Slider accent = Bind(&Settings::accent);
            return {
                {Str::AccentLabel, Str::AccentHint, Swatches{accent.get, accent.set}},
                {Str::MotionLabel, Str::MotionHint, Bind(&Settings::motion)},
                {Str::GlowLabel, Str::GlowHint, Bind(&Settings::glow)},
            };
        }
        case Page::Effects:
            return {
                {Str::ParticlesLabel, Str::ParticlesHint, Bind(&Settings::particles)},
                {Str::ParallaxLabel, Str::ParallaxHint, Bind(&Settings::pointerParallax)},
                {Str::SoundLabel, Str::SoundHint, Bind(&Settings::soundReactive)},
                {Str::MusicLabel, Str::MusicHint, Bind(&Settings::showMusic)},
                {Str::MusicPlaceLabel, Str::MusicPlaceHint, Button{Str::ResetButton, [this] {
                     Modify([](Settings& s) {
                         s.musicLeft = kDefaultMusicLeft;
                         s.musicTop = kDefaultMusicTop;
                     });
                 }}},
            };
        case Page::Winter:
            return {
                {Str::WinterLabel, Str::WinterHint, Bind(&Settings::winter)},
                {Str::SnowfallLabel, Str::SnowfallHint, Bind(&Settings::snowfall)},
                {Str::SnowballsLabel, Str::SnowballsHint, Bind(&Settings::snowballs)},
            };
        case Page::Performance: {
            Choice frameRate;
            for (const int rate : kFrameRates) {
                frameRate.options.push_back(std::to_wstring(rate));
            }
            frameRate.get = [this] {
                const auto found = std::find(kFrameRates.begin(), kFrameRates.end(), host_.Current().frameRate);
                return static_cast<int>(found - kFrameRates.begin());
            };
            frameRate.set = [this](int index) {
                Modify([&](Settings& s) { s.frameRate = kFrameRates[static_cast<std::size_t>(index)]; });
            };
            return {
                {Str::PauseLabel, Str::PauseHint, Bind(&Settings::pausePolicy, Str::PauseDesktop, Str::PauseCovered)},
                {Str::FrameRateLabel, Str::FrameRateHint, std::move(frameRate)},
                {Str::BatteryLabel, Str::BatteryHint, Bind(&Settings::pauseOnBattery)},
            };
        }
        default:
            return {
                {Str::DeveloperName, Str::CompanyName, Developer{[this] {
                     ShellExecuteW(window_, L"open", kContactLink, nullptr, nullptr, SW_SHOWNORMAL);
                 }}},
                {Str::VersionLabel, Str::VersionHint, Caption{COSTUME_VERSION}},
                {Str::ResetLabel, Str::ResetHint, Button{Str::ResetButton, [this] {
                     Settings defaults = UserDefaults();
                     defaults.language = host_.Current().language;
                     host_.Change(defaults);
                     SetWindowTextW(nameField_, defaults.displayName.c_str());
                     Refresh();
                 }}},
                {Str::QuitLabel, Str::QuitHint, Button{Str::QuitButton, [this] { host_.Quit(); }}},
            };
    }
}

void SettingsWindow::ShowPage(Page page) {
    page_ = page;
    rows_ = BuildRows();
    dragged_.reset();
    hovered_.reset();
    focus_ = static_cast<int>(page);
    ShowWindow(nameField_, page == Page::Identity ? SW_SHOW : SW_HIDE);
    PlaceNameField();
    Refresh();
}

void SettingsWindow::Relocalize() {
    const int focus = focus_;
    ShowPage(page_);
    focus_ = focus;
}

void SettingsWindow::PlaceNameField() {
    if (page_ != Page::Identity || !nameField_) {
        return;
    }
    const bool rightToLeft = host_.Current().language == Language::Arabic;
    auto rect = ControlRect(0);
    if (rightToLeft) {
        rect = {kWidth - rect.right, rect.top, kWidth - rect.left, rect.bottom};
    }
    const float scale = static_cast<float>(GetDpiForWindow(window_)) / 96.0f;
    const auto px = [scale](float value) { return static_cast<int>(std::lround(value * scale)); };
    SetWindowPos(nameField_, nullptr, px(rect.left + 10), px(rect.top + 6), px(rect.right - rect.left - 20),
                 px(rect.bottom - rect.top - 11), SWP_NOZORDER | SWP_NOACTIVATE);
}

D2D1_RECT_F SettingsWindow::PageRect(int index) const {
    const float top = kRowsTop + static_cast<float>(index) * 46;
    return {14, top, kSidebar - 14, top + 40};
}

D2D1_RECT_F SettingsWindow::RowRect(std::size_t index) const {
    float top = kRowsTop;
    for (std::size_t i = 0; i < index; ++i) {
        top += RowHeight(rows_[i].control) + kRowGap;
    }
    return {kContentLeft, top, kContentRight, top + RowHeight(rows_[index].control)};
}

D2D1_RECT_F SettingsWindow::ControlRect(std::size_t index) const {
    const auto row = RowRect(index);
    const float right = row.right - 18;
    const float height = ControlHeight(rows_[index].control);
    const float top = (row.top + row.bottom - height) / 2;
    return {right - ControlWidth(rows_[index].control), top, right, top + height};
}

Color SettingsWindow::Accent() const {
    const auto [r, g, b] = kAccents[static_cast<std::size_t>(host_.Current().accent)];
    // Slightly softened, a fully saturated color is tiring next to text.
    return {r * 0.80f + 0.06f, g * 0.80f + 0.06f, b * 0.80f + 0.06f};
}

void SettingsWindow::DrawPageIcon(Canvas& canvas, Page page, D2D1_POINT_2F c, Color color) const {
    constexpr float kStroke = 1.6f;
    switch (page) {
        case Page::General:
            for (const auto& [dy, knob] : {std::pair{-5.0f, 3.0f}, {0.0f, -3.0f}, {5.0f, 1.0f}}) {
                canvas.Line({c.x - 7, c.y + dy}, {c.x + 7, c.y + dy}, color, kStroke);
                canvas.FillCircle({c.x + knob, c.y + dy}, 2.4f, color);
            }
            break;
        case Page::Identity:
            canvas.StrokeCircle(c, 7.5f, color, kStroke);
            canvas.Line(c, {c.x, c.y - 4.5f}, color, kStroke);
            canvas.Line(c, {c.x + 3.5f, c.y + 1.5f}, color, kStroke);
            break;
        case Page::Appearance:
            canvas.Line({c.x, c.y - 8}, {c.x + 7, c.y}, color, kStroke);
            canvas.Line({c.x + 7, c.y}, {c.x, c.y + 8}, color, kStroke);
            canvas.Line({c.x, c.y + 8}, {c.x - 7, c.y}, color, kStroke);
            canvas.Line({c.x - 7, c.y}, {c.x, c.y - 8}, color, kStroke);
            canvas.Line({c.x - 7, c.y}, {c.x + 7, c.y}, color, kStroke);
            break;
        case Page::Effects:
            // A spark with a long and a short pair of rays.
            canvas.Line({c.x, c.y - 8}, {c.x, c.y + 8}, color, kStroke);
            canvas.Line({c.x - 8, c.y}, {c.x + 8, c.y}, color, kStroke);
            canvas.Line({c.x - 4, c.y - 4}, {c.x + 4, c.y + 4}, color, kStroke);
            canvas.Line({c.x - 4, c.y + 4}, {c.x + 4, c.y - 4}, color, kStroke);
            break;
        case Page::Winter:
            // A snowflake of three crossed needles with a hexagon around the center.
            for (int i = 0; i < 6; ++i) {
                const float angle = 1.0471976f * static_cast<float>(i);
                const float next = angle + 1.0471976f;
                canvas.Line(c, {c.x + 8 * std::sin(angle), c.y - 8 * std::cos(angle)}, color, kStroke);
                canvas.Line({c.x + 4 * std::sin(angle), c.y - 4 * std::cos(angle)},
                            {c.x + 4 * std::sin(next), c.y - 4 * std::cos(next)}, color, 1.2f);
            }
            break;
        case Page::Performance:
            canvas.Line({c.x - 6, c.y + 6}, {c.x - 6, c.y + 1}, color, 2.6f);
            canvas.Line({c.x, c.y + 6}, {c.x, c.y - 3}, color, 2.6f);
            canvas.Line({c.x + 6, c.y + 6}, {c.x + 6, c.y - 7}, color, 2.6f);
            break;
        default:
            canvas.StrokeCircle(c, 7.5f, color, kStroke);
            canvas.Line({c.x, c.y - 0.5f}, {c.x, c.y + 3.5f}, color, kStroke);
            canvas.FillCircle({c.x, c.y - 3.6f}, 1.1f, color);
            break;
    }
}

void SettingsWindow::DrawSidebar(Canvas& canvas, Color accent) const {
    const Language language = host_.Current().language;
    canvas.FillRound({-12, -12, kSidebar, kHeight + 12}, 0, palette::kSidebar);
    canvas.Line({kSidebar, 0}, {kSidebar, kHeight}, palette::kBorder, 1);
    canvas.Image(IDR_APP_LOGO, {22, 25, 56, 59});
    canvas.Text(L"Costume Theme", {66, 26, kSidebar - 6, 58}, Font::Label, palette::kText);

    for (int i = 0; i < kPageCount; ++i) {
        const auto rect = PageRect(i);
        const bool active = i == static_cast<int>(page_);
        if (active) {
            canvas.FillRound(rect, 8, palette::kCardHover);
            canvas.FillRound({rect.left, rect.top + 11, rect.left + 3, rect.bottom - 11}, 1.5f, accent);
        }
        if (showFocus_ && focus_ == i) {
            canvas.StrokeRound(rect, 8, accent, 1.5f);
        }
        const float y = (rect.top + rect.bottom) / 2;
        DrawPageIcon(canvas, static_cast<Page>(i), {rect.left + 24, y}, active ? accent : palette::kMuted);
        canvas.Text(Text(kPageTitles[static_cast<std::size_t>(i)], language),
                    {rect.left + 46, rect.top, rect.right - 6, rect.bottom}, Font::Control,
                    active ? palette::kText : palette::kMuted);
    }
}

void SettingsWindow::DrawDeveloper(Canvas& canvas, D2D1_RECT_F rect) const {
    constexpr float kLogo = 72;
    const Language language = host_.Current().language;
    const float top = (rect.top + rect.bottom - kLogo) / 2;
    canvas.Image(IDR_COMPANY_LOGO, {rect.left + 18, top, rect.left + 18 + kLogo, top + kLogo});

    const float left = rect.left + 18 + kLogo + 18;
    const float right = rect.right - 80;
    const auto line = [&](Str text, float offset, Font font, Color color) {
        canvas.Text(Text(text, language), {left, rect.top + offset, right, rect.top + offset + 22}, font, color);
    };
    line(Str::DeveloperRole, 9, Font::Hint, palette::kMuted);
    line(Str::DeveloperName, 30, Font::Label, palette::kText);
    line(Str::CompanyName, 54, Font::Control, palette::kText);
    line(Str::CompanyTagline, 75, Font::Hint, palette::kMuted);
}

void SettingsWindow::DrawRow(Canvas& canvas, std::size_t index, Color accent) const {
    const Language language = host_.Current().language;
    const Row& row = rows_[index];
    const auto rect = RowRect(index);
    const auto control = ControlRect(index);
    const bool focused = showFocus_ && focus_ == kPageCount + static_cast<int>(index);

    canvas.FillRound(rect, 10, hovered_ == index ? palette::kCardHover : palette::kCard);
    canvas.StrokeRound(rect, 10, focused ? accent : palette::kBorder, focused ? 1.5f : 1.0f);

    if (std::holds_alternative<Developer>(row.control)) {
        DrawDeveloper(canvas, rect);
        DrawControl(canvas, row.control, control, {language, accent});
        return;
    }

    const float textRight = control.left - 16;
    canvas.Text(Text(row.label, language), {rect.left + 18, rect.top + 11, textRight, rect.top + 33}, Font::Label,
                palette::kText);
    canvas.Text(Text(row.hint, language), {rect.left + 18, rect.top + 33, textRight, rect.top + 53}, Font::Hint,
                palette::kMuted);
    DrawControl(canvas, row.control, control, {language, accent});
}

void SettingsWindow::Paint() {
    if (!canvas_) {
        canvas_ = std::make_unique<Canvas>(window_);
    }
    const Language language = host_.Current().language;
    const Color accent = Accent();

    canvas_->SetDirection(language == Language::Arabic);
    canvas_->Begin();
    canvas_->Clear(palette::kWindow);
    DrawSidebar(*canvas_, accent);
    canvas_->Text(Text(kPageTitles[static_cast<std::size_t>(page_)], language),
                  {kContentLeft, 24, kContentRight, 62}, Font::Heading, palette::kText);
    for (std::size_t i = 0; i < rows_.size(); ++i) {
        DrawRow(*canvas_, i, accent);
    }
    if (!canvas_->End()) {
        canvas_.reset();
        Refresh();
    }
}

D2D1_POINT_2F SettingsWindow::ToLayout(LPARAM position) const {
    const float scale = 96.0f / static_cast<float>(GetDpiForWindow(window_));
    const float x = static_cast<float>(GET_X_LPARAM(position)) * scale;
    const float y = static_cast<float>(GET_Y_LPARAM(position)) * scale;
    return {host_.Current().language == Language::Arabic ? kWidth - x : x, y};
}

void SettingsWindow::OnMouseDown(D2D1_POINT_2F point) {
    showFocus_ = false;
    SetFocus(window_);
    for (int i = 0; i < kPageCount; ++i) {
        if (Contains(PageRect(i), point)) {
            ShowPage(static_cast<Page>(i));
            return;
        }
    }
    for (std::size_t i = 0; i < rows_.size(); ++i) {
        const auto rect = ControlRect(i);
        if (Contains(rect, point)) {
            focus_ = kPageCount + static_cast<int>(i);
            dragged_ = i;
            SetCapture(window_);
            // Copied because a handler may replace the rows or close the window.
            const Control control = rows_[i].control;
            PressControl(control, (point.x - rect.left) / (rect.right - rect.left), false);
            return;
        }
    }
}

void SettingsWindow::OnMouseMove(D2D1_POINT_2F point) {
    if (dragged_) {
        const auto rect = ControlRect(*dragged_);
        PressControl(rows_[*dragged_].control, (point.x - rect.left) / (rect.right - rect.left), true);
        return;
    }
    std::optional<std::size_t> hovered;
    for (std::size_t i = 0; i < rows_.size(); ++i) {
        if (Contains(RowRect(i), point)) {
            hovered = i;
        }
    }
    if (hovered != hovered_) {
        hovered_ = hovered;
        TRACKMOUSEEVENT track{sizeof(track), TME_LEAVE, window_, 0};
        TrackMouseEvent(&track);
        Refresh();
    }
}

void SettingsWindow::MoveFocus(int direction) {
    const int count = kPageCount + static_cast<int>(rows_.size());
    focus_ = (focus_ + direction + count) % count;
    showFocus_ = true;
    const bool onNameField = page_ == Page::Identity && focus_ == kPageCount;
    SetFocus(onNameField ? nameField_ : window_);
    Refresh();
}

bool SettingsWindow::PreTranslate(const MSG& message) {
    const bool ours = message.hwnd == window_ || message.hwnd == nameField_;
    if (!ours || message.message != WM_KEYDOWN) {
        return false;
    }
    if (message.wParam == VK_TAB) {
        MoveFocus(GetKeyState(VK_SHIFT) < 0 ? -1 : 1);
        return true;
    }
    if (message.wParam == VK_ESCAPE) {
        PostMessageW(window_, WM_CLOSE, 0, 0);
        return true;
    }
    return message.hwnd == window_ && OnKey(message.wParam);
}

bool SettingsWindow::OnKey(WPARAM key) {
    const bool rightToLeft = host_.Current().language == Language::Arabic;
    const bool onPage = focus_ < kPageCount;
    int direction = 0;
    switch (key) {
        case VK_UP:
            MoveFocus(-1);
            return true;
        case VK_DOWN:
            MoveFocus(1);
            return true;
        case VK_LEFT:
            direction = rightToLeft ? 1 : -1;
            break;
        case VK_RIGHT:
            direction = rightToLeft ? -1 : 1;
            break;
        case VK_SPACE:
        case VK_RETURN:
            break;
        default:
            return false;
    }
    if (onPage) {
        if (direction == 0) {
            ShowPage(static_cast<Page>(focus_));
        }
        return true;
    }
    const Control control = rows_[static_cast<std::size_t>(focus_ - kPageCount)].control;
    KeyControl(control, direction);
    return true;
}

LRESULT CALLBACK SettingsWindow::WindowProc(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    if (message == WM_NCCREATE) {
        const auto* create = reinterpret_cast<const CREATESTRUCTW*>(lParam);
        auto* self = static_cast<SettingsWindow*>(create->lpCreateParams);
        self->window_ = window;
        SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
    }
    auto* self = reinterpret_cast<SettingsWindow*>(GetWindowLongPtrW(window, GWLP_USERDATA));
    return self ? self->Handle(message, wParam, lParam) : DefWindowProcW(window, message, wParam, lParam);
}

LRESULT SettingsWindow::Handle(UINT message, WPARAM wParam, LPARAM lParam) {
    switch (message) {
        case WM_PAINT: {
            PAINTSTRUCT paint;
            BeginPaint(window_, &paint);
            Paint();
            EndPaint(window_, &paint);
            return 0;
        }
        case WM_ERASEBKGND:
            return 1;
        case WM_SIZE:
            if (canvas_) {
                canvas_->Resize();
            }
            return 0;
        case WM_DPICHANGED:
            ResizeForDpi(HIWORD(wParam), reinterpret_cast<const RECT*>(lParam));
            return 0;
        case WM_LBUTTONDOWN:
            OnMouseDown(ToLayout(lParam));
            return 0;
        case WM_MOUSEMOVE:
            OnMouseMove(ToLayout(lParam));
            return 0;
        case WM_LBUTTONUP:
            ReleaseCapture();
            return 0;
        case WM_CAPTURECHANGED:
            dragged_.reset();
            return 0;
        case WM_MOUSELEAVE:
            hovered_.reset();
            Refresh();
            return 0;
        case WM_COMMAND:
            // The control already reports its initial text while it is being created.
            if (nameField_ && LOWORD(wParam) == kNameFieldId && HIWORD(wParam) == EN_CHANGE) {
                wchar_t name[kMaxNameLength + 1]{};
                GetWindowTextW(nameField_, name, ARRAYSIZE(name));
                Modify([&](Settings& s) { s.displayName = SanitizeName(name, kMaxNameLength); });
            }
            return 0;
        case WM_CTLCOLOREDIT: {
            const auto context = reinterpret_cast<HDC>(wParam);
            SetTextColor(context, ToColorRef(palette::kText));
            SetBkColor(context, ToColorRef(palette::kControl));
            return reinterpret_cast<LRESULT>(fieldBrush_);
        }
        case WM_APP:
            Relocalize();
            return 0;
        case WM_CLOSE:
            host_.SettingsClosed();
            return 0;
        default:
            return DefWindowProcW(window_, message, wParam, lParam);
    }
}

}  // namespace costume::ui
