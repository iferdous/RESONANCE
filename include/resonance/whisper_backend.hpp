#pragma once

#include "resonance/pipeline.hpp"
#include "resonance/runtime.hpp"

#include <memory>

namespace resonance {

class WhisperBackend final : public InferenceBackend {
public:
    explicit WhisperBackend(const TranscriptionConfig& config);
    ~WhisperBackend() override;

    [[nodiscard]] std::vector<TranscriptSegment> transcribe(
        std::span<const float> mono, std::string_view prompt = {},
        const std::atomic_bool* cancellation = nullptr) override;
    [[nodiscard]] std::string model_type() const;
    [[nodiscard]] int weight_format() const;
    [[nodiscard]] const char* version() const noexcept;

private:
    struct Context;
    std::unique_ptr<Context> context_;
    int threads_;
};

} // namespace resonance
