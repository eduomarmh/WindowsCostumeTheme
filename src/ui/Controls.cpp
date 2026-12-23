#include "ui/Controls.h"

#include <algorithm>
#include <cmath>

namespace costume::ui {
namespace {

constexpr float kSliderTrack = 200;
constexpr float kSliderValue = 48;
constexpr float kSwatchPitch = 38;
constexpr int kSliderStep = 5;
constexpr float kContactSize = 46;

template <typename... Handlers>
struct Overloaded : Handlers... {
    using Handlers::operator()...;
};
template <typename... Handlers>
Overloaded(Handlers...) -> Overloaded<Handlers...>;

int SegmentAt(float position, std::size_t count) {
    return std::clamp(static_cast<int>(position * static_cast<float>(count)), 0, static_cast<int>(count) - 1);
}

float CenterY(D2D1_RECT_F r) { return (r.top + r.bottom) / 2; }

void Draw(Canvas& canvas, const Toggle& toggle, D2D1_RECT_F r, const ControlStyle& style) {
    const bool on = toggle.get();
    const float y = CenterY(r);
    canvas.FillRound({r.left, y - 12, r.right, y + 12}, 12, on ? style.accent : palette::kControl);
    canvas.FillCircle({on ? r.right - 12 : r.left + 12, y}, 8, on ? palette::kOnAccent : palette::kMuted);
}

void Draw(Canvas& canvas, const Slider& slider, D2D1_RECT_F r, const ControlStyle& style) {
    const int value = slider.get();
    const float y = CenterY(r);
    const float knob = r.left + kSliderTrack * static_cast<float>(value) / 100.0f;
    canvas.FillRound({r.left, y - 2, r.left + kSliderTrack, y + 2}, 2, palette::kControl);
    canvas.FillRound({r.left, y - 2, knob, y + 2}, 2, style.accent);
    canvas.FillCircle({knob, y}, 8, style.accent);
    canvas.FillCircle({knob, y}, 3, palette::kOnAccent);
    canvas.Text(std::to_wstring(value), {r.right - kSliderValue + 14, r.top, r.right, r.bottom}, Font::Control,
                palette::kText, Align::Center);
}

void Draw(Canvas& canvas, const Choice& choice, D2D1_RECT_F r, const ControlStyle& style) {
    canvas.FillRound(r, 8, palette::kControl);
    const float width = (r.right - r.left) / static_cast<float>(choice.options.size());
    const int selected = choice.get();
    for (std::size_t i = 0; i < choice.options.size(); ++i) {
        const float left = r.left + width * static_cast<float>(i);
        const D2D1_RECT_F cell{left + 3, r.top + 3, left + width - 3, r.bottom - 3};
        const bool active = static_cast<int>(i) == selected;
        if (active) {
            canvas.FillRound(cell, 6, style.accent);
        }
        canvas.Text(choice.options[i], cell, Font::Control, active ? palette::kOnAccent : palette::kText,
                    Align::Center);
    }
}

void Draw(Canvas& canvas, const Swatches& swatches, D2D1_RECT_F r, const ControlStyle&) {
    const int selected = swatches.get();
    for (std::size_t i = 0; i < kAccents.size(); ++i) {
        const D2D1_POINT_2F center{r.left + kSwatchPitch * (static_cast<float>(i) + 0.5f), CenterY(r)};
        const auto [red, green, blue] = kAccents[i];
        canvas.FillCircle(center, 10, {red * 0.85f, green * 0.85f, blue * 0.85f});
        if (static_cast<int>(i) == selected) {
            canvas.StrokeCircle(center, 14, palette::kText, 1.6f);
        }
    }
}

void Draw(Canvas& canvas, const Button& button, D2D1_RECT_F r, const ControlStyle& style) {
    canvas.FillRound(r, 8, palette::kControl);
    canvas.Text(Text(button.label, style.language), r, Font::Control, palette::kText, Align::Center);
}

void Draw(Canvas& canvas, const Developer&, D2D1_RECT_F r, const ControlStyle&) {
    const D2D1_POINT_2F center{(r.left + r.right) / 2, CenterY(r)};
    canvas.FillCircle(center, kContactSize / 2, palette::kChat);

    // Speech bubble with three dots.
    canvas.StrokeCircle(center, 10, palette::kOnChat, 2);
    canvas.Line({center.x - 9, center.y + 5}, {center.x - 11, center.y + 11}, palette::kOnChat, 2);
    canvas.Line({center.x - 11, center.y + 11}, {center.x - 5, center.y + 9}, palette::kOnChat, 2);
    for (const float x : {-4.5f, 0.0f, 4.5f}) {
        canvas.FillCircle({center.x + x, center.y}, 1.5f, palette::kOnChat);
    }
}

void Draw(Canvas& canvas, const NameField&, D2D1_RECT_F r, const ControlStyle&) {
    canvas.FillRound(r, 8, palette::kControl);
}

void Draw(Canvas& canvas, const Caption& caption, D2D1_RECT_F r, const ControlStyle&) {
    canvas.Text(caption.text, r, Font::Control, palette::kMuted, Align::Center);
}

}  // namespace

float ControlWidth(const Control& control) {
    return std::visit(Overloaded{
                          [](const Toggle&) { return 46.0f; },
                          [](const Slider&) { return kSliderTrack + kSliderValue; },
                          [](const Choice& c) { return c.options.size() > 2 ? 210.0f : 256.0f; },
                          [](const Swatches&) { return kSwatchPitch * static_cast<float>(kAccents.size()); },
                          [](const Button&) { return 120.0f; },
                          [](const NameField&) { return 240.0f; },
                          [](const Developer&) { return kContactSize; },
                          [](const Caption&) { return 80.0f; },
                      },
                      control);
}

float RowHeight(const Control& control) { return std::holds_alternative<Developer>(control) ? 108.0f : 64.0f; }

float ControlHeight(const Control& control) {
    return std::holds_alternative<Developer>(control) ? kContactSize : 32.0f;
}

void DrawControl(Canvas& canvas, const Control& control, D2D1_RECT_F bounds, const ControlStyle& style) {
    std::visit([&](const auto& c) { Draw(canvas, c, bounds, style); }, control);
}

void PressControl(const Control& control, float position, bool dragging) {
    if (const auto* slider = std::get_if<Slider>(&control)) {
        const float track = position * (kSliderTrack + kSliderValue) / kSliderTrack;
        slider->set(static_cast<int>(std::lround(std::clamp(track, 0.0f, 1.0f) * 100.0f)));
        return;
    }
    if (dragging) {
        return;
    }
    std::visit(Overloaded{
                   [](const Toggle& c) { c.set(!c.get()); },
                   [position](const Choice& c) { c.set(SegmentAt(position, c.options.size())); },
                   [position](const Swatches& c) { c.set(SegmentAt(position, kAccents.size())); },
                   [](const Button& c) { c.press(); },
                   [](const Developer& c) { c.contact(); },
                   [](const auto&) {},
               },
               control);
}

void KeyControl(const Control& control, int direction) {
    const auto cycle = [direction](int value, std::size_t count) {
        const int size = static_cast<int>(count);
        return (value + (direction == 0 ? 1 : direction) + size) % size;
    };
    std::visit(Overloaded{
                   [direction](const Toggle& c) { c.set(direction == 0 ? !c.get() : direction > 0); },
                   [direction](const Slider& c) { c.set(std::clamp(c.get() + direction * kSliderStep, 0, 100)); },
                   [&](const Choice& c) { c.set(cycle(c.get(), c.options.size())); },
                   [&](const Swatches& c) { c.set(cycle(c.get(), kAccents.size())); },
                   [direction](const Button& c) {
                       if (direction == 0) {
                           c.press();
                       }
                   },
                   [direction](const Developer& c) {
                       if (direction == 0) {
                           c.contact();
                       }
                   },
                   [](const auto&) {},
               },
               control);
}

}  // namespace costume::ui
