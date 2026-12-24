#include "render/SnowPile.h"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace costume {
namespace {

constexpr float kLoosest = 0.12f;        // Rise over run that still holds, where the snow is loose and where it is packed.
constexpr float kFirmest = 1.10f;
constexpr float kPatch = 46.0f;          // Distance between loose and packed places.
constexpr float kSharpest = 0.62f;       // Bend of a crest, for a pile of unit volume.
constexpr float kHollow = 2.0f;          // Dips may be this much sharper than crests.
constexpr float kLumpFlatness = 0.8f;    // Height of a lump compared to half its width.
constexpr float kNarrowest = 60.0f;

float Hash(float n) {
    const float x = std::sin(n * 91.3458f) * 47453.5453f;
    return x - std::floor(x);
}

}  // namespace

SnowPile::SnowPile(float seed) noexcept : seed_(seed) { Pack(); }

// Snow is packed unevenly, so a slope has shoulders and hollows instead of running straight down.
void SnowPile::Pack() noexcept {
    for (std::size_t i = 0; i < kColumns; ++i) {
        const float at = PositionOf(i) / kPatch + seed_ * 7.31f;
        const float cell = std::floor(at);
        const float t = at - cell;
        const float packed = std::lerp(Hash(cell), Hash(cell + 1.0f), t * t * (3.0f - 2.0f * t));
        hold_[i] = std::lerp(kLoosest, kFirmest, packed) * Spacing();
    }
}

void SnowPile::Drop(float position, float volume) noexcept {
    resting_ = false;
    // The cross section of a parabola is two thirds of its box.
    const float half = std::max(std::sqrt(volume * 0.75f / kLumpFlatness), Spacing() * 1.5f);
    const float needed = 2.0f * (std::fabs(position) + half * 1.4f);
    if (needed > width_) {
        Resize(needed);
    }
    const float at = std::clamp(position, half - width_ / 2, width_ / 2 - half);
    std::array<float, kColumns> lump{};
    float sum = 0.0f;
    for (std::size_t i = 0; i < kColumns; ++i) {
        const float t = (PositionOf(i) - at) / half;
        lump[i] = std::max(1.0f - t * t, 0.0f);
        sum += lump[i];
    }
    if (sum > 0.0f) {
        for (std::size_t i = 0; i < kColumns; ++i) {
            heights_[i] += lump[i] / sum * volume / Spacing();
        }
    }
}

float SnowPile::Take(float position, float radius, float share) noexcept {
    const float reach = std::max(radius, Spacing() * 1.5f);
    float taken = 0.0f;
    for (std::size_t i = 0; i < kColumns; ++i) {
        const float t = (PositionOf(i) - position) / reach;
        const float part = heights_[i] * std::max(1.0f - t * t, 0.0f) * share;
        heights_[i] -= part;
        taken += part;
    }
    resting_ = resting_ && taken <= 0.0f;
    return taken * Spacing();
}

void SnowPile::TakeOut(float position, float volume) noexcept {
    float radius = std::sqrt(volume) * 0.7f;
    for (int i = 0; i < 24 && volume > 1.0f; ++i) {
        const float before = Volume();
        std::array<float, kColumns> untouched = heights_;
        const float available = Take(position, radius, 0.6f);
        if (available > volume) {
            const float share = volume / available;
            for (std::size_t column = 0; column < kColumns; ++column) {
                heights_[column] = std::lerp(untouched[column], heights_[column], share);
            }
        }
        volume -= std::min(available, volume);
        radius *= 1.2f;
        if (before < 1.0f) {
            return;
        }
    }
}

void SnowPile::Slide() noexcept {
    if (resting_) {
        return;
    }
    const float spacing = Spacing();
    float largest = 0.0f;
    for (std::size_t i = 0; i + 1 < kColumns; ++i) {
        const float step = hold_[i];
        const float drop = heights_[i] - heights_[i + 1];
        if (std::fabs(drop) > step) {
            const float moved = 0.3f * (drop - std::copysign(step, drop));
            heights_[i] -= moved;
            heights_[i + 1] += moved;
            largest = std::max(largest, std::fabs(moved));
        }
    }
    const float crest = kSharpest * spacing * spacing / std::sqrt(std::max(Volume(), 1.0f));
    for (std::size_t i = 1; i + 1 < kColumns; ++i) {
        const float bend = heights_[i] - (heights_[i - 1] + heights_[i + 1]) / 2;
        const float excess = bend > crest ? bend - crest : std::min(bend + crest * kHollow, 0.0f);
        const float moved = std::max(0.4f * excess, -2.0f * std::min(heights_[i - 1], heights_[i + 1]));
        heights_[i] -= moved;
        heights_[i - 1] += moved / 2;
        heights_[i + 1] += moved / 2;
        largest = std::max(largest, std::fabs(moved));
    }
    constexpr float kStill = 0.004f;
    resting_ = largest < kStill;
    constexpr float kTouched = 0.6f;
    if (std::max(heights_[1], heights_[kColumns - 2]) > kTouched && width_ < limit_) {
        Resize(width_ * 1.1f);
    }
}

void SnowPile::Sink(float volume) noexcept {
    const float left = std::max(1.0f - volume / std::max(Volume(), 1.0f), 0.0f);
    for (float& height : heights_) {
        height *= left;
    }
}

void SnowPile::LimitWidth(float width) noexcept {
    limit_ = std::max(width, kNarrowest);
    if (width_ > limit_) {
        Resize(limit_);
    }
}

void SnowPile::Resize(float width) noexcept {
    const SnowPile before = *this;
    width_ = std::clamp(width, kNarrowest, limit_);
    for (std::size_t i = 0; i < kColumns; ++i) {
        heights_[i] = before.At(PositionOf(i));
    }
    Pack();
    resting_ = false;
}

float SnowPile::Volume() const noexcept { return std::accumulate(heights_.begin(), heights_.end(), 0.0f) * Spacing(); }

float SnowPile::Peak() const noexcept { return *std::max_element(heights_.begin(), heights_.end()); }

float SnowPile::At(float position) const noexcept {
    const float column = (position + width_ / 2) / Spacing();
    if (column < 0.0f || column > static_cast<float>(kColumns - 1)) {
        return 0.0f;
    }
    const auto left = static_cast<std::size_t>(column);
    const auto right = std::min(left + 1, kColumns - 1);
    return std::lerp(heights_[left], heights_[right], column - static_cast<float>(left));
}

}  // namespace costume
