#pragma once

#include "render/Geometry.h"

#include <array>
#include <cstddef>

// The crystal of the artwork: where it is, how it moves and which of its edges catch snow.
namespace costume::crystal {

// Kept in step with common.hlsli and scene.hlsl.
inline constexpr Point kCore{1010, 800};

struct Edge {
    std::array<Point, 3> points;
    std::size_t count;
    float snow;  // Height of a full layer.
};

// Upper edges of the shards, from left to right.
inline constexpr std::array<Edge, 10> kEdges{{
    {{{{104, 346}, {498, 498}}}, 2, 24},
    {{{{182, 612}, {500, 690}, {690, 762}}}, 3, 20},
    {{{{106, 747}, {262, 727}, {304, 764}}}, 3, 18},
    {{{{405, 779}, {715, 771}}}, 2, 18},
    {{{{497, 467}, {600, 451}, {745, 416}}}, 3, 18},
    {{{{590, 158}, {926, 460}}}, 2, 16},
    {{{{532, 692}, {633, 657}, {740, 716}}}, 3, 13},
    {{{{963, 461}, {1050, 519}}}, 2, 14},
    {{{{1145, 521}, {1228, 490}}}, 2, 15},
    {{{{1283, 1046}, {1415, 1090}}}, 2, 15},
}};

// How strongly a point takes part in the movement of the crystal, 0..1.
float Depth(Point position) noexcept;

// Displacement that the scene shader applies at a point.
Point Offset(Point position, float time, float motion, Point parallax, float bass) noexcept;

// True where a click belongs to the crystal.
bool Contains(Point position) noexcept;

}  // namespace costume::crystal
