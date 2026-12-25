#pragma once

#include "resonance/wav.hpp"

#include <atomic>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <thread>

namespace resonance {

class SpscAudioBuffer final : public AudioBuffer {
public:
    SpscAudioBuffer(std::size_t blocks, std::size_t frames_per_block, std::uint32_t channels);
    void push(AudioBlock block) noexcept override;
    std::optional<AudioBlock> pop(std::span<float> storage) noexcept override;
    [[nodiscard]] std::size_t queued_frames() const noexcept override;
    [[nodiscard]] AudioFrame dropped_frames() const noexcept override;

private:
    struct BlockHeader {
        std::size_t samples{};
        AudioFrame first_frame{};
        Clock::time_point captured_at{};
    };

    std::size_t samples_per_block_;
    std::uint32_t channels_;
    std::vector<BlockHeader> headers_;
    std::vector<float> samples_;
    alignas(64) std::atomic<std::size_t> read_{0};
    alignas(64) std::atomic<std::size_t> write_{0};
    alignas(64) std::atomic<AudioFrame> dropped_{0};
};

class WavReplaySource final : public AudioSource {
public:
    explicit WavReplaySource(WavAudio audio, std::size_t block_frames);
    ~WavReplaySource() override;
    [[nodiscard]] AudioFormat format() const override;
    [[nodiscard]] bool finished() const noexcept;
    void start(AudioSink& sink) override;
    void stop() noexcept override;

private:
    void replay(AudioSink& sink);

    WavAudio audio_;
    std::size_t block_frames_;
    std::thread worker_;
    std::mutex stop_mutex_;
    std::condition_variable stop_condition_;
    bool stop_requested_{false};
    std::atomic_bool finished_{true};
};

#ifdef __APPLE__
class MicrophoneSource final : public AudioSource {
public:
    MicrophoneSource();
    ~MicrophoneSource() override;
    [[nodiscard]] AudioFormat format() const override;
    [[nodiscard]] std::size_t block_frames() const noexcept;
    [[nodiscard]] bool failed() const noexcept;
    void start(AudioSink& sink) override;
    void stop() noexcept override;

private:
    struct Capture;
    std::unique_ptr<Capture> capture_;
};
#endif

} // namespace resonance
