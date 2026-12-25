#include "resonance/audio_sources.hpp"
#include "resonance/runtime.hpp"

#include <array>
#include <iostream>

using namespace resonance;
using namespace std::chrono_literals;

bool test_replay() {
    SpscAudioBuffer ring(8, 160, 1);
    WavReplaySource source({{16'000, 1}, std::vector<float>(660, 0.25F)}, 160);
    const auto began = Clock::now();
    source.start(ring);
    bool duplicate_rejected = false;
    try {
        source.start(ring);
    } catch (const Error& error) {
        duplicate_rejected = error.code() == ErrorCode::usage;
    }
    while (!source.finished()) {
        std::this_thread::sleep_for(1ms);
    }
    source.stop();
    if (!duplicate_rejected || Clock::now() - began < 41ms || ring.queued_frames() != 660) {
        return false;
    }
    std::array<float, 160> storage{};
    std::size_t frames = 0;
    Clock::time_point previous{};
    while (auto block = ring.pop(storage)) {
        if (block->first_frame != frames || block->captured_at <= previous ||
            block->interleaved.front() != 0.25F) {
            return false;
        }
        frames += block->interleaved.size();
        previous = block->captured_at;
    }
    for (int cycle = 0; cycle < 20; ++cycle) {
        source.start(ring);
        source.stop();
        if (!source.finished()) {
            return false;
        }
        while (ring.pop(storage)) {}
    }
    return frames == 660 && ring.dropped_frames() == 0;
}

int main() {
    if (!test_replay()) {
        std::cerr << "paced replay validation failed\n";
        return 1;
    }
}
