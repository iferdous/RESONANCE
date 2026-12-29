#include "resonance/vad.hpp"
#include "resonance/wav.hpp"

#include <array>
#include <iostream>
#include <utility>

namespace {
using namespace resonance;
using State = SpeechDecision::State;

std::vector<std::pair<State, AudioFrame>> transitions(SileroVad& detector,
                                                      std::span<const float> audio) {
    std::vector<std::pair<State, AudioFrame>> events;
    for (std::size_t frame = 0; frame + vad_frame_size <= audio.size(); frame += vad_frame_size) {
        const auto decision = detector.observe(audio.subspan(frame, vad_frame_size), frame);
        if (decision.state == State::speech_started || decision.state == State::speech_ended) {
            events.emplace_back(decision.state, decision.frame);
        }
    }
    return events;
}
} // namespace

int main(int argc, char** argv) {
    if (argc != 3) {
        return 2;
    }
    try {
        const auto audio = read_wav(argv[1]);
        if (audio.format.sample_rate != model_sample_rate || audio.format.channels != 1) {
            return 2;
        }
        SileroVad detector(argv[2]);
        const auto speech = transitions(detector, audio.interleaved);
        if (speech.empty() || speech.front().first != State::speech_started) {
            std::cerr << "Silero did not detect speech in the reference clip\n";
            return 1;
        }
        detector.reset();
        const std::array<float, 90 * vad_frame_size> silence{};
        if (!transitions(detector, silence).empty()) {
            std::cerr << "Silero detected speech in silence after reset\n";
            return 1;
        }
        detector.reset();
        if (transitions(detector, audio.interleaved) != speech) {
            std::cerr << "Silero reset did not reproduce the reference decisions\n";
            return 1;
        }
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
