#pragma once

#include "core/Win.h"
#include "render/Geometry.h"

#include <dwrite_3.h>

#include <string>
#include <string_view>

namespace costume {

// Turns shaped text into outlines. DirectWrite handles Arabic joining and font fallback.
class TextOutliner {
public:
    TextOutliner();
    ~TextOutliner();

    TextOutliner(const TextOutliner&) = delete;
    TextOutliner& operator=(const TextOutliner&) = delete;

    VectorShape Outline(std::wstring_view text, float size) const;

    // Scales the text down when needed and centers its ink inside the box.
    VectorShape OutlineInBox(std::wstring_view text, float size, const Box& box) const;

private:
    void LoadEmbeddedFont();

    ComPtr<IDWriteFactory5> factory_;
    ComPtr<IDWriteInMemoryFontFileLoader> loader_;
    ComPtr<IDWriteFontCollection1> collection_;
    std::wstring family_;
};

}  // namespace costume
