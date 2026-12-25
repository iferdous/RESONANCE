#include "capture.hpp"
#include "resonance/audio_sources.hpp"
#include "resonance/runtime.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <iostream>

namespace {

using namespace resonance;
using namespace std::chrono_literals;

struct CaptureSummary {
    AudioFrame frames{};
    AudioFrame dropped_frames{};
    std::size_t peak_queued_frames{};
    std::size_t discontinuities{};
    double elapsed_ms{};
    float peak{};
    bool timestamps_monotonic{true};
};

struct StopSource {
    AudioSource& source;
    ~StopSource() { source.stop(); }
};

template <class Done>
CaptureSummary collect(AudioSource& source, std::size_t block_frames, Done done) {
    const auto format = source.format();
    SpscAudioBuffer buffer(32, block_frames, format.channels);
    std::vector<float> storage(block_frames * format.channels);
    CaptureSummary result;
    AudioFrame next_frame{};
    std::optional<Clock::time_point> previous_timestamp;

    const auto drain = [&] {
        result.peak_queued_frames = std::max(result.peak_queued_frames, buffer.queued_frames());
        while (auto block = buffer.pop(storage)) {
            const auto frames_in_block = block->interleaved.size() / format.channels;
            result.frames += frames_in_block;
            if (block->first_frame != next_frame) {
                ++result.discontinuities;
            }
            next_frame = block->first_frame + frames_in_block;
            if (previous_timestamp && block->captured_at <= *previous_timestamp) {
                result.timestamps_monotonic = false;
            }
            previous_timestamp = block->captured_at;
            for (const float sample : block->interleaved) {
                if (std::isfinite(sample)) {
                    result.peak = std::max(result.peak, std::abs(sample));
                }
            }
        }
    };

    const auto began = Clock::now();
    {
        StopSource stop{source};
        source.start(buffer);
        const auto started = Clock::now();
        while (!done(started)) {
            drain();
            std::this_thread::sleep_for(5ms);
        }
    }
    drain();
    result.elapsed_ms = std::chrono::duration<double, std::milli>(Clock::now() - began).count();
    result.dropped_frames = buffer.dropped_frames();
    return result;
}

void print_summary(const CaptureSummary& result, AudioFormat format, std::string_view source,
                   bool json) {
    if (!json) {
        std::cout << result.frames << " frames at " << format.sample_rate << " Hz, peak "
                  << result.peak << ", dropped " << result.dropped_frames << " frames\n";
        return;
    }

    std::cout << "{\"source\":\"" << source << "\",\"frames\":" << result.frames
              << ",\"sample_rate\":" << format.sample_rate << ",\"channels\":" << format.channels
              << ",\"peak\":" << result.peak << ",\"dropped_frames\":" << result.dropped_frames
              << ",\"peak_queued_frames\":" << result.peak_queued_frames
              << ",\"discontinuities\":" << result.discontinuities
              << ",\"timestamps_monotonic\":" << std::boolalpha << result.timestamps_monotonic
              << ",\"elapsed_ms\":" << result.elapsed_ms << "}\n";
}

int read_duration(std::span<char*> args) {
    if (args.empty()) {
        return 5;
    }
    if (args.size() != 1) {
        throw Error(ErrorCode::usage, "usage: resonance capture [SECONDS] [--json]");
    }
    const std::string_view value(args.front());
    const auto end = value.data() + value.size();
    int seconds{};
    const auto result = std::from_chars(value.data(), end, seconds);
    if (result.ec != std::errc{} || result.ptr != end || seconds < 1 || seconds > 30) {
        throw Error(ErrorCode::usage, "capture duration must be 1–30 seconds");
    }
    return seconds;
}

} // namespace

int capture(std::span<char*> args) {
    const bool json = !args.empty() && std::string_view(args.back()) == "--json";
    if (json) {
        args = args.first(args.size() - 1);
    }
    if (!args.empty() && std::string_view(args.front()) == "--replay") {
        if (args.size() != 2) {
            throw Error(ErrorCode::usage, "usage: resonance capture --replay RECORDING.wav [--json]");
        }
        auto audio = read_wav(args[1]);
        const auto block_frames = audio.format.sample_rate / 50;
        WavReplaySource replay(std::move(audio), block_frames);
        const auto result = collect(replay, block_frames, [&](Clock::time_point) { return replay.finished(); });
        print_summary(result, replay.format(), "wav-replay", json);
        return 0;
    }

    const auto duration = std::chrono::seconds(read_duration(args));
#ifdef __APPLE__
    MicrophoneSource microphone;
    const auto result = collect(microphone, microphone.block_frames(), [&](Clock::time_point started) {
        return microphone.failed() || Clock::now() >= started + duration;
    });
    if (microphone.failed() || result.frames == 0) {
        throw Error(ErrorCode::audio, "microphone delivered no usable audio. Check device and permission.");
    }
    print_summary(result, microphone.format(), "microphone", json);
    return 0;
#else
    (void)duration;
    throw Error(ErrorCode::audio, "microphone capture requires macOS. WAV replay is available.");
#endif
}
