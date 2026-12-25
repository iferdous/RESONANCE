#include "resonance/whisper_backend.hpp"

#include <whisper.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <limits>
#include <mutex>

namespace resonance {
namespace {

bool cancelled(const std::atomic_bool* flag) noexcept {
    return flag && flag->load(std::memory_order_relaxed);
}

bool abort_inference(void* flag) {
    return cancelled(static_cast<const std::atomic_bool*>(flag));
}

void initialize_logging() {
    static std::once_flag initialized;
    std::call_once(initialized, [] {
        whisper_log_set([](ggml_log_level level, const char* text, void*) {
            if (level >= GGML_LOG_LEVEL_WARN) {
                std::fputs(text, stderr);
            }
        }, nullptr);
    });
}

} // namespace

struct WhisperBackend::Context {
    explicit Context(whisper_context* handle) : value(handle) {}
    ~Context() { whisper_free(value); }
    whisper_context* value;
};

WhisperBackend::WhisperBackend(const TranscriptionConfig& config)
    : threads_(static_cast<int>(config.threads)) {
    config.validate();
    initialize_logging();
    auto params = whisper_context_default_params();
    params.use_gpu = false;
    params.flash_attn = false;
    const auto model_path = config.model_path.string();
    auto handle = std::unique_ptr<whisper_context, decltype(&whisper_free)>(
        whisper_init_from_file_with_params(model_path.c_str(), params), whisper_free);
    if (!handle) {
        throw Error(ErrorCode::model, "could not load the Whisper model");
    }
    context_ = std::make_unique<Context>(handle.get());
    handle.release();
}

WhisperBackend::~WhisperBackend() = default;

std::vector<TranscriptSegment> WhisperBackend::transcribe(
    std::span<const float> mono, std::string_view prompt, const std::atomic_bool* cancellation) {
    static_assert(WHISPER_SAMPLE_RATE == model_sample_rate);
    if (mono.empty() || mono.size() > std::size_t{std::numeric_limits<int>::max()}) {
        throw Error(ErrorCode::audio, "audio sample count is outside the supported range");
    }
    if (cancelled(cancellation)) {
        throw Error(ErrorCode::cancelled, "inference cancelled");
    }

    auto params = whisper_full_default_params(WHISPER_SAMPLING_GREEDY);
    const std::string prompt_text(prompt);
    params.n_threads = threads_;
    params.language = "en";
    params.no_context = true;
    params.print_progress = false;
    params.print_realtime = false;
    params.print_timestamps = false;
    params.print_special = false;
    params.temperature_inc = 0.0F;
    params.initial_prompt = prompt_text.empty() ? nullptr : prompt_text.c_str();
    params.abort_callback = abort_inference;
    params.abort_callback_user_data = const_cast<std::atomic_bool*>(cancellation);
    const int status = whisper_full(context_->value, params, mono.data(), static_cast<int>(mono.size()));
    if (cancelled(cancellation)) {
        throw Error(ErrorCode::cancelled, "inference cancelled");
    }
    if (status != 0) {
        throw Error(ErrorCode::inference, "Whisper decoding failed");
    }

    const auto duration_ms = static_cast<std::int64_t>(mono.size() * 1'000ULL / model_sample_rate);
    std::vector<TranscriptSegment> segments;
    const int count = whisper_full_n_segments(context_->value);
    for (int i = 0; i < count; ++i) {
        const auto start = std::clamp(whisper_full_get_segment_t0(context_->value, i) * 10,
                                      std::int64_t{0}, duration_ms);
        const auto end = std::clamp(whisper_full_get_segment_t1(context_->value, i) * 10,
                                    start, duration_ms);
        std::string_view text = whisper_full_get_segment_text(context_->value, i);
        const auto first = text.find_first_not_of(" \t\r\n");
        if (first != std::string_view::npos) {
            text = text.substr(first, text.find_last_not_of(" \t\r\n") - first + 1);
            segments.push_back({std::chrono::milliseconds(start), std::chrono::milliseconds(end),
                                std::string(text)});
        }
    }
    return segments;
}

std::string WhisperBackend::model_type() const {
    return whisper_model_type_readable(context_->value);
}

int WhisperBackend::weight_format() const {
    return whisper_model_ftype(context_->value);
}

const char* WhisperBackend::version() const noexcept {
    return whisper_version();
}

} // namespace resonance
