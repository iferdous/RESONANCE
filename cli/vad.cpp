#include "vad.hpp"
#include "resonance/dsp.hpp"
#include "resonance/runtime.hpp"
#include "resonance/vad.hpp"
#include "resonance/wav.hpp"

#include <algorithm>
#include <array>
#include <iostream>
#include <memory>

int inspect_vad(std::span<char*> args) {
    using namespace resonance;
    const bool silero = args.size() == 3 && std::string_view(args[1]) == "--silero";
    if (args.size() != 1 && !silero) {
        throw Error(ErrorCode::usage, "usage: resonance vad RECORDING.wav [--silero MODEL]");
    }
#ifndef RESONANCE_HAS_WHISPER
    if (silero) {
        throw Error(ErrorCode::model, "Silero requires the baseline build with whisper.cpp");
    }
#endif

    const auto wav = read_wav(args.front());
    PcmPreprocessor preprocessor(wav.format);
    std::vector<float> mono;
    preprocessor.append({wav.interleaved, 0, {}}, mono);
    preprocessor.finish(mono);
    std::unique_ptr<VoiceActivityDetector> detector;
#ifdef RESONANCE_HAS_WHISPER
    if (silero) {
        detector = std::make_unique<SileroVad>(args[2]);
    } else
#endif
    {
        detector = std::make_unique<EnergyVad>();
    }

    std::vector<std::pair<AudioFrame, AudioFrame>> regions;
    std::optional<AudioFrame> onset;
    const auto observe = [&](std::span<const float> frame, AudioFrame start) {
        const auto decision = detector->observe(frame, start);
        if (decision.state == SpeechDecision::State::speech_started) {
            onset = decision.frame;
        } else if (decision.state == SpeechDecision::State::speech_ended && onset) {
            regions.emplace_back(*onset, std::min(decision.frame, static_cast<AudioFrame>(mono.size())));
            onset.reset();
        }
    };

    const auto started = Clock::now();
    std::size_t offset = 0;
    for (; offset + vad_frame_size <= mono.size(); offset += vad_frame_size) {
        observe(std::span(mono).subspan(offset, vad_frame_size), offset);
    }
    if (offset < mono.size()) {
        std::array<float, vad_frame_size> tail{};
        const auto remaining = std::span(mono).subspan(offset);
        std::copy(remaining.begin(), remaining.end(), tail.begin());
        observe(tail, offset);
    }
    if (onset) {
        regions.emplace_back(*onset, mono.size());
    }

    const auto elapsed = std::chrono::duration<double, std::milli>(Clock::now() - started).count();
    std::cout << "{\"mode\":\"" << (silero ? "silero" : "energy")
              << "\",\"vad_ms\":" << elapsed << ",\"sample_rate\":" << model_sample_rate
              << ",\"frame_samples\":" << vad_frame_size << ",\"total_frames\":" << mono.size()
              << ",\"regions\":[";
    for (std::size_t i = 0; i < regions.size(); ++i) {
        if (i) {
            std::cout << ',';
        }
        std::cout << '[' << regions[i].first << ',' << regions[i].second << ']';
    }
    std::cout << "]}\n";
    return 0;
}
