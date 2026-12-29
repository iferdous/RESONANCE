#pragma once

#include "resonance/pipeline.hpp"

#include <functional>

namespace resonance {

inline constexpr std::size_t stream_queue_blocks = 64;
inline constexpr AudioFrame stream_max_window_frames = 8 * model_sample_rate;

class FixedScheduler final : public InferenceScheduler {
public:
    explicit FixedScheduler(AudioFrame interval = 11'200, AudioFrame minimum = 9'600,
                            AudioFrame window = stream_max_window_frames);
    [[nodiscard]] AudioFrame window_frames(SchedulingState state) const noexcept override;

private:
    AudioFrame interval_;
    AudioFrame minimum_;
    AudioFrame window_;
};

class WindowDecoder final : public StreamingDecoder {
public:
    std::vector<TranscriptEvent> update(
        TranscriptWindow window, std::span<const TranscriptSegment> hypothesis) override;
    void reset() noexcept override;

private:
    std::uint64_t revision_{};
    bool has_partial_{false};
};

struct StreamHooks {
    // Return true to stop capture and drain accepted audio.
    std::function<bool()> done;
    std::function<void(const TranscriptEvent&)> transcript;
    std::function<void(SpeechDecision)> speech;
    // Source-clock frame range skipped between two accepted blocks.
    std::function<void(AudioFrame start, AudioFrame end)> gap;
    std::function<void(float, float)> levels;
    MetricsCollector* metrics{};
    // Cancel promptly, discarding pending audio and suppressing unfinished hypotheses.
    const std::atomic_bool* cancellation{};
};

struct StreamStats {
    std::uint64_t inference_calls{};
    std::uint64_t prompted_inference_calls{};
    std::uint64_t partial_events{};
    std::uint64_t final_events{};
    std::uint64_t early_final_events{};
    AudioFrame dropped_source_frames{};
    std::size_t max_queued_source_frames{};
    double total_inference_ms{};
    double total_reconciliation_ms{};
    std::optional<double> first_partial_ms;
    std::optional<double> last_finalization_ms;
    std::optional<double> mean_segment_finalization_ms;
    bool cancelled{};
};

[[nodiscard]] StreamStats run_stream(
    AudioSource& source, std::size_t source_block_frames, VoiceActivityDetector& vad,
    InferenceBackend& inference, InferenceScheduler& scheduler, StreamingDecoder& decoder,
    const StreamHooks& hooks);

} // namespace resonance
