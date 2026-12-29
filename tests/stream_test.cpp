#include "resonance/audio_sources.hpp"
#include "resonance/reconcile.hpp"
#include "resonance/runtime.hpp"
#include "resonance/stream.hpp"
#include "resonance/vad.hpp"

#include <algorithm>
#include <iostream>

namespace {
using namespace resonance;
using namespace std::chrono_literals;
using State = SpeechDecision::State;
constexpr auto frame = vad_frame_size;

void require(bool condition, const char* message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

class RecordingBackend final : public InferenceBackend {
public:
    std::vector<TranscriptSegment> transcribe(
        std::span<const float> mono, std::string_view prompt, const std::atomic_bool* cancellation) override {
        windows.emplace_back(mono.begin(), mono.end());
        prompts.emplace_back(prompt);
        if (cancel) {
            require(cancel == cancellation, "cancellation token did not reach inference");
            cancel->store(true);
            throw Error(ErrorCode::cancelled, "test cancelled inference");
        }
        return {{0ms, 1ms * (mono.size() * 1'000 / model_sample_rate), "fixture"}};
    }

    std::atomic_bool* cancel{};
    std::vector<std::vector<float>> windows;
    std::vector<std::string> prompts;
};

class BurstSource final : public AudioSource {
public:
    BurstSource(std::size_t block_size, std::size_t blocks, float level)
        : block(block_size, level), blocks_(blocks) {}

    AudioFormat format() const override { return {model_sample_rate, 1}; }

    void start(AudioSink& sink) override {
        sink_ = &sink;
        for (std::size_t i = 0; i < blocks_; ++i) {
            push(i);
        }
    }

    void stop() noexcept override { sink_ = nullptr; }

    void push(std::size_t index) {
        const auto position = index * block.size();
        sink_->push({block, position, origin_ + 1ms * (position * 1'000 / model_sample_rate)});
    }

    std::vector<float> block;

private:
    std::size_t blocks_;
    AudioSink* sink_{};
    Clock::time_point origin_{Clock::now()};
};

void paced_preroll_and_flush() {
    std::vector<float> samples;
    for (std::size_t i = 0; i < 36; ++i) {
        const bool voiced = (i >= 10 && i < 20) || i >= 30;
        samples.insert(samples.end(), frame, voiced ? 0.08F : 0.00007F * static_cast<float>(i + 1));
    }
    samples.insert(samples.end(), 137, 0.03F);
    WavReplaySource source({{model_sample_rate, 1}, samples}, 320);
    EnergyVad vad({3, 4});
    FixedScheduler scheduler(4 * frame, 4 * frame, 8 * frame);
    WindowDecoder decoder;
    RecordingBackend backend;
    std::vector<SpeechDecision> speech;
    std::vector<TranscriptSegment> finals;
    std::vector<std::size_t> final_calls;
    std::uint64_t revision = 0;
    StreamHooks hooks;
    hooks.done = [&] { return source.finished(); };
    hooks.speech = [&](SpeechDecision decision) { speech.push_back(decision); };
    hooks.transcript = [&](const TranscriptEvent& event) {
        require(event.revision == ++revision, "transcript revisions must be monotonic");
        if (revision == 1) {
            require(event.kind == TranscriptEvent::Kind::partial && speech.size() == 1 &&
                    speech[0].state == State::speech_started, "expected a partial during active speech");
        }
        if (event.kind == TranscriptEvent::Kind::final) {
            require(event.segments.size() == 1, "expected a single scripted final segment");
            finals.push_back(event.segments[0]);
            final_calls.push_back(backend.windows.size() - 1);
        }
    };
    const auto stats = run_stream(source, 320, vad, backend, scheduler, decoder, hooks);
    const auto input = std::span(samples);
    require(speech.size() == 3 && speech[0].frame == 10 * frame &&
            speech[1].state == State::speech_ended && speech[1].frame == 24 * frame &&
            speech[2].state == State::speech_started && speech[2].frame == 30 * frame,
            "speech transitions disagree with attack and release timing");
    require(stats.dropped_source_frames == 0 && stats.partial_events >= 2 && stats.first_partial_ms &&
            stats.last_finalization_ms && finals.size() == 2, "expected partial and final events on paced replay");
    require(std::ranges::equal(backend.windows.front(), input.subspan(5 * frame, 8 * frame)),
            "first inference did not preserve the seven pre-roll frames in order");
    require(std::ranges::equal(backend.windows[final_calls[0]], input.subspan(5 * frame, 19 * frame)) &&
            std::ranges::equal(backend.windows[final_calls[1]], input.subspan(25 * frame)),
            "endpoint or EOS lost samples, duplicated audio, or kept stale pre-roll");
    require(finals[0].start == 160ms && finals[0].end == 768ms &&
            finals[1].start == 800ms && finals[1].end == 1160ms,
            "final segment timestamps must map to the source clock");
}

void idle_and_bounded_windows() {
    const auto block = 8 * frame;
    BurstSource silence(block, 40, 0.0F);
    BurstSource speech(block, 40, 0.1F);
    EnergyVad vad;
    FixedScheduler scheduler(4 * frame, 4 * frame, 8 * frame);
    WindowDecoder decoder;
    RecordingBackend backend;
    StreamHooks hooks;
    hooks.done = [] { return true; };
    auto stats = run_stream(silence, block, vad, backend, scheduler, decoder, hooks);
    require(stats.inference_calls == 0 && backend.windows.empty(), "silence dispatched inference");

    std::vector<std::chrono::milliseconds> starts;
    hooks.transcript = [&](const TranscriptEvent& event) {
        const auto count = backend.windows.back().size();
        if (event.kind == TranscriptEvent::Kind::final) {
            require(count <= stream_max_window_frames, "final exceeded the retained audio bound");
            starts.push_back(event.segments[0].start);
        } else {
            require(count <= block, "partial exceeded the configured sliding window");
        }
    };
    stats = run_stream(speech, block, vad, backend, scheduler, decoder, hooks);
    require(stats.final_events == 2 && starts == std::vector{0ms, 8000ms},
            "long speech did not split into contiguous final windows");
}

void overload_breaks_the_timeline() {
    BurstSource source(frame, stream_queue_blocks + 2, 0.1F);
    EnergyVad vad({1, 4});
    FixedScheduler scheduler;
    ConsensusDecoder decoder;
    RecordingBackend backend;
    StreamHooks hooks;
    bool resumed = false;
    std::size_t gaps = 0;
    std::vector<TranscriptSegment> finals;
    hooks.done = [&] { return resumed; };
    hooks.levels = [&](float, float) {
        if (!resumed) {
            std::ranges::fill(source.block, 0.2F);
            source.push(stream_queue_blocks + 2);
            resumed = true;
        }
    };
    hooks.gap = [&](AudioFrame start, AudioFrame end) {
        require(start == stream_queue_blocks * frame && end == (stream_queue_blocks + 2) * frame &&
                finals.size() == 1, "the old timeline must finalize before reporting its gap");
        ++gaps;
    };
    hooks.transcript = [&](const TranscriptEvent& event) {
        if (event.kind == TranscriptEvent::Kind::final) {
            finals.push_back(event.segments[0]);
        }
    };
    const auto stats = run_stream(source, frame, vad, backend, scheduler, decoder, hooks);
    require(stats.dropped_source_frames == 2 * frame &&
            stats.max_queued_source_frames <= stream_queue_blocks * frame && gaps == 1,
            "overload must retain the queue bound and account for every dropped frame");
    require(finals.size() == 2 && finals[0].end == 2048ms && finals[1].start == 2112ms &&
            backend.windows.back() == std::vector<float>(frame, 0.2F) && backend.prompts.back().empty(),
            "inference carried audio or context across a source gap");
}

void stream_carries_only_finalized_context() {
    std::vector<float> samples(20 * frame, 0.08F);
    samples.insert(samples.end(), 14 * frame, 0.0F);
    samples.insert(samples.end(), 12 * frame, 0.08F);
    WavReplaySource source({{model_sample_rate, 1}, std::move(samples)}, 320);
    EnergyVad vad({3, 4});
    FixedScheduler scheduler(4 * frame, 4 * frame, 8 * frame);
    ConsensusDecoder decoder;
    RecordingBackend backend;
    StreamHooks hooks;
    hooks.done = [&] { return source.finished(); };
    std::size_t first_endpoint_call = 0;
    hooks.transcript = [&](const TranscriptEvent& event) {
        if (!first_endpoint_call && event.kind == TranscriptEvent::Kind::final) {
            first_endpoint_call = backend.prompts.size();
        }
    };
    const auto stats = run_stream(source, 320, vad, backend, scheduler, decoder, hooks);
    require(stats.final_events == 2 && first_endpoint_call > 1 && first_endpoint_call < backend.prompts.size(),
            "rolling partials prevented an endpoint from finalizing its wider audio range");
    require(stats.prompted_inference_calls == backend.prompts.size() - first_endpoint_call &&
            stats.early_final_events == 0 && stats.mean_segment_finalization_ms.has_value(),
            "stream statistics did not account for actual final and prompted calls");
    const auto prompts = std::span(backend.prompts);
    require(std::ranges::all_of(prompts.first(first_endpoint_call), &std::string::empty) &&
            std::ranges::all_of(prompts.subspan(first_endpoint_call), [](const auto& prompt) {
                return prompt == " fixture";
            }), "the inference backend did not receive only previous committed text");
}

void cancellation_discards_pending_audio() {
    BurstSource source(frame, 10, 0.08F);
    EnergyVad vad({1, 4});
    FixedScheduler scheduler(2 * frame, 2 * frame);
    WindowDecoder decoder;
    RecordingBackend backend;
    std::atomic_bool cancelled{false};
    backend.cancel = &cancelled;
    StreamHooks hooks;
    hooks.done = [] { return true; };
    hooks.cancellation = &cancelled;
    hooks.transcript = [](const TranscriptEvent&) { require(false, "cancelled inference emitted a transcript"); };
    const auto stats = run_stream(source, frame, vad, backend, scheduler, decoder, hooks);
    require(stats.cancelled && stats.inference_calls == 0 && backend.windows.size() == 1,
            "cancellation did not interrupt draining and prevent final inference");
}
} // namespace

int main() {
    try {
        paced_preroll_and_flush();
        idle_and_bounded_windows();
        overload_breaks_the_timeline();
        stream_carries_only_finalized_context();
        cancellation_discards_pending_audio();
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
