#include "ui/Canvas.h"

#include "core/Error.h"
#include "core/Image.h"
#include "core/Resource.h"

namespace costume::ui {
namespace {

struct FontSpec {
    float size;
    DWRITE_FONT_WEIGHT weight;
};

constexpr std::array<FontSpec, static_cast<std::size_t>(Font::Count)> kFonts{{
    {24.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD},
    {14.0f, DWRITE_FONT_WEIGHT_SEMI_BOLD},
    {12.0f, DWRITE_FONT_WEIGHT_NORMAL},
    {13.0f, DWRITE_FONT_WEIGHT_NORMAL},
}};

D2D1_COLOR_F ToD2D(Color c) { return {c.r, c.g, c.b, c.a}; }

}  // namespace

Canvas::Canvas(HWND window) : window_(window) {
    ThrowIfFailed(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, factory_.GetAddressOf()), "D2D1CreateFactory");

    RECT client{};
    GetClientRect(window, &client);
    const float dpi = static_cast<float>(GetDpiForWindow(window));
    ThrowIfFailed(
        factory_->CreateHwndRenderTarget(
            D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_DEFAULT, D2D1::PixelFormat(), dpi, dpi),
            D2D1::HwndRenderTargetProperties(window, D2D1::SizeU(client.right, client.bottom)), &target_),
        "CreateHwndRenderTarget");
    ThrowIfFailed(target_->CreateSolidColorBrush(ToD2D(palette::kText), &brush_), "CreateSolidColorBrush");

    const auto stroke = D2D1::StrokeStyleProperties(D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND, D2D1_CAP_STYLE_ROUND,
                                                    D2D1_LINE_JOIN_ROUND);
    ThrowIfFailed(factory_->CreateStrokeStyle(stroke, nullptr, 0, &roundStroke_), "CreateStrokeStyle");

    ComPtr<IDWriteFactory> writeFactory;
    ThrowIfFailed(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                                      reinterpret_cast<IUnknown**>(writeFactory.GetAddressOf())),
                  "DWriteCreateFactory");
    for (std::size_t i = 0; i < fonts_.size(); ++i) {
        ThrowIfFailed(writeFactory->CreateTextFormat(L"Segoe UI", nullptr, kFonts[i].weight, DWRITE_FONT_STYLE_NORMAL,
                                                     DWRITE_FONT_STRETCH_NORMAL, kFonts[i].size, L"", &fonts_[i]),
                      "CreateTextFormat");
        fonts_[i]->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        fonts_[i]->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
    }
}

void Canvas::Resize() {
    RECT client{};
    GetClientRect(window_, &client);
    const float dpi = static_cast<float>(GetDpiForWindow(window_));
    target_->SetDpi(dpi, dpi);
    target_->Resize(D2D1::SizeU(client.right, client.bottom));
}

void Canvas::Begin() {
    target_->BeginDraw();
    target_->SetTransform(D2D1::Matrix3x2F::Identity());
}

bool Canvas::End() { return target_->EndDraw() != static_cast<HRESULT>(D2DERR_RECREATE_TARGET); }

D2D1_RECT_F Canvas::Mirror(D2D1_RECT_F rect) const noexcept {
    if (!rightToLeft_) {
        return rect;
    }
    const float width = Size().width;
    return {width - rect.right, rect.top, width - rect.left, rect.bottom};
}

ID2D1SolidColorBrush* Canvas::Brush(Color color) {
    brush_->SetColor(ToD2D(color));
    return brush_.Get();
}

void Canvas::Clear(Color color) { target_->Clear(ToD2D(color)); }

void Canvas::FillRound(D2D1_RECT_F rect, float radius, Color color) {
    target_->FillRoundedRectangle(D2D1::RoundedRect(Mirror(rect), radius, radius), Brush(color));
}

void Canvas::StrokeRound(D2D1_RECT_F rect, float radius, Color color, float width) {
    const auto r = Mirror(rect);
    const float inset = width / 2;
    target_->DrawRoundedRectangle(
        D2D1::RoundedRect({r.left + inset, r.top + inset, r.right - inset, r.bottom - inset}, radius, radius),
        Brush(color), width);
}

void Canvas::FillCircle(D2D1_POINT_2F center, float radius, Color color) {
    target_->FillEllipse(D2D1::Ellipse({MirrorX(center.x), center.y}, radius, radius), Brush(color));
}

void Canvas::StrokeCircle(D2D1_POINT_2F center, float radius, Color color, float width) {
    target_->DrawEllipse(D2D1::Ellipse({MirrorX(center.x), center.y}, radius, radius), Brush(color), width);
}

void Canvas::Line(D2D1_POINT_2F from, D2D1_POINT_2F to, Color color, float width) {
    target_->DrawLine({MirrorX(from.x), from.y}, {MirrorX(to.x), to.y}, Brush(color), width, roundStroke_.Get());
}

void Canvas::Image(int resource, D2D1_RECT_F rect) {
    auto& image = images_[resource];
    if (!image) {
        // Decoded for the largest size it is shown at, on a display scaled to 200 percent.
        const UINT width = static_cast<UINT>((rect.right - rect.left) * 2);
        const UINT height = static_cast<UINT>((rect.bottom - rect.top) * 2);
        const auto pixels = DecodeImage(LoadEmbedded(resource), {width, height}, AlphaMode::Premultiplied);
        const auto format = D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED);
        ThrowIfFailed(target_->CreateBitmap(D2D1::SizeU(width, height), pixels.data(), width * 4,
                                            D2D1::BitmapProperties(format), &image),
                      "CreateBitmap");
    }
    target_->DrawBitmap(image.Get(), Mirror(rect));
}

void Canvas::Text(std::wstring_view text, D2D1_RECT_F rect, Font font, Color color, Align align) {
    auto* format = fonts_[static_cast<std::size_t>(font)].Get();
    format->SetReadingDirection(rightToLeft_ ? DWRITE_READING_DIRECTION_RIGHT_TO_LEFT
                                             : DWRITE_READING_DIRECTION_LEFT_TO_RIGHT);
    format->SetTextAlignment(align == Align::Center ? DWRITE_TEXT_ALIGNMENT_CENTER : DWRITE_TEXT_ALIGNMENT_LEADING);
    target_->DrawText(text.data(), static_cast<UINT32>(text.size()), format, Mirror(rect), Brush(color),
                      D2D1_DRAW_TEXT_OPTIONS_CLIP);
}

}  // namespace costume::ui
