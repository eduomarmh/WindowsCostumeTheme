#include "audio/Spectrum.h"

#include <algorithm>
#include <cmath>
#include <utility>

namespace costume {
namespace {

constexpr float kPi = 3.14159265f;
constexpr float kLowestHertz = 45.0f;
constexpr float kHighestHertz = 13000.0f;
constexpr float kSinkSeconds = 0.16f;
constexpr float kPeakSeconds = 4.0f;
constexpr float kQuiet = 0.0008f;
constexpr float kTilt = 0.45f;  // High notes carry less energy, this evens the bars out.

}  // namespace

Spectrum::Spectrum(float sampleRate) noexcept : sampleRate_(sampleRate) {
    for (std::size_t i = 0; i < kWindow; ++i) {
        shape_[i] = 0.5f - 0.5f * std::cos(2.0f * kPi * static_cast<float>(i) / static_cast<float>(kWindow - 1));
    }
    const float highest = std::min(kHighestHertz, sampleRate * 0.45f);
    for (std::size_t i = 0; i < edges_.size(); ++i) {
        const float share = static_cast<float>(i) / static_cast<float>(kSpectrumBars);
        const float hertz = kLowestHertz * std::pow(highest / kLowestHertz, share);
        const auto bin = static_cast<std::size_t>(hertz * static_cast<float>(kWindow) / sampleRate);
        // Every bar gets a bin of its own, although the lowest notes lie closer together than the bins.
        edges_[i] = i == 0 ? std::max<std::size_t>(bin, 1) : std::max(bin, edges_[i - 1] + 1);
    }
}

void Spectrum::Feed(float sample) noexcept {
    samples_[next_] = sample;
    next_ = (next_ + 1) % kWindow;
}

// Radix-2 Fourier transform in place.
void Spectrum::Transform() noexcept {
    for (std::size_t i = 1, j = 0; i < kWindow; ++i) {
        std::size_t bit = kWindow >> 1;
        for (; j & bit; bit >>= 1) {
            j ^= bit;
        }
        j ^= bit;
        if (i < j) {
            std::swap(work_[i], work_[j]);
        }
    }
    for (std::size_t length = 2; length <= kWindow; length <<= 1) {
        const float angle = -2.0f * kPi / static_cast<float>(length);
        const std::complex<float> step(std::cos(angle), std::sin(angle));
        for (std::size_t start = 0; start < kWindow; start += length) {
            std::complex<float> turn(1.0f, 0.0f);
            for (std::size_t i = 0; i < length / 2; ++i) {
                const auto even = work_[start + i];
                const auto odd = work_[start + i + length / 2] * turn;
                work_[start + i] = even + odd;
                work_[start + i + length / 2] = even - odd;
                turn *= step;
            }
        }
    }
}

void Spectrum::Update(float seconds) noexcept {
    for (std::size_t i = 0; i < kWindow; ++i) {
        work_[i] = samples_[(next_ + i) % kWindow] * shape_[i];
    }
    Transform();

    SpectrumBars loudness{};
    float loudest = kQuiet;
    for (std::size_t bar = 0; bar < kSpectrumBars; ++bar) {
        float strongest = 0.0f;
        for (std::size_t bin = edges_[bar]; bin < std::min(edges_[bar + 1], kWindow / 2); ++bin) {
            strongest = std::max(strongest, std::abs(work_[bin]));
        }
        const float hertz = static_cast<float>(edges_[bar]) * sampleRate_ / static_cast<float>(kWindow);
        loudness[bar] = strongest * 4.0f / static_cast<float>(kWindow) * std::pow(hertz / kLowestHertz, kTilt);
        loudest = std::max(loudest, loudness[bar]);
    }
    peak_ = std::max(peak_ * std::exp(-seconds / kPeakSeconds), loudest);

    const float sink = std::exp(-seconds / kSinkSeconds);
    for (std::size_t bar = 0; bar < kSpectrumBars; ++bar) {
        const float target = std::pow(loudness[bar] / peak_, 0.7f);
        bars_[bar] = target > bars_[bar] ? bars_[bar] + (target - bars_[bar]) * 0.7f : std::max(bars_[bar] * sink, target);
    }
}

void Spectrum::Rest(float seconds) noexcept {
    for (float& bar : bars_) {
        bar *= std::exp(-seconds / kSinkSeconds);
    }
}

}  // namespace costume
