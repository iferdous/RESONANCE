#pragma once

#include "resonance/pipeline.hpp"

#include <deque>

namespace resonance {

class ConsensusDecoder final : public StreamingDecoder {
public:
    [[nodiscard]] std::string context_for(AudioFrame window_start) const override;
    std::vector<TranscriptEvent> update(
        TranscriptWindow window, std::span<const TranscriptSegment> hypothesis) override;
    void discontinuity() noexcept override;
    void reset() noexcept override;

private:
    struct CommittedWord {
        std::string spelling;
        std::string normalized;
        std::chrono::milliseconds segment_end;
    };

    [[nodiscard]] std::vector<TranscriptSegment> uncommitted(
        TranscriptWindow window, std::span<const TranscriptSegment> hypothesis) const;
    bool trim_overlap(TranscriptSegment& segment) const;
    void remember(const TranscriptSegment& segment);

    std::vector<TranscriptSegment> previous_;
    std::deque<CommittedWord> committed_words_;
    std::size_t history_bytes_{};
    std::chrono::milliseconds committed_end_{};
    std::optional<TranscriptWindow> latest_;
    std::uint64_t revision_{};
};

} // namespace resonance
