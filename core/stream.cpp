#include "resonance/stream.hpp"
#include "resonance/audio_sources.hpp"
#include "resonance/dsp.hpp"
#include "resonance/runtime.hpp"
#include "resonance/vad.hpp"

#include <algorithm>
#include <array>
#include <thread>

namespace resonance {
namespace {

using namespace std::chrono_literals;
using State = SpeechDecision::State;

constexpr std::size_t preroll_blocks = 7;
static_assert(stream_max_window_frames % vad_frame_size == 0);

std::chrono::milliseconds audio_ms(AudioFrame frames) {
    return std::chrono::milliseconds(frames * 1'000 / model_sample_rate);
}

double milliseconds(Clock::duration time) {
    return std::chrono::duration<double, std::milli>(time).count();
}

struct SourceGuard {
    AudioSource& source;
    bool running = true;

    ~SourceGuard() { stop(); }

    void stop() noexcept {
        if (running) {
            running = false;
            source.stop();
        }
    }
};

class StreamProcessor {
public:
    StreamProcessor(VoiceActivityDetector& vad, InferenceBackend& inference,
                    InferenceScheduler& scheduler, StreamingDecoder& decoder,
                    const StreamHooks& hooks)
        : vad_(vad), inference_(inference), scheduler_(scheduler), decoder_(decoder), hooks_(hooks) {
        utterance_.reserve(stream_max_window_frames);
    }

    void origin(AudioFrame frame, Clock::time_point captured_at) {
        next_frame_ = origin_frame_ = frame;
        origin_time_ = captured_at;
    }

    [[nodiscard]] bool cancelled() const noexcept {
        return hooks_.cancellation && hooks_.cancellation->load(std::memory_order_relaxed);
    }

    void ingest(std::span<const float> mono) {
        while (!mono.empty() && !cancelled()) {
            const auto count = std::min(vad_frame_size - frame_used_, mono.size());
            std::copy_n(mono.begin(), count, frame_.begin() + static_cast<std::ptrdiff_t>(frame_used_));
            frame_used_ += count;
            mono = mono.subspan(count);
            if (frame_used_ == vad_frame_size) {
                process_frame();
                frame_used_ = 0;
            }
        }
    }

    void flush() {
        if (active_ && !cancelled()) {
            utterance_.insert(utterance_.end(), frame_.data(), frame_.data() + frame_used_);
            next_frame_ += frame_used_;
            decode(true);
        }
        frame_used_ = 0;
        active_ = false;
        preroll_count_ = 0;
        utterance_.clear();
        vad_.reset();
    }

    void metric(Metric::Kind kind, double value) const noexcept {
        if (hooks_.metrics) {
            hooks_.metrics->record({kind, Clock::now(), value});
        }
    }

    StreamStats stats;

private:
    Clock::time_point time_at(AudioFrame frame) const {
        return origin_time_ + audio_ms(frame - origin_frame_);
    }

    void process_frame() {
        if (hooks_.levels) {
            const auto range = std::minmax_element(frame_.begin(), frame_.end());
            hooks_.levels(*range.first, *range.second);
        }
        const auto decision = vad_.observe(frame_, next_frame_);
        next_frame_ += vad_frame_size;
        if (hooks_.speech && (decision.state == State::speech_started || decision.state == State::speech_ended)) {
            hooks_.speech(decision);
        }

        if (decision.state == State::speech_started) {
            active_ = true;
            speech_onset_ = decision.frame;
            const auto oldest = preroll_end_ + preroll_.size() - preroll_count_;
            for (std::size_t offset = 0; offset < preroll_count_; ++offset) {
                const auto& history = preroll_[(oldest + offset) % preroll_.size()];
                utterance_.insert(utterance_.end(), history.begin(), history.end());
            }
            frames_since_inference_ = utterance_.size();
            preroll_count_ = 0;
        }
        if (!active_) {
            preroll_[preroll_end_] = frame_;
            preroll_end_ = (preroll_end_ + 1) % preroll_.size();
            preroll_count_ = std::min(preroll_count_ + 1, preroll_.size());
            return;
        }

        utterance_.insert(utterance_.end(), frame_.begin(), frame_.end());
        frames_since_inference_ += vad_frame_size;
        const bool ended = decision.state == State::speech_ended;
        if (ended || utterance_.size() >= stream_max_window_frames) {
            decode(true);
            utterance_.clear();
            frames_since_inference_ = 0;
            active_ = !ended;
            speech_onset_ = next_frame_;
        } else {
            decode(false);
        }
    }

    void decode(bool endpoint) {
        const auto count = scheduler_.window_frames(
            {utterance_.size(), frames_since_inference_, last_inference_, endpoint});
        if (!count || cancelled()) {
            return;
        }
        if (count > utterance_.size()) {
            throw Error(ErrorCode::internal, "scheduler requested more audio than is available");
        }
        const TranscriptWindow window{next_frame_ - count, next_frame_, endpoint};
        const auto samples = std::span<const float>(utterance_).last(static_cast<std::size_t>(count));
        const auto context = decoder_.context_for(window.start);
        const auto began = Clock::now();
        std::vector<TranscriptSegment> segments;
        try {
            segments = inference_.transcribe(samples, context, hooks_.cancellation);
        } catch (const Error& error) {
            if (error.code() == ErrorCode::cancelled && cancelled()) {
                return;
            }
            throw;
        }
        if (cancelled()) {
            return;
        }
        const auto observed = Clock::now();
        last_inference_ = observed - began;
        frames_since_inference_ = 0;
        ++stats.inference_calls;
        stats.prompted_inference_calls += !context.empty();
        stats.total_inference_ms += milliseconds(last_inference_);
        metric(Metric::Kind::inference, milliseconds(last_inference_));
        const auto reconcile_started = Clock::now();
        const auto events = decoder_.update(window, segments);
        const auto reconciled = Clock::now();
        stats.total_reconciliation_ms += milliseconds(reconciled - reconcile_started);
        for (const auto& event : events) {
            if (event.kind == TranscriptEvent::Kind::partial) {
                ++stats.partial_events;
                if (!event.segments.empty() && !stats.first_partial_ms) {
                    const auto onset = time_at(std::max(speech_onset_, origin_frame_));
                    stats.first_partial_ms = milliseconds(reconciled - onset);
                    metric(Metric::Kind::first_partial, *stats.first_partial_ms);
                }
            } else {
                ++stats.final_events;
                stats.early_final_events += !endpoint;
                stats.last_finalization_ms = milliseconds(reconciled - time_at(next_frame_));
                for (const auto& segment : event.segments) {
                    const auto offset = std::max(0ms, segment.end - audio_ms(origin_frame_));
                    const auto elapsed = milliseconds(reconciled - (origin_time_ + offset));
                    const auto mean = stats.mean_segment_finalization_ms.value_or(0.0);
                    const auto finalized = static_cast<double>(++finalized_segments_);
                    stats.mean_segment_finalization_ms = mean + (elapsed - mean) / finalized;
                }
                metric(Metric::Kind::finalization, *stats.last_finalization_ms);
            }
            if (hooks_.transcript) {
                hooks_.transcript(event);
            }
        }
    }

    VoiceActivityDetector& vad_;
    InferenceBackend& inference_;
    InferenceScheduler& scheduler_;
    StreamingDecoder& decoder_;
    const StreamHooks& hooks_;
    std::array<float, vad_frame_size> frame_{};
    std::size_t frame_used_{};
    std::vector<float> utterance_;
    std::array<std::array<float, vad_frame_size>, preroll_blocks> preroll_{};
    std::size_t preroll_end_{};
    std::size_t preroll_count_{};
    bool active_{false};
    AudioFrame frames_since_inference_{};
    AudioFrame next_frame_{};
    AudioFrame origin_frame_{};
    AudioFrame speech_onset_{};
    std::uint64_t finalized_segments_{};
    Clock::time_point origin_time_{};
    Clock::duration last_inference_{};
};

} // namespace

FixedScheduler::FixedScheduler(AudioFrame interval, AudioFrame minimum, AudioFrame window)
    : interval_(interval), minimum_(minimum), window_(window) {
    if (!interval || !minimum || window < minimum) {
        throw Error(ErrorCode::usage, "invalid fixed inference scheduler limits");
    }
}

AudioFrame FixedScheduler::window_frames(SchedulingState state) const noexcept {
    if (state.endpoint) {
        return state.available_frames;
    }
    if (state.available_frames < minimum_ || state.frames_since_last_inference < interval_) {
        return 0;
    }
    return std::min(state.available_frames, window_);
}

std::vector<TranscriptEvent> WindowDecoder::update(
    TranscriptWindow window, std::span<const TranscriptSegment> hypothesis) {
    if (hypothesis.empty() && !has_partial_) {
        return {};
    }
    const auto kind = window.endpoint && !hypothesis.empty()
        ? TranscriptEvent::Kind::final : TranscriptEvent::Kind::partial;
    TranscriptEvent event{kind, ++revision_, {hypothesis.begin(), hypothesis.end()}};
    const auto offset = audio_ms(window.start);
    for (auto& segment : event.segments) {
        segment.start += offset;
        segment.end += offset;
    }
    has_partial_ = !window.endpoint && !hypothesis.empty();
    return {std::move(event)};
}

void WindowDecoder::reset() noexcept {
    revision_ = 0;
    has_partial_ = false;
}

StreamStats run_stream(
    AudioSource& source, std::size_t source_block_frames, VoiceActivityDetector& vad,
    InferenceBackend& inference, InferenceScheduler& scheduler, StreamingDecoder& decoder,
    const StreamHooks& hooks) {
    const auto format = source.format();
    PcmPreprocessor preprocessing(format);
    SpscAudioBuffer buffer(stream_queue_blocks, source_block_frames, format.channels);
    std::vector<float> storage(source_block_frames * format.channels);
    std::vector<float> processed;
    StreamProcessor session(vad, inference, scheduler, decoder, hooks);
    std::optional<AudioFrame> next_input;
    AudioFrame dropped = 0;
    vad.reset();
    decoder.reset();

    const auto check_drops = [&] {
        const auto total = buffer.dropped_frames();
        if (total > dropped) {
            session.metric(Metric::Kind::dropped_frames, static_cast<double>(total - dropped));
            dropped = total;
        }
    };
    const auto finish_timeline = [&] {
        processed.clear();
        preprocessing.finish(processed);
        session.ingest(processed);
        session.flush();
    };
    const auto consume = [&](AudioBlock block) {
        if (block.first_frame != next_input) {
            if (next_input) {
                finish_timeline();
                decoder.discontinuity();
                if (hooks.gap && block.first_frame > *next_input && !session.cancelled()) {
                    hooks.gap(*next_input, block.first_frame);
                }
            }
            session.origin(block.first_frame * model_sample_rate / format.sample_rate, block.captured_at);
        }
        next_input = block.first_frame + block.interleaved.size() / format.channels;
        processed.clear();
        preprocessing.append(block, processed);
        const auto queued = buffer.queued_frames();
        session.stats.max_queued_source_frames = std::max(queued, session.stats.max_queued_source_frames);
        session.metric(Metric::Kind::backlog, static_cast<double>(queued));
        session.ingest(processed);
        check_drops();
    };

    if (!session.cancelled()) {
        SourceGuard guard{source};
        source.start(buffer);
        while (!session.cancelled() && !(hooks.done && hooks.done())) {
            if (auto block = buffer.pop(storage)) {
                consume(*block);
            } else {
                std::this_thread::sleep_for(2ms);
            }
        }
        guard.stop();
        while (!session.cancelled()) {
            auto block = buffer.pop(storage);
            if (!block) {
                break;
            }
            consume(*block);
        }
        if (!session.cancelled()) {
            finish_timeline();
        }
    }
    check_drops();
    session.stats.dropped_source_frames = dropped;
    session.stats.cancelled = session.cancelled();
    return session.stats;
}

} // namespace resonance
