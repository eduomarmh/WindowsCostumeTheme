#pragma once

#include "render/Geometry.h"

// Positions of every live element, measured in pixels of the source artwork.
namespace costume::layout {

inline constexpr float kArtWidth = 2752;
inline constexpr float kArtHeight = 1536;

inline constexpr Box kClockPanel{2196, 46, 500, 286};
inline constexpr float kClockPanelCut = 34;
inline constexpr Box kTimeArea{2246, 82, 400, 104};
inline constexpr Box kTimeAreaAlone{2230, 110, 432, 158};
inline constexpr Box kDayArea{2236, 212, 420, 34};
inline constexpr Box kMonthArea{2236, 262, 420, 34};

inline constexpr Box kNameArea{1622, 1180, 980, 172};

inline constexpr Box kIconButton{2554, 1022, 100, 64};
inline constexpr float kIconButtonCut = 16;

}  // namespace costume::layout
