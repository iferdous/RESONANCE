#include "resonance/runtime.hpp"
#include "resonance/vad.hpp"

#include <array>
#include <iostream>

namespace {
using namespace resonance;
using State = SpeechDecision::State;

bool test_gate() {
    SpeechGate gate({3, 4});
    // A single loud frame is ignored, then three sustained frames confirm onset.
    if (gate.update(true, true, 0).state != State::silence ||
        gate.update(false, false, 512).state != State::silence ||
        gate.update(true, true, 1024).state != State::silence ||
        gate.update(true, true, 1536).state != State::silence) {
        return false;
    }
    const auto onset = gate.update(true, true, 2048);
    if (onset.state != State::speech_started || onset.frame != 1024) {
        return false;
    }

    // A signal between the onset and release thresholds keeps speech open.
    if (gate.update(false, false, 2560).state != State::speech ||
        gate.update(false, true, 3072).state != State::speech) {
        return false;
    }
    for (AudioFrame position : std::array<AudioFrame, 3>{3584, 4096, 4608}) {
        if (gate.update(false, false, position).state != State::speech) {
            return false;
        }
    }
    const auto endpoint = gate.update(false, false, 5120);
    return endpoint.state == State::speech_ended && endpoint.frame == 5632 && !gate.active();
}

bool test_energy() {
    EnergyVad vad({3, 4});
    std::array<float, vad_frame_size> frame{};
    AudioFrame position = 0;
    const auto next = [&] {
        const auto result = vad.observe(frame, position);
        position += vad_frame_size;
        return result;
    };
    for (int i = 0; i < 300; ++i) {
        if (next().state != State::silence) {
            return false;
        }
    }
    frame.fill(0.004F);
    for (int i = 0; i < 100; ++i) {
        if (next().state != State::silence) {
            return false;
        }
    }
    frame.fill(0.009F);
    for (int i = 0; i < 10; ++i) {
        if (next().state != State::silence) {
            return false;
        }
    }

    vad.reset();
    return next().state == State::silence && next().state == State::silence &&
           next().state == State::speech_started;
}

bool test_invalid_frame() {
    EnergyVad vad;
    const std::array<float, 20> short_frame{};
    try {
        vad.observe(short_frame, 0);
    } catch (const Error& error) {
        return error.code() == ErrorCode::audio;
    }
    return false;
}

} // namespace

int main() {
    if (!test_gate() || !test_energy() || !test_invalid_frame()) {
        std::cerr << "VAD timing, adaptive energy or validation check failed\n";
        return 1;
    }
}
