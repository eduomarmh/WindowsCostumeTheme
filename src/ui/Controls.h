#pragma once

#include "core/Strings.h"
#include "ui/Canvas.h"

#include <functional>
#include <string>
#include <variant>
#include <vector>

namespace costume::ui {

struct Toggle {
    std::function<bool()> get;
    std::function<void(bool)> set;
};

struct Slider {
    std::function<int()> get;
    std::function<void(int)> set;
};

struct Choice {
    std::vector<std::wstring> options;
    std::function<int()> get;
    std::function<void(int)> set;
};

struct Swatches {
    std::function<int()> get;
    std::function<void(int)> set;
};

struct Button {
    Str label;
    std::function<void()> press;
};

// Only reserves the space; the native edit control placed on top handles input methods and selection.
struct NameField {};

// Card with the author of the program. Pressing the button opens a chat.
struct Developer {
    std::function<void()> contact;
};

struct Caption {
    std::wstring text;
};

using Control = std::variant<Toggle, Slider, Choice, Swatches, Button, NameField, Developer, Caption>;

struct Row {
    Str label;
    Str hint;
    Control control;
};

struct ControlStyle {
    Language language;
    Color accent;
};

float ControlWidth(const Control& control);
void DrawControl(Canvas& canvas, const Control& control, D2D1_RECT_F bounds, const ControlStyle& style);

// position is 0..1 across the control in reading order. dragging is true for moves after the first press.
void PressControl(const Control& control, float position, bool dragging);

// direction is -1 or 1 for the arrow keys and 0 for Enter or Space.
void KeyControl(const Control& control, int direction);

float RowHeight(const Control& control);
float ControlHeight(const Control& control);

}  // namespace costume::ui
