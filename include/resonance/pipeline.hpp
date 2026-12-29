#pragma once

#include <atomic>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace resonance {

using AudioFrame = std::uint64_t;
using Clock = std::chrono::steady_clock;
inline constexpr std::uint32_t model_sample_rate = 16'000;

struct AudioFormat {
    std::uint32_t sample_rate;
    std::uint32_t channels;
};

struct AudioBlock {
    std::span<const float> interleaved;
    AudioFrame first_frame;
    Clock::time_point captured_at;
};

struct AudioSink {
    virtual ~AudioSink() = default;
    virtual void push(AudioBlock block) noexcept = 0;
};

struct AudioSource {
    virtual ~AudioSource() = default;
    [[nodiscard]] virtual AudioFormat format() const = 0;
    virtual void start(AudioSink& sink) = 0;
    virtual void stop() noexcept = 0;
};

struct AudioBuffer : AudioSink {
    // The consumer owns pop and queued_frames. Frames retain their position after a drop.
    virtual std::optional<AudioBlock> pop(std::span<float> storage) noexcept = 0;
    [[nodiscard]] virtual std::size_t queued_frames() const noexcept = 0;
    [[nodiscard]] virtual AudioFrame dropped_frames() const noexcept = 0;
};

struct AudioPreprocessor {
    virtual ~AudioPreprocessor() = default;
    virtual void append(AudioBlock input, std::vector<float>& mono_model_samples) = 0;
    virtual void finish(std::vector<float>& mono_model_samples) = 0;
    virtual void reset() noexcept = 0;
};

struct SpeechDecision {
    enum class State { silence, speech_started, speech, speech_ended };
    State state;
    AudioFrame frame;
};

struct VoiceActivityDetector {
    virtual ~VoiceActivityDetector() = default;
    virtual SpeechDecision observe(std::span<const float> mono_frame, AudioFrame start) = 0;
    virtual void reset() noexcept = 0;
};

struct LogMel {
    std::size_t bands;
    std::size_t frames;
    std::vector<float> values; // Band-major storage.
};

struct FeatureExtractor {
    virtual ~FeatureExtractor() = default;
    [[nodiscard]] virtual LogMel extract(std::span<const float> mono) = 0;
};

struct TranscriptSegment {
    std::chrono::milliseconds start;
    std::chrono::milliseconds end;
    std::string text;
};

struct InferenceBackend {
    virtual ~InferenceBackend() = default;
    // The window begins at zero. Decoder callers translate local timestamps.
    [[nodiscard]] virtual std::vector<TranscriptSegment> transcribe(
        std::span<const float> mono, std::string_view prompt,
        const std::atomic_bool* cancellation = nullptr) = 0;
};

struct TranscriptEvent {
    // A partial replaces the visible hypothesis. Finals append immutable segments and clear the partial.
    enum class Kind { partial, final };
    Kind kind;
    std::uint64_t revision;
    std::vector<TranscriptSegment> segments;
};

struct TranscriptWindow {
    // Half-open range in model-rate samples on the source timeline.
    AudioFrame start;
    AudioFrame end;
    bool endpoint;
};

struct StreamingDecoder {
    virtual ~StreamingDecoder() = default;
    [[nodiscard]] virtual std::string context_for(AudioFrame) const { return {}; }
    virtual std::vector<TranscriptEvent> update(
        TranscriptWindow window, std::span<const TranscriptSegment> hypothesis) = 0;
    // Forget prompt and tentative words at a capture gap, keeping published revisions.
    virtual void discontinuity() noexcept {}
    virtual void reset() noexcept = 0;
};

struct SchedulingState {
    AudioFrame available_frames;
    AudioFrame frames_since_last_inference;
    Clock::duration last_inference_time;
    bool endpoint;
};

struct InferenceScheduler {
    virtual ~InferenceScheduler() = default;
    // Zero means defer, otherwise decode the newest contiguous window of this size.
    [[nodiscard]] virtual AudioFrame window_frames(SchedulingState state) const noexcept = 0;
};

struct Metric {
    enum class Kind { model_load, inference, first_partial, finalization, dropped_frames, backlog };
    Kind kind;
    Clock::time_point observed_at;
    double value; // Milliseconds for durations, frames for counts.
};

struct MetricsCollector {
    virtual ~MetricsCollector() = default;
    virtual void record(Metric metric) noexcept = 0;
};

} // namespace resonance
