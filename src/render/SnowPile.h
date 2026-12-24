#pragma once

#include <array>
#include <cstddef>

namespace costume {

// Loose snow as a row of columns. Whatever falls on it lies where it landed, then steep parts slide and sharp edges
// round off. Positions are measured from the middle of the pile.
class SnowPile {
public:
    static constexpr std::size_t kColumns = 64;

    explicit SnowPile(float seed) noexcept;
    SnowPile() noexcept : SnowPile(0.0f) {}

    // Drops a round lump. The pile becomes wider when it has to, up to the limit.
    void Drop(float position, float volume) noexcept;

    // Removes a share of the snow around a position and returns how much that was.
    float Take(float position, float radius, float share) noexcept;

    // Removes an amount, starting at a position and reaching further out when there is too little.
    void TakeOut(float position, float volume) noexcept;

    // Costs nothing once the pile has come to rest.
    void Slide() noexcept;
    void Sink(float volume) noexcept;
    void LimitWidth(float width) noexcept;

    float Volume() const noexcept;
    float Peak() const noexcept;
    float Width() const noexcept { return width_; }
    float At(float position) const noexcept;
    const std::array<float, kColumns>& Heights() const noexcept { return heights_; }

private:
    float Spacing() const noexcept { return width_ / static_cast<float>(kColumns - 1); }
    float PositionOf(std::size_t column) const noexcept { return static_cast<float>(column) * Spacing() - width_ / 2; }
    void Pack() noexcept;
    void Resize(float width) noexcept;

    std::array<float, kColumns> heights_{};
    std::array<float, kColumns> hold_{};  // Steepest step from a column to the next one.
    float width_ = 120;
    float limit_ = 1200;
    float seed_;
    bool resting_ = false;
};

}  // namespace costume
