#pragma once

#include "core/Win.h"

#include <cstddef>
#include <span>
#include <vector>

namespace costume {

struct ImageSize {
    UINT width;
    UINT height;
};

enum class AlphaMode { Straight, Premultiplied };

// Decodes an image from memory to 32-bit BGRA rows without padding, scaled to the requested size.
std::vector<BYTE> DecodeImage(std::span<const std::byte> file, ImageSize size, AlphaMode alpha);

// Decodes the middle of an image to an opaque square. Used for pictures of any shape.
std::vector<BYTE> DecodeSquareImage(std::span<const std::byte> file, UINT side);

}  // namespace costume
