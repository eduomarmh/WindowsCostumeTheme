#include "render/TextOutliner.h"

#include "core/Error.h"
#include "core/Resource.h"
#include "core/Text.h"
#include "resource.h"

#include <d2d1.h>

#include <algorithm>

namespace costume {
namespace {

constexpr wchar_t kSystemFamily[] = L"Segoe UI";
constexpr float kLayoutExtent = 8192.0f;
constexpr int kCurveSteps = 8;

// Both helpers live on the stack for the duration of one call, so reference counting is not needed.
template <typename Interface>
class StackComObject : public Interface {
public:
    ULONG STDMETHODCALLTYPE AddRef() override { return 1; }
    ULONG STDMETHODCALLTYPE Release() override { return 1; }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID, void** object) override {
        *object = nullptr;
        return E_NOINTERFACE;
    }
};

class OutlineSink final : public StackComObject<IDWriteGeometrySink> {
public:
    OutlineSink(VectorShape& shape, Point origin) : shape_(shape), origin_(origin) {}

    void STDMETHODCALLTYPE SetFillMode(D2D1_FILL_MODE) override {}
    void STDMETHODCALLTYPE SetSegmentFlags(D2D1_PATH_SEGMENT) override {}
    HRESULT STDMETHODCALLTYPE Close() override { return S_OK; }

    void STDMETHODCALLTYPE BeginFigure(D2D1_POINT_2F start, D2D1_FIGURE_BEGIN) override {
        shape_.contours.push_back({{Place(start)}, true});
    }

    void STDMETHODCALLTYPE AddLines(const D2D1_POINT_2F* points, UINT32 count) override {
        for (UINT32 i = 0; i < count; ++i) {
            Points().push_back(Place(points[i]));
        }
    }

    void STDMETHODCALLTYPE AddBeziers(const D2D1_BEZIER_SEGMENT* curves, UINT32 count) override {
        for (UINT32 i = 0; i < count; ++i) {
            const Point a = Points().back();
            const Point b = Place(curves[i].point1);
            const Point c = Place(curves[i].point2);
            const Point d = Place(curves[i].point3);
            for (int step = 1; step <= kCurveSteps; ++step) {
                const float t = static_cast<float>(step) / kCurveSteps;
                const float u = 1.0f - t;
                const float wa = u * u * u, wb = 3 * u * u * t, wc = 3 * u * t * t, wd = t * t * t;
                Points().push_back(
                    {wa * a.x + wb * b.x + wc * c.x + wd * d.x, wa * a.y + wb * b.y + wc * c.y + wd * d.y});
            }
        }
    }

    void STDMETHODCALLTYPE EndFigure(D2D1_FIGURE_END) override {}

private:
    std::vector<Point>& Points() { return shape_.contours.back().points; }
    Point Place(D2D1_POINT_2F p) const { return {p.x + origin_.x, p.y + origin_.y}; }

    VectorShape& shape_;
    Point origin_;
};

class OutlineRenderer final : public StackComObject<IDWriteTextRenderer> {
public:
    explicit OutlineRenderer(VectorShape& shape) : shape_(shape) {}

    HRESULT STDMETHODCALLTYPE IsPixelSnappingDisabled(void*, BOOL* disabled) override {
        *disabled = TRUE;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetCurrentTransform(void*, DWRITE_MATRIX* transform) override {
        *transform = {1, 0, 0, 1, 0, 0};
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetPixelsPerDip(void*, FLOAT* pixelsPerDip) override {
        *pixelsPerDip = 1.0f;
        return S_OK;
    }

    HRESULT STDMETHODCALLTYPE DrawGlyphRun(void*, FLOAT x, FLOAT y, DWRITE_MEASURING_MODE, const DWRITE_GLYPH_RUN* run,
                                           const DWRITE_GLYPH_RUN_DESCRIPTION*, IUnknown*) override {
        OutlineSink sink(shape_, {x, y});
        return run->fontFace->GetGlyphRunOutline(run->fontEmSize, run->glyphIndices, run->glyphAdvances,
                                                 run->glyphOffsets, run->glyphCount, run->isSideways,
                                                 run->bidiLevel % 2 != 0, &sink);
    }

    HRESULT STDMETHODCALLTYPE DrawUnderline(void*, FLOAT, FLOAT, const DWRITE_UNDERLINE*, IUnknown*) override {
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE DrawStrikethrough(void*, FLOAT, FLOAT, const DWRITE_STRIKETHROUGH*, IUnknown*) override {
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE DrawInlineObject(void*, FLOAT, FLOAT, IDWriteInlineObject*, BOOL, BOOL,
                                               IUnknown*) override {
        return S_OK;
    }

private:
    VectorShape& shape_;
};

}  // namespace

TextOutliner::TextOutliner() {
    ThrowIfFailed(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory5),
                                      reinterpret_cast<IUnknown**>(factory_.GetAddressOf())),
                  "DWriteCreateFactory");
    LoadEmbeddedFont();
}

TextOutliner::~TextOutliner() {
    collection_.Reset();
    if (loader_) {
        factory_->UnregisterFontFileLoader(loader_.Get());
    }
}

void TextOutliner::LoadEmbeddedFont() {
    const auto data = LoadEmbedded(IDR_FONT);
    ComPtr<IDWriteFontFile> file;
    ComPtr<IDWriteFontSetBuilder1> builder;
    ComPtr<IDWriteFontSet> fonts;

    // The interface font is decoration. When it cannot be loaded, Segoe UI keeps everything working.
    if (FAILED(factory_->CreateInMemoryFontFileLoader(&loader_)) ||
        FAILED(factory_->RegisterFontFileLoader(loader_.Get()))) {
        loader_.Reset();
        return;
    }
    if (FAILED(loader_->CreateInMemoryFontFileReference(factory_.Get(), data.data(),
                                                        static_cast<UINT32>(data.size()), nullptr, &file)) ||
        FAILED(factory_->CreateFontSetBuilder(&builder)) || FAILED(builder->AddFontFile(file.Get())) ||
        FAILED(builder->CreateFontSet(&fonts)) ||
        FAILED(factory_->CreateFontCollectionFromFontSet(fonts.Get(), &collection_))) {
        collection_.Reset();
        return;
    }
    // Windows versions disagree on whether the weight belongs to the family name, so the name is read back.
    ComPtr<IDWriteFontFamily1> family;
    ComPtr<IDWriteLocalizedStrings> names;
    wchar_t name[64]{};
    if (FAILED(collection_->GetFontFamily(0, &family)) || FAILED(family->GetFamilyNames(&names)) ||
        FAILED(names->GetString(0, name, ARRAYSIZE(name)))) {
        collection_.Reset();
        return;
    }
    family_ = name;
}

VectorShape TextOutliner::Outline(std::wstring_view text, float size) const {
    // The embedded font has no Arabic letters, and mixing two families in one word looks uneven.
    const bool arabic = ContainsArabic(text);
    const bool embedded = collection_ && !arabic;

    // The zero of the embedded font is slashed and looks broken at the size of the clock. Its O is the same shape
    // without the slash.
    std::wstring shown(text);
    if (embedded) {
        std::replace(shown.begin(), shown.end(), L'0', L'O');
    }

    ComPtr<IDWriteTextFormat> format;
    ThrowIfFailed(factory_->CreateTextFormat(embedded ? family_.c_str() : kSystemFamily,
                                             embedded ? collection_.Get() : nullptr,
                                             DWRITE_FONT_WEIGHT_MEDIUM, DWRITE_FONT_STYLE_NORMAL,
                                             DWRITE_FONT_STRETCH_NORMAL, size, L"", &format),
                  "CreateTextFormat");
    format->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
    if (arabic) {
        format->SetReadingDirection(DWRITE_READING_DIRECTION_RIGHT_TO_LEFT);
    }

    ComPtr<IDWriteTextLayout> layout;
    ThrowIfFailed(factory_->CreateTextLayout(shown.data(), static_cast<UINT32>(shown.size()), format.Get(),
                                             kLayoutExtent, size * 2, &layout),
                  "CreateTextLayout");

    VectorShape shape;
    shape.filled = true;
    OutlineRenderer renderer(shape);
    ThrowIfFailed(layout->Draw(nullptr, &renderer, 0, 0), "DrawTextLayout");
    return shape;
}

VectorShape TextOutliner::OutlineInBox(std::wstring_view text, float size, const Box& box) const {
    auto shape = Outline(text, size);
    const auto ink = shape.Bounds();
    if (ink.width <= 0 || ink.height <= 0) {
        return shape;
    }
    const float scale = std::min({1.0f, box.width / ink.width, box.height / ink.height});
    shape.Transform(scale, {box.left + (box.width - ink.width * scale) / 2 - ink.left * scale,
                            box.top + (box.height - ink.height * scale) / 2 - ink.top * scale});
    return shape;
}

}  // namespace costume
