#include "resonance/audio_sources.hpp"

#include <array>
#include <iostream>
#include <thread>

using namespace resonance;
using namespace std::chrono_literals;

bool test_wrap_and_overflow() {
    SpscAudioBuffer ring(2, 4, 1);
    std::array<float, 4> audio{1, 2, 3, 4};
    std::array<float, 4> storage{};
    const auto origin = Clock::now();
    ring.push({audio, 0, origin});
    ring.push({std::span(audio).first(2), 4, origin + 1ms});
    ring.push({audio, 6, origin + 2ms});
    if (ring.dropped_frames() != 4 || ring.queued_frames() != 6 ||
        ring.pop(std::span(storage).first(3))) {
        return false;
    }
    const auto first = ring.pop(storage);
    if (!first || first->first_frame != 0 || first->captured_at != origin || storage != audio) {
        return false;
    }
    ring.push({audio, 10, origin + 3ms});
    const auto second = ring.pop(storage);
    if (!second || second->first_frame != 4 || second->interleaved.size() != 2) {
        return false;
    }
    const auto third = ring.pop(storage);
    return third && third->first_frame == 10 && storage == audio && !ring.pop(storage);
}

bool test_concurrent_transfer() {
    constexpr AudioFrame count = 100'000;
    SpscAudioBuffer ring(64, 1, 1);
    std::atomic_bool done{false};
    std::thread producer([&] {
        for (AudioFrame frame = 0; frame < count; ++frame) {
            const float sample = static_cast<float>(frame);
            ring.push({{&sample, 1}, frame, Clock::time_point{}});
            if (frame % 31 == 0) {
                std::this_thread::yield();
            }
        }
        done.store(true, std::memory_order_release);
    });
    AudioFrame consumed = 0;
    AudioFrame expected_at_least = 0;
    bool correct = true;
    const auto consume = [&](const AudioBlock& block) {
        correct &= block.first_frame >= expected_at_least &&
                   block.interleaved[0] == static_cast<float>(block.first_frame);
        expected_at_least = block.first_frame + 1;
        ++consumed;
    };
    std::array<float, 1> storage{};
    while (!done.load(std::memory_order_acquire)) {
        if (auto block = ring.pop(storage)) {
            consume(*block);
        } else {
            std::this_thread::yield();
        }
    }
    producer.join();
    while (auto block = ring.pop(storage)) {
        consume(*block);
    }
    std::cout << count << " frames produced, " << consumed << " consumed, "
              << ring.dropped_frames() << " dropped\n";
    return correct && consumed > 0 && consumed + ring.dropped_frames() == count;
}

bool test_stereo_and_oversized_blocks() {
    SpscAudioBuffer ring(2, 2, 2);
    const std::array<float, 6> audio{1, 2, 3, 4, 5, 6};
    std::array<float, 4> storage{};
    ring.push({audio, 0, {}});
    ring.push({std::span(audio).first(4), 3, {}});
    if (ring.dropped_frames() != 3 || ring.queued_frames() != 2) {
        return false;
    }
    const auto block = ring.pop(storage);
    return block && block->first_frame == 3 && storage == std::array<float, 4>{1, 2, 3, 4};
}

int main() {
    if (!test_wrap_and_overflow() || !test_stereo_and_oversized_blocks() ||
        !test_concurrent_transfer()) {
        std::cerr << "audio buffering validation failed\n";
        return 1;
    }
}
