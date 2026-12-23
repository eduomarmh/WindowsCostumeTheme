#pragma once

#include "audio/Spectrum.h"

namespace costume {

struct SoundLevels {
    float bass = 0;    // 0..1, follows the beat
    float treble = 0;  // 0..1, follows voices, cymbals and strings
    SpectrumBars bars{};
};

// Turns samples into smooth levels. Quiet and loud music move the wallpaper alike, because each band is measured
// against its own recent peak.
class BeatTracker {
public:
    explicit BeatTracker(float sampleRate) noexcept;

    void Feed(float sample) noexcept;
    // Lets the levels fall while nothing is playing.
    void Rest(float seconds) noexcept;

    SoundLevels Levels() const noexcept { return {bass_.level, treble_.level, {}}; }

private:
    struct Band {
        float energy = 0;
        float peak = 0;
        float average = 0;
        float level = 0;

        void Close(float samples, float contrast, float release) noexcept;
    };

    int blockSize_;
    float bassFilter_;
    float trebleFilter_;
    float low_[2]{};
    float mid_ = 0;
    int filled_ = 0;
    Band bass_;
    Band treble_;
};

}  // namespace costume
