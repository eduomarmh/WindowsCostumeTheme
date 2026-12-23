#pragma once

#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <limits>
#include <vector>

namespace costume {

struct Point {
    float x = 0;
    float y = 0;
};

struct Box {
    float left = 0, top = 0, width = 0, height = 0;

    float Right() const noexcept { return left + width; }
    float Bottom() const noexcept { return top + height; }
    bool Contains(Point p) const noexcept { return p.x >= left && p.x < Right() && p.y >= top && p.y < Bottom(); }
    Box Inflated(float amount) const noexcept {
        return {left - amount, top - amount, width + 2 * amount, height + 2 * amount};
    }
};

struct Contour {
    std::vector<Point> points;
    bool closed = false;
};

// How the position along an outline is stored in the baked texture.
enum class PathUnits { Normalized, Distance };

struct VectorShape {
    std::vector<Contour> contours;
    bool filled = false;
    PathUnits units = PathUnits::Normalized;

    void AddPolyline(std::initializer_list<Point> points, bool closed = false) {
        contours.push_back({points, closed});
    }

    void AddChamferedBox(const Box& box, float cut) {
        const float r = box.Right();
        const float b = box.Bottom();
        AddPolyline({{box.left + cut, box.top},
                     {r - cut, box.top},
                     {r, box.top + cut},
                     {r, b - cut},
                     {r - cut, b},
                     {box.left + cut, b},
                     {box.left, b - cut},
                     {box.left, box.top + cut}},
                    true);
    }

    void Transform(float scale, Point offset) {
        for (auto& contour : contours) {
            for (auto& p : contour.points) {
                p = {p.x * scale + offset.x, p.y * scale + offset.y};
            }
        }
    }

    Box Bounds() const {
        constexpr float kLimit = std::numeric_limits<float>::max();
        float left = kLimit, top = kLimit, right = -kLimit, bottom = -kLimit;
        for (const auto& contour : contours) {
            for (const auto& p : contour.points) {
                left = std::min(left, p.x);
                right = std::max(right, p.x);
                top = std::min(top, p.y);
                bottom = std::max(bottom, p.y);
            }
        }
        return left > right ? Box{} : Box{left, top, right - left, bottom - top};
    }
};

}  // namespace costume
