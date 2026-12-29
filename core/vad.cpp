#include "resonance/vad.hpp"
#include "resonance/runtime.hpp"

#include <algorithm>
#include <cmath>

namespace resonance {

SpeechGate::SpeechGate(VadTiming timing) : timing_(timing) {
    if (!timing.attack_frames || !timing.release_frames) {
        throw Error(ErrorCode::usage, "VAD attack and release must be nonzero");
    }
}

SpeechDecision SpeechGate::update(bool above_onset, bool above_release, AudioFrame frame) noexcept {
    using State = SpeechDecision::State;
    if (active_) {
        consecutive_ = above_release ? 0 : consecutive_ + 1;
        if (consecutive_ >= timing_.release_frames) {
            reset();
            return {State::speech_ended, frame + vad_frame_size};
        }
        return {State::speech, frame};
    }
    if (!above_onset) {
        consecutive_ = 0;
        return {State::silence, frame};
    }
    if (consecutive_++ == 0) {
        pending_onset_ = frame;
    }
    if (consecutive_ < timing_.attack_frames) {
        return {State::silence, frame};
    }
    consecutive_ = 0;
    active_ = true;
    return {State::speech_started, pending_onset_};
}

void SpeechGate::reset() noexcept {
    active_ = false;
    consecutive_ = 0;
    pending_onset_ = 0;
}

EnergyVad::EnergyVad(VadTiming timing, float minimum_rms)
    : gate_(timing), minimum_rms_(minimum_rms) {
    if (!(minimum_rms > 0 && minimum_rms < 1)) {
        throw Error(ErrorCode::usage, "minimum VAD RMS must be between zero and one");
    }
}

SpeechDecision EnergyVad::observe(std::span<const float> mono_frame, AudioFrame start) {
    if (mono_frame.size() != vad_frame_size) {
        throw Error(ErrorCode::audio, "VAD requires 512 samples per frame");
    }
    float power = 0;
    for (const float sample : mono_frame) {
        power += sample * sample;
    }
    const float rms = std::sqrt(power / vad_frame_size);
    const auto onset = std::max(minimum_rms_, noise_rms_ * 3);
    const auto release = std::max(minimum_rms_ * 0.6F, noise_rms_ * 1.8F);
    if (!gate_.active() && rms < onset) {
        noise_rms_ = std::clamp(0.95F * noise_rms_ + 0.05F * rms, 0.0001F, 0.08F);
    }
    return gate_.update(rms >= onset, rms >= release, start);
}

void EnergyVad::reset() noexcept {
    gate_.reset();
    noise_rms_ = 0.0015F;
}

} // namespace resonance
