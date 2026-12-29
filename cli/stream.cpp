#include "stream.hpp"
#include "json.hpp"
#include "resonance/audio_sources.hpp"
#include "resonance/reconcile.hpp"
#include "resonance/runtime.hpp"
#include "resonance/stream.hpp"
#include "resonance/vad.hpp"
#include "resonance/whisper_backend.hpp"

#include <charconv>
#include <csignal>
#include <iostream>

namespace {

using namespace resonance;
std::atomic_flag interrupted;

void interrupt(int) { interrupted.test_and_set(std::memory_order_relaxed); }

int read_number(const char* value, int minimum, int maximum) {
    const std::string_view text(value);
    int result{};
    const auto end = text.data() + text.size();
    const auto parse = std::from_chars(text.data(), end, result);
    if (parse.ec != std::errc{} || parse.ptr != end || result < minimum || result > maximum) {
        throw Error(ErrorCode::usage, "stream option is outside its supported numeric range");
    }
    return result;
}

struct Options {
    TranscriptionConfig transcription;
    std::filesystem::path vad_model;
    int seconds{30};
    int interval_ms{700};
    int window_ms{8000};
    bool json{};
    bool consensus{true};
};

Options read_options(std::span<char*> args, bool replay) {
    Options options;
    while (!args.empty()) {
        const std::string_view key(args.front());
        if (key == "--json") {
            options.json = true;
            args = args.subspan(1);
            continue;
        }
        if (args.size() < 2) {
            throw Error(ErrorCode::usage, "stream option requires a value");
        }
        if (key == "--model") {
            options.transcription.model_path = args[1];
        } else if (key == "--silero") {
            options.vad_model = args[1];
        } else if (key == "--seconds" && !replay) {
            options.seconds = read_number(args[1], 1, 3600);
        } else if (key == "--interval-ms") {
            options.interval_ms = read_number(args[1], 300, 4000);
        } else if (key == "--window-ms") {
            options.window_ms = read_number(args[1], 600, 8000);
        } else if (key == "--decoder") {
            const std::string_view decoder(args[1]);
            if (decoder != "consensus" && decoder != "endpoint") {
                throw Error(ErrorCode::usage, "decoder must be consensus or endpoint");
            }
            options.consensus = decoder == "consensus";
        } else if (key == "--threads") {
            options.transcription.threads = static_cast<std::uint32_t>(read_number(args[1], 1, 64));
        } else {
            throw Error(ErrorCode::usage, "unknown stream option. Run resonance --help.");
        }
        args = args.subspan(2);
    }
    options.transcription.validate();
    return options;
}

void deliver(const TranscriptEvent& event, bool json) {
    const bool final = event.kind == TranscriptEvent::Kind::final;
    if (!json) {
        if (event.segments.empty()) {
            std::cout << "Partial cleared\n";
        }
        for (const auto& segment : event.segments) {
            std::cout << (final ? "Final   " : "Partial ") << segment.start.count() << "–"
                      << segment.end.count() << " ms  " << segment.text << '\n';
        }
    } else {
        std::cout << "{\"event\":\"" << (final ? "final" : "partial")
                  << "\",\"revision\":" << event.revision << ",\"segments\":[";
        for (std::size_t i = 0; i < event.segments.size(); ++i) {
            const auto& segment = event.segments[i];
            if (i) {
                std::cout << ',';
            }
            std::cout << "{\"start_ms\":" << segment.start.count() << ",\"end_ms\":"
                      << segment.end.count() << ",\"text\":";
            json_string(std::cout, segment.text);
            std::cout << '}';
        }
        std::cout << "]}\n";
    }
    std::cout.flush();
}

void print_report(const StreamStats& stats) {
    const auto latency = [](std::optional<double> value) {
        return value ? std::to_string(*value) : "null";
    };
    std::cout << "{\"event\":\"summary\",\"inference_calls\":" << stats.inference_calls
              << ",\"prompted_inference_calls\":" << stats.prompted_inference_calls
              << ",\"partial_events\":" << stats.partial_events
              << ",\"final_events\":" << stats.final_events
              << ",\"early_final_events\":" << stats.early_final_events
              << ",\"dropped_source_frames\":" << stats.dropped_source_frames
              << ",\"max_queued_source_frames\":" << stats.max_queued_source_frames
              << ",\"total_inference_ms\":" << stats.total_inference_ms
              << ",\"total_reconciliation_ms\":" << stats.total_reconciliation_ms
              << ",\"first_partial_ms\":" << latency(stats.first_partial_ms)
              << ",\"last_finalization_ms\":" << latency(stats.last_finalization_ms)
              << ",\"mean_segment_finalization_ms\":" << latency(stats.mean_segment_finalization_ms) << "}\n";
}

} // namespace

int stream(std::span<char*> args, bool replay) {
    if (replay && (args.empty() || std::string_view(args.front()).starts_with("--"))) {
        throw Error(ErrorCode::usage, "replay requires a WAV input path");
    }
    const auto options = read_options(replay ? args.subspan(1) : args, replay);
#ifndef __APPLE__
    if (!replay) {
        throw Error(ErrorCode::audio, "live microphone capture requires macOS");
    }
#endif
    std::optional<WavAudio> audio;
    if (replay) {
        audio = read_wav(args.front());
    }
    WhisperBackend backend(options.transcription);
    std::unique_ptr<VoiceActivityDetector> vad;
    if (options.vad_model.empty()) {
        vad = std::make_unique<EnergyVad>();
    } else {
        vad = std::make_unique<SileroVad>(options.vad_model);
    }
    constexpr auto frames_per_ms = model_sample_rate / 1'000;
    FixedScheduler scheduler(static_cast<AudioFrame>(options.interval_ms) * frames_per_ms,
                             600 * frames_per_ms,
                             static_cast<AudioFrame>(options.window_ms) * frames_per_ms);
    WindowDecoder endpoint;
    ConsensusDecoder consensus;
    StreamingDecoder& decoder = options.consensus ? static_cast<StreamingDecoder&>(consensus) : endpoint;
    StreamHooks hooks;
    hooks.transcript = [&](const TranscriptEvent& event) { deliver(event, options.json); };
    if (options.json) {
        hooks.speech = [](SpeechDecision decision) {
            const auto* event = decision.state == SpeechDecision::State::speech_started
                ? "speech_started" : "speech_ended";
            std::cout << "{\"event\":\"" << event << "\",\"at_ms\":"
                      << decision.frame / frames_per_ms << "}\n" << std::flush;
        };
    }
    hooks.gap = [&](AudioFrame start, AudioFrame end) {
        if (options.json) {
            std::cout << "{\"event\":\"audio_gap\",\"start_source_frame\":" << start
                      << ",\"end_source_frame\":" << end << "}\n" << std::flush;
        } else {
            std::cerr << "Audio gap from source frame " << start << " to " << end << '\n';
        }
    };
    StreamStats stats;

    interrupted.clear(std::memory_order_relaxed);
    std::signal(SIGINT, interrupt);
    if (audio) {
        const auto block = audio->format.sample_rate / 50;
        WavReplaySource source(std::move(*audio), block);
        hooks.done = [&] { return source.finished() || interrupted.test(std::memory_order_relaxed); };
        stats = run_stream(source, block, *vad, backend, scheduler, decoder, hooks);
    } else {
#ifdef __APPLE__
        MicrophoneSource source;
        const auto stop_at = Clock::now() + std::chrono::seconds(options.seconds);
        bool heard_audio = false;
        hooks.levels = [&](float, float) { heard_audio = true; };
        hooks.done = [&] {
            return interrupted.test(std::memory_order_relaxed) || source.failed() || Clock::now() >= stop_at;
        };
        stats = run_stream(source, source.block_frames(), *vad, backend, scheduler, decoder, hooks);
        if (source.failed() || (!heard_audio && !interrupted.test(std::memory_order_relaxed))) {
            throw Error(ErrorCode::audio, "no usable microphone audio. Check device and permission.");
        }
#endif
    }
    if (options.json) {
        print_report(stats);
    } else {
        std::cerr << stats.inference_calls << " inference calls, " << stats.dropped_source_frames
                  << " dropped source frames\n";
    }
    return 0;
}
