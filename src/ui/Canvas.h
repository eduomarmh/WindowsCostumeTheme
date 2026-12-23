#pragma once

#include "core/Settings.h"
#include "core/Win.h"

#include <d2d1.h>
#include <dwrite.h>

#include <array>
#include <map>
#include <string_view>

namespace costume::ui {

struct Color {
    float r, g, b, a = 1.0f;
};

namespace palette {
inline constexpr Color kWindow{0.035f, 0.047f, 0.055f};
inline constexpr Color kSidebar{0.047f, 0.063f, 0.074f};
inline constexpr Color kCard{0.067f, 0.090f, 0.106f};
inline constexpr Color kCardHover{0.080f, 0.110f, 0.128f};
inline constexpr Color kBorder{0.110f, 0.153f, 0.176f};
inline constexpr Color kControl{0.125f, 0.169f, 0.196f};
inline constexpr Color kText{0.925f, 0.957f, 0.965f};
inline constexpr Color kMuted{0.560f, 0.640f, 0.675f};
inline constexpr Color kChat{0.145f, 0.827f, 0.400f};
inline constexpr Color kOnChat{1.0f, 1.0f, 1.0f};
inline constexpr Color kOnAccent{0.020f, 0.055f, 0.060f};
}  // namespace palette

enum class Font { Heading, Label, Hint, Control, Count };
enum class Align { Leading, Center };

// Direct2D drawing in device-independent pixels. Callers lay everything out from left to right;
// for Arabic the canvas mirrors rectangles, so no page needs a second layout.
class Canvas {
public:
    explicit Canvas(HWND window);

    void Resize();
    void SetDirection(bool rightToLeft) noexcept { rightToLeft_ = rightToLeft; }
    bool RightToLeft() const noexcept { return rightToLeft_; }

    void Begin();
    // Returns false when the device was lost and the canvas has to be created again.
    bool End();

    D2D1_SIZE_F Size() const noexcept { return target_->GetSize(); }
    D2D1_RECT_F Mirror(D2D1_RECT_F rect) const noexcept;
    float MirrorX(float x) const noexcept { return rightToLeft_ ? Size().width - x : x; }

    void Clear(Color color);
    void FillRound(D2D1_RECT_F rect, float radius, Color color);
    void StrokeRound(D2D1_RECT_F rect, float radius, Color color, float width = 1.0f);
    void FillCircle(D2D1_POINT_2F center, float radius, Color color);
    void StrokeCircle(D2D1_POINT_2F center, float radius, Color color, float width);
    void Line(D2D1_POINT_2F from, D2D1_POINT_2F to, Color color, float width);
    void Image(int resource, D2D1_RECT_F rect);
    void Text(std::wstring_view text, D2D1_RECT_F rect, Font font, Color color, Align align = Align::Leading);

private:
    ID2D1SolidColorBrush* Brush(Color color);

    HWND window_;
    ComPtr<ID2D1Factory> factory_;
    ComPtr<ID2D1HwndRenderTarget> target_;
    ComPtr<ID2D1SolidColorBrush> brush_;
    ComPtr<ID2D1StrokeStyle> roundStroke_;
    std::array<ComPtr<IDWriteTextFormat>, static_cast<std::size_t>(Font::Count)> fonts_;
    std::map<int, ComPtr<ID2D1Bitmap>> images_;
    bool rightToLeft_ = false;
};

}  // namespace costume::ui
