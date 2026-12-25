#include "resonance/audio_sources.hpp"
#include "resonance/runtime.hpp"

#include <algorithm>
#include <bit>
#include <limits>

namespace resonance {
namespace {

std::size_t checked_size(std::size_t values, std::size_t count) {
    if (count == 0 || values == 0 || values > std::numeric_limits<std::size_t>::max() / count) {
        throw Error(ErrorCode::usage, "invalid audio buffer dimensions");
    }
    return values * count;
}

std::size_t ring_capacity(std::size_t blocks) {
    if (!std::has_single_bit(blocks)) {
        throw Error(ErrorCode::usage, "audio buffer block capacity must be a power of two");
    }
    return blocks;
}

} // namespace

static_assert(std::atomic<AudioFrame>::is_always_lock_free);
static_assert(std::atomic<std::size_t>::is_always_lock_free);

SpscAudioBuffer::SpscAudioBuffer(
    std::size_t blocks, std::size_t frames_per_block, std::uint32_t channels)
    : samples_per_block_(checked_size(frames_per_block, channels)), channels_(channels),
      headers_(ring_capacity(blocks)), samples_(checked_size(blocks, samples_per_block_)) {}

void SpscAudioBuffer::push(AudioBlock block) noexcept {
    if (block.interleaved.empty()) {
        return;
    }
    const auto cursor = write_.load(std::memory_order_relaxed);
    const auto consumed = read_.load(std::memory_order_acquire);
    if (cursor - consumed == headers_.size() || block.interleaved.size() > samples_per_block_ ||
        block.interleaved.size() % channels_ != 0) {
        dropped_.fetch_add(block.interleaved.size() / channels_, std::memory_order_relaxed);
        return;
    }
    const auto slot = cursor % headers_.size();
    std::copy(block.interleaved.begin(), block.interleaved.end(),
              samples_.data() + slot * samples_per_block_);
    headers_[slot] = {block.interleaved.size(), block.first_frame, block.captured_at};
    write_.store(cursor + 1, std::memory_order_release);
}

std::optional<AudioBlock> SpscAudioBuffer::pop(std::span<float> storage) noexcept {
    const auto cursor = read_.load(std::memory_order_relaxed);
    if (cursor == write_.load(std::memory_order_acquire)) {
        return std::nullopt;
    }
    const auto slot = cursor % headers_.size();
    const auto header = headers_[slot];
    if (storage.size() < header.samples) {
        return std::nullopt;
    }
    const auto* source = samples_.data() + slot * samples_per_block_;
    std::copy_n(source, header.samples, storage.data());
    read_.store(cursor + 1, std::memory_order_release);
    return AudioBlock{storage.first(header.samples), header.first_frame, header.captured_at};
}

std::size_t SpscAudioBuffer::queued_frames() const noexcept {
    // The consumer calls this method. Unconsumed slots cannot be reused by the producer.
    const auto consumed = read_.load(std::memory_order_relaxed);
    const auto pending = write_.load(std::memory_order_acquire) - consumed;
    std::size_t frames = 0;
    for (std::size_t offset = 0; offset < pending; ++offset) {
        frames += headers_[(consumed + offset) % headers_.size()].samples / channels_;
    }
    return frames;
}

AudioFrame SpscAudioBuffer::dropped_frames() const noexcept {
    return dropped_.load(std::memory_order_relaxed);
}

WavReplaySource::WavReplaySource(WavAudio audio, std::size_t block_frames)
    : audio_(std::move(audio)), block_frames_(block_frames) {
    if (format().sample_rate == 0 || format().channels == 0 || block_frames_ == 0 ||
        audio_.interleaved.size() % format().channels != 0) {
        throw Error(ErrorCode::audio, "invalid paced replay format");
    }
}

WavReplaySource::~WavReplaySource() {
    stop();
}

AudioFormat WavReplaySource::format() const {
    return audio_.format;
}

bool WavReplaySource::finished() const noexcept {
    return finished_.load(std::memory_order_acquire);
}

void WavReplaySource::start(AudioSink& sink) {
    if (worker_.joinable()) {
        throw Error(ErrorCode::usage, "replay source is already started");
    }
    stop_requested_ = false;
    finished_.store(false, std::memory_order_relaxed);
    try {
        worker_ = std::thread(&WavReplaySource::replay, this, std::ref(sink));
    } catch (...) {
        finished_.store(true, std::memory_order_release);
        throw;
    }
}

void WavReplaySource::stop() noexcept {
    {
        const std::lock_guard lock(stop_mutex_);
        stop_requested_ = true;
    }
    stop_condition_.notify_one();
    if (worker_.joinable()) {
        worker_.join();
    }
}

void WavReplaySource::replay(AudioSink& sink) {
    const auto origin = Clock::now();
    const auto total = audio_.interleaved.size() / format().channels;
    auto timestamp = [this, origin](std::size_t frame) {
        return origin + std::chrono::duration_cast<Clock::duration>(
            std::chrono::duration<double>(static_cast<double>(frame) / format().sample_rate));
    };
    for (std::size_t start = 0; start < total;) {
        const auto frames = std::min(block_frames_, total - start);
        {
            std::unique_lock lock(stop_mutex_);
            if (stop_condition_.wait_until(lock, timestamp(start + frames),
                                           [this] { return stop_requested_; })) {
                break;
            }
        }
        sink.push({std::span(audio_.interleaved).subspan(
                       start * format().channels, frames * format().channels),
                   start, timestamp(start)});
        start += frames;
    }
    finished_.store(true, std::memory_order_release);
}

} // namespace resonance
