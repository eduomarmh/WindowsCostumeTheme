#pragma once

#include "audio/BeatTracker.h"
#include "core/Win.h"

#include <atomic>
#include <thread>

namespace costume {

// Measures how loud the sound of the computer is, on a thread of its own so that animation never waits for audio.
// Samples are reduced to a few levels right away. Nothing is recorded, stored or sent.
class SoundMonitor {
public:
    SoundMonitor();
    ~SoundMonitor();
    SoundMonitor(const SoundMonitor&) = delete;
    SoundMonitor& operator=(const SoundMonitor&) = delete;

    // While disabled, the thread sleeps and holds no audio device.
    void Enable(bool enabled) noexcept;

    SoundLevels Levels() const noexcept;

private:
    void Listen() noexcept;
    void Publish(const SoundLevels& levels) noexcept;

    UniqueHandle wake_;
    std::atomic<bool> enabled_ = false;
    std::atomic<bool> stopping_ = false;
    std::atomic<float> bass_ = 0;
    std::atomic<float> treble_ = 0;
    std::array<std::atomic<float>, kSpectrumBars> bars_{};
    std::thread thread_;
};

}  // namespace costume
