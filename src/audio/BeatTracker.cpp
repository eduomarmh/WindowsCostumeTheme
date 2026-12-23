#include "audio/BeatTracker.h"

#include <algorithm>
#include <cmath>

namespace costume {
namespace {

constexpr float kBlockSeconds = 0.01f;
constexpr float kBassHertz = 130.0f;
constexpr float kTrebleHertz = 1800.0f;
constexpr float kPeakFall = 0.9985f;      // Per block, halves within five seconds.
constexpr float kAverageShare = 0.02f;    // Per block, about half a second.
constexpr float kQuiet = 0.004f;          // Everything below is treated as silence.
constexpr float kBassRelease = 0.20f;
constexpr float kTrebleRelease = 0.14f;

float OnePole(float hertz, float sampleRate) { return 1.0f - std::exp(-6.2831853f * hertz / sampleRate); }

}  // namespace

BeatTracker::BeatTracker(float sampleRate) noexcept
    : blockSize_(std::max(static_cast<int>(sampleRate * kBlockSeconds), 1)),
      bassFilter_(OnePole(kBassHertz, sampleRate)),
      trebleFilter_(OnePole(kTrebleHertz, sampleRate)) {}

void BeatTracker::Band::Close(float samples, float contrast, float release) noexcept {
    const float loudness = std::sqrt(energy / samples);
    energy = 0;
    peak = std::max({peak * kPeakFall, loudness, kQuiet});
    average += (loudness - average) * kAverageShare;

    // A steady tone settles low, a hit stands out from the average.
    const float relative = loudness > kQuiet ? loudness / peak : 0.0f;
    const float steady = average / peak * contrast;
    const float target = std::clamp((relative - steady) / std::max(1.0f - steady, 0.1f), 0.0f, 1.0f);
    level = target > level ? level + (target - level) * 0.6f : level * std::exp(-kBlockSeconds / release);
}

void BeatTracker::Feed(float sample) noexcept {
    low_[0] += (sample - low_[0]) * bassFilter_;
    low_[1] += (low_[0] - low_[1]) * bassFilter_;
    mid_ += (sample - mid_) * trebleFilter_;
    const float high = sample - mid_;
    bass_.energy += low_[1] * low_[1];
    treble_.energy += high * high;

    if (++filled_ == blockSize_) {
        filled_ = 0;
        const auto samples = static_cast<float>(blockSize_);
        bass_.Close(samples, 0.8f, kBassRelease);
        treble_.Close(samples, 0.6f, kTrebleRelease);
    }
}

void BeatTracker::Rest(float seconds) noexcept {
    bass_.level *= std::exp(-seconds / kBassRelease);
    treble_.level *= std::exp(-seconds / kTrebleRelease);
}

}  // namespace costume
