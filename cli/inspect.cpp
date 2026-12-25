#include "inspect.hpp"
#include "resonance/dsp.hpp"
#include "resonance/runtime.hpp"
#include "resonance/wav.hpp"

#include <algorithm>
#include <iomanip>
#include <iostream>

int inspect(std::span<char*> args) {
    using namespace resonance;
    if ((args.size() != 2 && args.size() != 4) ||
        std::string_view(args[1]) != "--spectrogram" ||
        (args.size() == 4 && std::string_view(args[2]) != "--bands")) {
        throw Error(ErrorCode::usage, "usage: resonance inspect RECORDING.wav --spectrogram [--bands 80|128]");
    }

    const std::string_view requested_bands = args.size() == 4 ? args[3] : "80";
    if (requested_bands != "80" && requested_bands != "128") {
        throw Error(ErrorCode::usage, "spectrogram bands must be 80 or 128");
    }
    const auto audio = read_wav(args.front());
    const auto frames = audio.interleaved.size() / audio.format.channels;
    if (frames > WhisperFeatures::max_seconds * audio.format.sample_rate) {
        throw Error(ErrorCode::audio, "spectrogram input must be 60 seconds or shorter");
    }

    PcmPreprocessor preprocessor(audio.format);
    std::vector<float> mono;
    preprocessor.append({audio.interleaved, 0, {}}, mono);
    preprocessor.finish(mono);
    WhisperFeatures feature_extractor(requested_bands == "128" ? 128 : 80);
    const auto started = Clock::now();
    const auto features = feature_extractor.extract(mono);
    const auto duration = std::chrono::duration<double, std::milli>(Clock::now() - started).count();

    constexpr auto hop = WhisperFeatures::hop_samples;
    const auto frame_count = (mono.size() + hop - 1) / hop;
    std::cout << std::setprecision(9) << "{\"sample_count\":" << mono.size()
              << ",\"sample_rate\":" << model_sample_rate << ",\"hop_samples\":" << hop
              << ",\"feature_ms\":" << duration << ",\"bands\":" << features.bands
              << ",\"frames\":" << frame_count << ",\"model_frames\":" << features.frames
              << ",\"mel\":[";
    for (std::size_t band = 0; band < features.bands; ++band) {
        for (std::size_t frame = 0; frame < frame_count; ++frame) {
            if (band || frame) {
                std::cout << ',';
            }
            std::cout << features.values[band * features.frames + frame];
        }
    }
    std::cout << "],\"waveform\":[";
    for (std::size_t start = 0; start < mono.size(); start += hop) {
        const auto block = std::span(mono).subspan(start, std::min(hop, mono.size() - start));
        const auto range = std::minmax_element(block.begin(), block.end());
        if (start) {
            std::cout << ',';
        }
        std::cout << '[' << *range.first << ',' << *range.second << ']';
    }
    std::cout << "]}\n";
    return 0;
}
