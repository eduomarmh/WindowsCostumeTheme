#pragma once

#include "render/Geometry.h"

// Positions of every live element, measured in pixels of the source artwork.
namespace costume::layout {

inline constexpr float kArtWidth = 2752;
inline constexpr float kArtHeight = 1536;

// Largest area that holds every element, on displays of any shape. The rest of the artwork may be cropped.
inline constexpr Box kEssential{1500, 20, 1252, 1460};

inline constexpr Box kClockPanel{2196, 46, 500, 286};
inline constexpr float kClockPanelCut = 34;
inline constexpr Box kTimeArea{2246, 82, 400, 104};
inline constexpr Box kTimeAreaAlone{2230, 110, 432, 158};
inline constexpr Box kDayArea{2236, 212, 420, 34};
inline constexpr Box kMonthArea{2236, 262, 420, 34};

// Default place of the music card and of everything on it.
inline constexpr Box kMusicCard{2196, 428, 500, 330};
inline constexpr float kMusicCardCut = 34;
inline constexpr Box kCoverArea{2228, 460, 106, 106};
inline constexpr Point kMusicTitle{2356, 468};
inline constexpr Point kMusicArtist{2356, 516};
inline constexpr float kMusicTextRight = 2664;
inline constexpr Box kPlayerArea{2228, 592, 436, 84};

inline constexpr Box kNameArea{1622, 1180, 980, 172};

inline constexpr Box kIconButton{2554, 1022, 100, 64};
inline constexpr float kIconButtonCut = 16;

struct Placement {
    float scale;
    Point offset;
};

// Fills the display with the artwork, but never crops the essential area.
inline Placement FitArtwork(float width, float height) {
    const float cover = std::max(width / kArtWidth, height / kArtHeight);
    const float scale = std::min({cover, width / kEssential.width, height / kEssential.height});
    const float spareX = width - kArtWidth * scale;
    const float spareY = height - kArtHeight * scale;

    // Aligned to the right, so the ribbons always leave through the edge of the screen. Missing height is shared in proportion to the free margins.
    constexpr float kTopShare = kEssential.top / (kArtHeight - kEssential.height);
    return {scale, {spareX, spareY < 0 ? spareY * kTopShare : spareY / 2}};
}

}  // namespace costume::layout
