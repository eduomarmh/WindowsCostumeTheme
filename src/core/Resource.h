#pragma once

#include <cstddef>
#include <span>

namespace costume {

// Read-only view of data embedded in the executable. The memory lives as long as the module.
std::span<const std::byte> LoadEmbedded(int id);

}  // namespace costume
