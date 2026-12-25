#pragma once

#include "resonance/pipeline.hpp"

#include <array>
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

} // namespace resonance
