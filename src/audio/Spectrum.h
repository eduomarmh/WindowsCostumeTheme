#pragma once

#include <array>
#include <complex>
#include <cstddef>

namespace costume {

inline constexpr std::size_t kSpectrumBars = 36;
using SpectrumBars = std::array<float, kSpectrumBars>;

// Splits sound into bars from low to high notes, each between 0 and 1.
class Spectrum {
public:
    explicit Spectrum(float sampleRate) noexcept;

    void Feed(float sample) noexcept;
    // Measures the most recent samples. Bars rise at once and sink slowly.
    void Update(float seconds) noexcept;
    void Rest(float seconds) noexcept;

    const SpectrumBars& Bars() const noexcept { return bars_; }

private:
    static constexpr std::size_t kWindow = 2048;

    void Transform() noexcept;

    float sampleRate_;
    std::array<float, kWindow> samples_{};
    std::array<float, kWindow> shape_{};
    std::array<std::complex<float>, kWindow> work_{};
    std::array<std::size_t, kSpectrumBars + 1> edges_{};
    std::size_t next_ = 0;
    float peak_ = 0;
    SpectrumBars bars_{};
};

}  // namespace costume
