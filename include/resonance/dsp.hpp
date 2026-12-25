#pragma once

#include "resonance/pipeline.hpp"

#include <array>
#include <complex>
#include <deque>

namespace resonance {

class PcmPreprocessor final : public AudioPreprocessor {
public:
    explicit PcmPreprocessor(AudioFormat input);
    void append(AudioBlock input, std::vector<float>& mono_model_samples) override;
    void finish(std::vector<float>& mono_model_samples) override;
    // Reset between disconnected source timelines.
    void reset() noexcept override;

private:
    void emit(std::vector<float>& output, bool finishing);

    static constexpr int radius = 16;
    static constexpr std::size_t phases = 256;
    AudioFormat format_;
    std::array<std::array<float, 2 * radius>, phases> kernel_{};
    std::deque<float> history_;
    std::uint64_t received_{};
    std::uint64_t discarded_{};
    std::uint64_t next_tick_{};
};

class WhisperFeatures final : public FeatureExtractor {
public:
    static constexpr std::size_t hop_samples = 160;
    static constexpr std::size_t max_seconds = 60;

    explicit WhisperFeatures(std::size_t bands = 80);
    [[nodiscard]] LogMel extract(std::span<const float> mono) override;

private:
    static constexpr std::size_t fft_size = 400;

    struct Filter {
        std::size_t start;
        std::vector<float> weights;
    };

    void fft(const float* input, std::size_t stride, std::span<std::complex<float>> output) const;

    std::array<float, fft_size> hann_{};
    std::array<std::complex<float>, fft_size> roots_{};
    std::vector<Filter> filters_;
};

} // namespace resonance
