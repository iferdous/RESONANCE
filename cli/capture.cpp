#include "capture.hpp"
#include "resonance/audio_sources.hpp"
#include "resonance/runtime.hpp"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <iostream>

using namespace std::chrono_literals;

int capture(std::span<char*> args) {
    using namespace resonance;
    int duration = 5;
    if (args.size() == 1) {
        const std::string_view value(args.front());
        const auto end = value.data() + value.size();
        const auto result = std::from_chars(value.data(), end, duration);
        if (result.ec != std::errc{} || result.ptr != end || duration < 1 || duration > 30) {
            throw Error(ErrorCode::usage, "capture duration must be 1–30 seconds");
        }
    } else if (!args.empty()) {
        throw Error(ErrorCode::usage, "usage: resonance capture [SECONDS]");
    }

    // Declare the source after its sink so it quiesces on exceptional exits.
    auto mic = std::make_unique<MicrophoneSource>();
    const auto format = mic->format();
    SpscAudioBuffer buffer(32, mic->block_frames(), format.channels);
    std::vector<float> storage(mic->block_frames() * format.channels);
    auto source = std::move(mic);
    source->start(buffer);
    const auto stop_at = Clock::now() + std::chrono::seconds(duration);
    AudioFrame frames = 0;
    float peak = 0;
    const auto drain = [&] {
        while (auto block = buffer.pop(storage)) {
            frames += block->interleaved.size() / format.channels;
            for (const float sample : block->interleaved) {
                peak = std::max(peak, std::abs(sample));
            }
        }
    };
    while (Clock::now() < stop_at && !source->failed()) {
        drain();
        std::this_thread::sleep_for(5ms);
    }
    source->stop();
    drain();
    if (source->failed() || frames == 0) {
        throw Error(ErrorCode::audio, "microphone delivered no usable audio. Check device and permission.");
    }
    std::cout << frames << " frames at " << format.sample_rate << " Hz, peak " << peak
              << ", dropped " << buffer.dropped_frames() << " frames\n";
    return 0;
}
