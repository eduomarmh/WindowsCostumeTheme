#pragma once

#include "audio/Spectrum.h"
#include "media/Track.h"
#include "render/SceneLayout.h"
#include "render/ShapeBaker.h"
#include "render/TextOutliner.h"

#include <functional>
#include <optional>

namespace costume {

// The current song below the clock. Holds the state and the prepared shapes, the scene renderer draws them.
class MusicCard {
public:
    enum Button : std::size_t { kPrevious, kToggle, kNext, kButtonCount };

    using Baker = std::function<BakedShape(const VectorShape& shape, float range, float detail)>;

    MusicCard(ID3D11Device* device, const TextOutliner& text, Baker bake);

    void SetEnabled(bool enabled) noexcept { enabled_ = enabled; }
    void SetTrack(const Track& track);

    // Fades the card and lights the button below the pointer. Without animation the final state is shown at once.
    void Advance(float seconds, bool animated, std::optional<Point> pointer) noexcept;
    // The command of the button at a position, if it can be used now.
    std::optional<MediaCommand> CommandAt(Point position) const noexcept;

    float Opacity() const noexcept { return opacity_; }
    // The card slides down into its place while it fades in.
    float Shift() const noexcept { return (1.0f - opacity_) * -16.0f; }
    float Progress() const noexcept;  // 0..1, negative when the length is unknown.

    const BakedShape& Title() const noexcept { return title_; }
    const BakedShape& Artist() const noexcept { return artist_; }
    const BakedShape& Note() const noexcept { return note_; }
    const BakedShape& Ring() const noexcept { return ring_; }
    const BakedShape& Glyph(Button button) const noexcept;
    float Hover(Button button) const noexcept { return hover_[button]; }
    bool Usable(Button button) const noexcept;
    ID3D11ShaderResourceView* Cover() const noexcept { return cover_.Get(); }

private:
    BakedShape BakeLine(const std::wstring& text, float size, Point origin) const;

    ID3D11Device* device_;
    const TextOutliner& text_;
    Baker bake_;

    BakedShape previousGlyph_, playGlyph_, pauseGlyph_, nextGlyph_, ring_, note_;
    BakedShape title_, artist_;
    ComPtr<ID3D11ShaderResourceView> cover_;

    Track track_;
    bool enabled_ = true;
    ULONGLONG pausedAt_ = 0;
    float opacity_ = 0;
    std::array<float, kButtonCount> hover_{};
};

}  // namespace costume
