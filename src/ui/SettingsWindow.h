#pragma once

#include "core/Settings.h"
#include "ui/Controls.h"

#include <memory>
#include <optional>
#include <vector>

namespace costume::ui {

// What the settings window needs from the application.
class SettingsHost {
public:
    virtual ~SettingsHost() = default;

    virtual const Settings& Current() const = 0;
    virtual void Change(const Settings& settings) = 0;
    virtual bool IconsVisible() const = 0;
    virtual void SetIconsVisible(bool visible) = 0;
    virtual void SettingsClosed() = 0;
    virtual void Quit() = 0;
};

class SettingsWindow {
public:
    SettingsWindow(SettingsHost& host, HICON icon);
    ~SettingsWindow();

    SettingsWindow(const SettingsWindow&) = delete;
    SettingsWindow& operator=(const SettingsWindow&) = delete;

    void BringToFront() const;
    void Refresh() const { InvalidateRect(window_, nullptr, FALSE); }

    // Lets the window handle Tab and Ctrl+Tab before the edit control sees them.
    bool PreTranslate(const MSG& message);

private:
    enum class Page { General, Identity, Appearance, Effects, Winter, Performance, About, Count };
    static constexpr int kPageCount = static_cast<int>(Page::Count);

    static LRESULT CALLBACK WindowProc(HWND, UINT, WPARAM, LPARAM);
    LRESULT Handle(UINT message, WPARAM wParam, LPARAM lParam);

    template <typename Edit>
    void Modify(Edit&& edit);
    Toggle Bind(bool Settings::*member);
    Slider Bind(int Settings::*member);
    template <typename Enum>
    Choice Bind(Enum Settings::*member, Str first, Str second);
    std::vector<Row> BuildRows();

    void ShowPage(Page page);
    void Relocalize();
    void PlaceNameField();
    void ResizeForDpi(UINT dpi, const RECT* suggested);

    void Paint();
    void DrawSidebar(Canvas& canvas, Color accent) const;
    void DrawPageIcon(Canvas& canvas, Page page, D2D1_POINT_2F center, Color color) const;
    void DrawDeveloper(Canvas& canvas, D2D1_RECT_F rect) const;
    void DrawRow(Canvas& canvas, std::size_t index, Color accent) const;

    D2D1_RECT_F RowRect(std::size_t index) const;
    D2D1_RECT_F ControlRect(std::size_t index) const;
    D2D1_RECT_F PageRect(int index) const;

    D2D1_POINT_2F ToLayout(LPARAM position) const;
    void OnMouseDown(D2D1_POINT_2F point);
    void OnMouseMove(D2D1_POINT_2F point);
    bool OnKey(WPARAM key);
    void MoveFocus(int direction);
    Color Accent() const;

    SettingsHost& host_;
    HWND window_ = nullptr;
    HWND nameField_ = nullptr;
    HFONT nameFont_ = nullptr;
    HBRUSH fieldBrush_ = nullptr;
    std::unique_ptr<Canvas> canvas_;

    Page page_ = Page::General;
    std::vector<Row> rows_;
    std::optional<std::size_t> dragged_;
    std::optional<std::size_t> hovered_;
    int focus_ = 0;  // Pages first, then the rows of the current page.
    bool showFocus_ = false;
};

}  // namespace costume::ui
