#include "resonance/reconcile.hpp"

#include <algorithm>
#include <cctype>
#include <ranges>

namespace resonance {
namespace {

using namespace std::chrono_literals;
constexpr auto timestamp_slack = 320ms;
constexpr auto min_right_context = 640ms;
constexpr std::size_t max_context_words = 24;
constexpr std::size_t max_context_bytes = 240;

std::chrono::milliseconds audio_time(AudioFrame frame) {
    static_assert(model_sample_rate % 1'000 == 0);
    return std::chrono::milliseconds(frame / (model_sample_rate / 1'000));
}

struct Word {
    std::size_t start;
    std::size_t length;
    std::string normalized;
};

std::vector<Word> tokenize(std::string_view text) {
    constexpr std::string_view whitespace = " \t\n\r\f\v";
    std::vector<Word> words;
    for (auto start = text.find_first_not_of(whitespace); start != std::string_view::npos;) {
        auto end = text.find_first_of(whitespace, start);
        if (end == std::string_view::npos) {
            end = text.size();
        }
        Word word{start, end - start, {}};
        for (const auto character : text.substr(start, word.length)) {
            const auto byte = static_cast<unsigned char>(character);
            if (byte >= 128 || std::isalnum(byte)) {
                word.normalized.push_back(byte >= 128 ? character : static_cast<char>(std::tolower(byte)));
            }
        }
        if (!word.normalized.empty()) {
            words.push_back(std::move(word));
        }
        start = text.find_first_not_of(whitespace, end);
    }
    return words;
}

bool agrees(const TranscriptSegment& current, const TranscriptSegment& prior) {
    if (current.start >= prior.end || prior.start >= current.end ||
        std::chrono::abs(current.start - prior.start) > timestamp_slack ||
        std::chrono::abs(current.end - prior.end) > timestamp_slack) {
        return false;
    }
    const auto left = tokenize(current.text);
    const auto right = tokenize(prior.text);
    return !left.empty() && std::ranges::equal(left, right, {}, &Word::normalized, &Word::normalized);
}

} // namespace

std::vector<TranscriptEvent> ConsensusDecoder::update(
    TranscriptWindow window, std::span<const TranscriptSegment> hypothesis) {
    // An endpoint may re-decode a wider range or refine a partial at the same audio end.
    if (window.end <= window.start || (latest_ && (window.end < latest_->end ||
        (window.end == latest_->end && (!window.endpoint || latest_->endpoint))))) {
        return {};
    }
    latest_ = window;
    auto partial = uncommitted(window, hypothesis);
    std::size_t stable = 0;
    if (window.endpoint) {
        stable = partial.size();
    } else {
        while (stable + 1 < partial.size() && stable < previous_.size() &&
               partial.back().end - partial[stable].end >= min_right_context &&
               agrees(partial[stable], previous_[stable])) {
            ++stable;
        }
    }

    std::vector<TranscriptEvent> events;
    if (stable) {
        std::vector<TranscriptSegment> final;
        final.reserve(stable);
        for (std::size_t i = 0; i < stable; ++i) {
            remember(partial[i]);
            final.push_back(std::move(partial[i]));
        }
        events.push_back({TranscriptEvent::Kind::final, ++revision_, std::move(final)});
        partial.erase(partial.begin(), partial.begin() + static_cast<std::ptrdiff_t>(stable));
    }
    if (!partial.empty() || (events.empty() && !previous_.empty())) {
        events.push_back({TranscriptEvent::Kind::partial, ++revision_, partial});
    }
    previous_ = std::move(partial);
    return events;
}

std::vector<TranscriptSegment> ConsensusDecoder::uncommitted(
    TranscriptWindow window, std::span<const TranscriptSegment> hypothesis) const {
    const auto start = audio_time(window.start);
    const auto duration = audio_time(window.end - window.start);
    auto next = committed_end_;
    std::vector<TranscriptSegment> partial;
    partial.reserve(hypothesis.size());
    for (const auto& candidate : hypothesis) {
        TranscriptSegment segment{start + std::clamp(candidate.start, 0ms, duration),
                                  start + std::clamp(candidate.end, 0ms, duration), candidate.text};
        if (segment.end <= std::max(next, segment.start) ||
            segment.text.find_first_not_of(" \t\n\r\f\v") == std::string::npos) {
            continue;
        }
        if (segment.start < committed_end_ && !trim_overlap(segment)) {
            continue;
        }
        segment.start = std::max(segment.start, next);
        next = segment.end;
        partial.push_back(std::move(segment));
    }
    return partial;
}

bool ConsensusDecoder::trim_overlap(TranscriptSegment& segment) const {
    const auto words = tokenize(segment.text);
    const auto overlap = std::ranges::count_if(committed_words_, [&](const auto& word) {
        return word.segment_end > segment.start;
    });
    for (auto size = std::min(words.size(), static_cast<std::size_t>(overlap)); size > 0; --size) {
        const auto suffix = committed_words_.end() - static_cast<std::ptrdiff_t>(size);
        if (std::ranges::equal(std::ranges::subrange(suffix, committed_words_.end()),
                               std::span(words).first(size), {}, &CommittedWord::normalized, &Word::normalized)) {
            if (size == words.size()) {
                return false;
            }
            segment.text.erase(0, words[size].start);
            break;
        }
    }
    return true;
}

void ConsensusDecoder::remember(const TranscriptSegment& segment) {
    committed_end_ = segment.end;
    for (auto& word : tokenize(segment.text)) {
        const auto bytes = word.length + 1;
        if (bytes > max_context_bytes) {
            committed_words_.clear();
            history_bytes_ = 0;
            continue;
        }
        while (committed_words_.size() == max_context_words || history_bytes_ + bytes > max_context_bytes) {
            history_bytes_ -= committed_words_.front().spelling.size() + 1;
            committed_words_.pop_front();
        }
        committed_words_.push_back({segment.text.substr(word.start, word.length),
                                    std::move(word.normalized), segment.end});
        history_bytes_ += bytes;
    }
}

std::string ConsensusDecoder::context_for(AudioFrame window_start) const {
    const auto start = audio_time(window_start);
    std::string prompt;
    for (const auto& word : committed_words_) {
        if (word.segment_end > start) {
            break;
        }
        prompt += ' ';
        prompt += word.spelling;
    }
    return prompt;
}

void ConsensusDecoder::discontinuity() noexcept {
    previous_.clear();
    committed_words_.clear();
    history_bytes_ = 0;
}

void ConsensusDecoder::reset() noexcept {
    discontinuity();
    committed_end_ = {};
    latest_.reset();
    revision_ = 0;
}

} // namespace resonance
