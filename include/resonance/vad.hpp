#pragma once

#include "resonance/pipeline.hpp"

namespace resonance {

inline constexpr std::size_t vad_frame_size = 512;

struct VadTiming {
    std::size_t attack_frames{3};
    std::size_t release_frames{12};
};

class SpeechGate {
public:
    explicit SpeechGate(VadTiming timing);
    SpeechDecision update(bool above_onset, bool above_release, AudioFrame frame) noexcept;
    void reset() noexcept;
    [[nodiscard]] bool active() const noexcept { return active_; }

private:
    VadTiming timing_;
    bool active_{false};
    std::size_t consecutive_{};
    AudioFrame pending_onset_{};
};

class EnergyVad final : public VoiceActivityDetector {
public:
    explicit EnergyVad(VadTiming timing = {}, float minimum_rms = 0.006F);
    SpeechDecision observe(std::span<const float> mono_frame, AudioFrame start) override;
    void reset() noexcept override;

private:
    SpeechGate gate_;
    float minimum_rms_;
    float noise_rms_{0.0015F};
};

} // namespace resonance
