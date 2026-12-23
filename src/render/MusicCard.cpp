#include "render/MusicCard.h"

#include "render/GraphicsDevice.h"

#include <algorithm>
#include <cmath>

namespace costume {
namespace {

// A paused song can still be continued from the desktop for a while.
constexpr ULONGLONG kStayAfterPauseMs = 20'000;
constexpr float kFadeSeconds = 0.45f;
constexpr float kHitRadius = 30.0f;
constexpr float kTitleSize = 27.0f;
constexpr float kArtistSize = 19.0f;

constexpr std::array<Point, MusicCard::kButtonCount> kButtonCenters{{{2352, 714}, {2446, 714}, {2540, 714}}};

VectorShape Filled() {
    VectorShape shape;
    shape.filled = true;
    return shape;
}

void AddBar(VectorShape& shape, float left, float right, float top, float bottom) {
    shape.AddPolyline({{left, top}, {right, top}, {right, bottom}, {left, bottom}}, true);
}

// A triangle and a bar. The direction is 1 for the next song and -1 for the previous one.
VectorShape SkipGlyph(Point c, float direction) {
    auto shape = Filled();
    shape.AddPolyline({{c.x - 10 * direction, c.y - 11}, {c.x + 8 * direction, c.y}, {c.x - 10 * direction, c.y + 11}}, true);
    AddBar(shape, c.x + 10 * direction - 1.5f, c.x + 10 * direction + 1.5f, c.y - 11, c.y + 11);
    return shape;
}

VectorShape PlayGlyph(Point c) {
    auto shape = Filled();
    shape.AddPolyline({{c.x - 6, c.y - 11}, {c.x + 12, c.y}, {c.x - 6, c.y + 11}}, true);
    return shape;
}

VectorShape PauseGlyph(Point c) {
    auto shape = Filled();
    AddBar(shape, c.x - 8, c.x - 3, c.y - 10, c.y + 10);
    AddBar(shape, c.x + 3, c.x + 8, c.y - 10, c.y + 10);
    return shape;
}

Contour Ellipse(Point center, float width, float height) {
    constexpr int kPoints = 48;
    Contour contour;
    contour.closed = true;
    for (int i = 0; i < kPoints; ++i) {
        const float angle = 6.2831853f * static_cast<float>(i) / kPoints;
        contour.points.push_back({center.x + std::cos(angle) * width, center.y + std::sin(angle) * height});
    }
    return contour;
}

// Two joined notes, shown while a song has no picture.
VectorShape NoteGlyph(const Box& box) {
    const Point c{box.left + box.width / 2, box.top + box.height / 2};
    auto shape = Filled();
    shape.contours.push_back(Ellipse({c.x - 15, c.y + 18}, 9, 7));
    shape.contours.push_back(Ellipse({c.x + 15, c.y + 12}, 9, 7));
    shape.AddPolyline({{c.x - 10, c.y - 18}, {c.x + 24, c.y - 25}, {c.x + 24, c.y + 12}, {c.x + 20, c.y + 12},
                       {c.x + 20, c.y - 14}, {c.x - 6, c.y - 9}, {c.x - 6, c.y + 18}, {c.x - 10, c.y + 18}},
                      true);
    return shape;
}

}  // namespace

MusicCard::MusicCard(ID3D11Device* device, const TextOutliner& text, Baker bake)
    : device_(device), text_(text), bake_(std::move(bake)) {
    constexpr float kRange = 14.0f;
    previousGlyph_ = bake_(SkipGlyph(kButtonCenters[kPrevious], -1.0f), kRange, 2.0f);
    nextGlyph_ = bake_(SkipGlyph(kButtonCenters[kNext], 1.0f), kRange, 2.0f);
    playGlyph_ = bake_(PlayGlyph(kButtonCenters[kToggle]), kRange, 2.0f);
    pauseGlyph_ = bake_(PauseGlyph(kButtonCenters[kToggle]), kRange, 2.0f);
    note_ = bake_(NoteGlyph(layout::kCoverArea), kRange, 2.0f);
    VectorShape ring;
    ring.contours.push_back(Ellipse(kButtonCenters[kToggle], 25, 25));
    ring_ = bake_(ring, kRange, 2.0f);
}

BakedShape MusicCard::BakeLine(const std::wstring& text, float size, Point origin) const {
    constexpr float kSmallest = 0.82f;
    const float width = layout::kMusicTextRight - origin.x;
    std::wstring line = text;
    auto shape = text_.Outline(line, size);
    // Long names shrink a little first, then their end is left out.
    while (shape.Bounds().width * kSmallest > width && line.size() > 2) {
        const float keep = width / (shape.Bounds().width * kSmallest);
        const auto wanted = static_cast<std::size_t>(static_cast<float>(line.size()) * keep);
        line.resize(std::clamp<std::size_t>(wanted, 2, line.size() - 1) - 1);
        if (!line.empty() && IS_HIGH_SURROGATE(line.back())) {
            line.pop_back();
        }
        shape = text_.Outline(line + L"\u2026", size);
    }
    const auto ink = shape.Bounds();
    if (ink.width <= 0) {
        return {};
    }
    const float scale = std::min(1.0f, width / ink.width);
    shape.Transform(scale, {origin.x - ink.left * scale, origin.y});
    return bake_(shape, 14.0f, 2.0f);
}

void MusicCard::SetTrack(const Track& track) {
    if (track_.playing && !track.playing) {
        pausedAt_ = GetTickCount64();
    }
    if (!track.present) {
        // The last song stays readable while the card fades out.
        track_.present = track_.playing = false;
        return;
    }
    if (track.title != track_.title) {
        title_ = BakeLine(track.title, kTitleSize, layout::kMusicTitle);
    }
    if (track.artist != track_.artist) {
        artist_ = BakeLine(track.artist, kArtistSize, layout::kMusicArtist);
    }
    if (track.cover != track_.cover) {
        cover_ = track.cover ? CreateTextureFromPixels(device_, *track.cover, {kCoverPixels, kCoverPixels}) : nullptr;
    }
    track_ = track;
}

void MusicCard::MoveTo(Point corner, const Box& visibleArea) noexcept {
    constexpr float kSnapDistance = 18.0f;
    constexpr float kMargin = 12.0f;
    const Box& home = layout::kMusicCard;
    const auto place = [](float value, float origin, float low, float high) {
        const float snapped = std::fabs(value - origin) < kSnapDistance ? origin : value;
        return std::clamp(snapped, low, std::max(low, high));
    };
    const float left = place(corner.x, home.left, visibleArea.left + kMargin, visibleArea.Right() - home.width - kMargin);
    const float top = place(corner.y, home.top, visibleArea.top + kMargin, visibleArea.Bottom() - home.height - kMargin);
    offset_ = {left - home.left, top - home.top};
}

Box MusicCard::Area() const noexcept {
    const Box& home = layout::kMusicCard;
    return {home.left + offset_.x, home.top + offset_.y, home.width, home.height};
}

void MusicCard::Advance(float seconds, bool animated, std::optional<Point> pointer) noexcept {
    const bool recent = pausedAt_ != 0 && GetTickCount64() - pausedAt_ < kStayAfterPauseMs;
    const bool wanted = enabled_ && track_.present && (track_.playing || recent);
    if (animated) {
        opacity_ = std::clamp(opacity_ + (wanted ? seconds : -seconds) / kFadeSeconds, 0.0f, 1.0f);
    } else {
        opacity_ = wanted ? 1.0f : 0.0f;
    }
    glow_ += ((held_ ? 1.0f : 0.0f) - glow_) * (1.0f - std::exp(-seconds * 12.0f));
    if (pointer) {
        pointer = Point{pointer->x - offset_.x, pointer->y - offset_.y};
    }
    for (std::size_t i = 0; i < kButtonCount; ++i) {
        const Point& c = kButtonCenters[i];
        const bool over = pointer && Usable(static_cast<Button>(i)) &&
                          std::hypot(pointer->x - c.x, pointer->y - c.y) < kHitRadius;
        hover_[i] += ((over ? 1.0f : 0.0f) - hover_[i]) * (1.0f - std::exp(-seconds * 14.0f));
    }
}

std::optional<MediaCommand> MusicCard::CommandAt(Point position) const noexcept {
    constexpr std::array kCommands{MediaCommand::Previous, MediaCommand::Toggle, MediaCommand::Next};
    if (opacity_ < 0.5f) {
        return std::nullopt;
    }
    for (std::size_t i = 0; i < kButtonCount; ++i) {
        const Point& c = kButtonCenters[i];
        if (Usable(static_cast<Button>(i)) && std::hypot(position.x - offset_.x - c.x, position.y - offset_.y - c.y) < kHitRadius) {
            return kCommands[i];
        }
    }
    return std::nullopt;
}

float MusicCard::Progress() const noexcept {
    return track_.duration > 0 ? static_cast<float>(track_.PositionAt(GetTickCount64()) / track_.duration) : -1.0f;
}

const BakedShape& MusicCard::Glyph(Button button) const noexcept {
    switch (button) {
        case kPrevious:
            return previousGlyph_;
        case kNext:
            return nextGlyph_;
        default:
            return track_.playing ? pauseGlyph_ : playGlyph_;
    }
}

bool MusicCard::Usable(Button button) const noexcept {
    switch (button) {
        case kPrevious:
            return track_.canSkipPrevious;
        case kNext:
            return track_.canSkipNext;
        default:
            return track_.present;
    }
}

}  // namespace costume
