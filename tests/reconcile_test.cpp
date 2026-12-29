#include "resonance/reconcile.hpp"

#include <array>
#include <iostream>
#include <stdexcept>

namespace {
using namespace resonance;
using namespace std::chrono_literals;
using Kind = TranscriptEvent::Kind;

void require(bool condition, const char* message) {
    if (!condition) {
        throw std::runtime_error(message);
    }
}

AudioFrame frames(std::chrono::milliseconds time) {
    return static_cast<AudioFrame>(time.count()) * (model_sample_rate / 1'000);
}

TranscriptWindow window(std::chrono::milliseconds start, std::chrono::milliseconds end, bool endpoint = false) {
    return {frames(start), frames(end), endpoint};
}

void stable_prefix_and_wider_endpoint() {
    ConsensusDecoder decoder;
    const std::array first{TranscriptSegment{100ms, 900ms, "We can."},
                           TranscriptSegment{900ms, 2100ms, "move east"}};
    const auto partial = decoder.update(window(0ms, 2400ms), first);
    require(partial.size() == 1 && partial[0].kind == Kind::partial &&
            partial[0].revision == 1 && partial[0].segments.size() == 2,
            "first hypothesis must remain revisable");
    require(decoder.context_for(frames(2400ms)).empty(), "partial text leaked into the prompt");

    const std::array revised{TranscriptSegment{56ms, 886ms, "we can"},
                             TranscriptSegment{896ms, 2200ms, "move west"}};
    const auto agreed = decoder.update(window(64ms, 2600ms), revised);
    require(agreed.size() == 2 && agreed[0].kind == Kind::final && agreed[1].kind == Kind::partial &&
            agreed[0].revision == 2 && agreed[1].revision == 3,
            "agreement must emit the final prefix before its revised partial");
    require(agreed[0].segments.size() == 1 && agreed[0].segments[0].text == "we can" &&
            agreed[0].segments[0].start == 120ms && agreed[0].segments[0].end == 950ms &&
            agreed[1].segments.size() == 1 && agreed[1].segments[0].text == "move west",
            "local timestamps did not align across overlapping windows");
    require(decoder.context_for(frames(949ms)).empty() && decoder.context_for(frames(950ms)) == " we can",
            "context must end before the new audio and exclude the revised partial");

    const std::array merged{TranscriptSegment{90ms, 2300ms, "We can move west."}};
    const auto end = decoder.update(window(0ms, 2600ms, true), merged);
    require(end.size() == 1 && end[0].kind == Kind::final && end[0].revision == 4 &&
            end[0].segments.size() == 1 && end[0].segments[0].start == 950ms &&
            end[0].segments[0].end == 2300ms && end[0].segments[0].text == "move west.",
            "wider endpoint at the same audio end was dropped or duplicated its committed prefix");
    require(decoder.update(window(1000ms, 2500ms), merged).empty() &&
            decoder.update(window(0ms, 2600ms, true), merged).empty(),
            "out-of-order and duplicate results must not publish revisions");
    require(decoder.context_for(frames(2400ms)) == " we can move west.", "final tail missing from context");
}

void agreement_requires_time_and_right_context() {
    ConsensusDecoder decoder;
    const std::array first{TranscriptSegment{100ms, 300ms, "Again"},
                           TranscriptSegment{310ms, 620ms, "fast"}};
    const auto preview = decoder.update(window(0ms, 640ms), first);
    const auto short_tail = decoder.update(window(0ms, 680ms), first);
    require(preview.size() == 1 && short_tail.size() == 1 && short_tail[0].kind == Kind::partial,
            "matching text with insufficient right context finalized early");

    const std::array different_time{TranscriptSegment{410ms, 580ms, "AGAIN"},
                                    TranscriptSegment{600ms, 1390ms, "fast"}};
    const auto displaced = decoder.update(window(0ms, 1400ms), different_time);
    require(displaced.size() == 1 && displaced[0].kind == Kind::partial,
            "matching words at a disjoint audio time were treated as a stable prefix");
    const auto stable = decoder.update(window(0ms, 1440ms), different_time);
    require(stable.size() == 2 && stable[0].kind == Kind::final && stable[0].segments[0].start == 410ms,
            "a timestamp-aligned prefix followed by newer speech did not finalize");
    const auto cleared = decoder.update(window(0ms, 1600ms, true), {});
    require(cleared.size() == 1 && cleared[0].kind == Kind::partial && cleared[0].segments.empty() &&
            decoder.context_for(frames(1600ms)) == " AGAIN",
            "an empty endpoint must retract the preview without retracting committed text");
}

void repeats_and_short_endpoints() {
    ConsensusDecoder decoder;
    const std::array committed{TranscriptSegment{0ms, 600ms, "turn left"},
                               TranscriptSegment{600ms, 1400ms, "look again"}};
    const auto first = decoder.update(window(0ms, 1400ms, true), committed);
    require(first.size() == 1 && first[0].segments.size() == 2, "initial endpoint failed");
    const std::array overlap{TranscriptSegment{0ms, 200ms, "old words"},
                             TranscriptSegment{300ms, 1600ms, "Look again, look again now"}};
    const auto next = decoder.update(window(500ms, 1800ms, true), overlap);
    require(next.size() == 1 && next[0].segments.size() == 1 && next[0].segments[0].start == 1400ms &&
            next[0].segments[0].end == 1800ms && next[0].segments[0].text == "look again now",
            "overlap trimming lost a legitimate repeat or emitted a covered segment");

    const std::array repeat{TranscriptSegment{-10ms, 120ms, "look again"},
                            TranscriptSegment{80ms, 50ms, "invalid interval"}};
    const auto later = decoder.update(window(8000ms, 8080ms, true), repeat);
    require(later.size() == 1 && later[0].segments.size() == 1 && later[0].segments[0].start == 8000ms &&
            later[0].segments[0].end == 8080ms && later[0].segments[0].text == "look again",
            "a short repeat after a long pause must survive with clipped audio timestamps");
}

void context_limits_and_resets() {
    ConsensusDecoder decoder;
    std::string phrase;
    for (int i = 0; i < 26; ++i) {
        phrase += " token" + std::to_string(i);
    }
    auto events = decoder.update(window(0ms, 1000ms, true), std::array{TranscriptSegment{0ms, 1000ms, phrase}});
    const auto prompt = decoder.context_for(frames(1000ms));
    require(events.size() == 1 && prompt.starts_with(" token2 ") && prompt.ends_with(" token25"),
            "prompt must keep only the last 24 words");

    const auto word = std::string(119, 'a');
    events = decoder.update(window(1000ms, 2000ms, true), std::array{TranscriptSegment{0ms, 990ms, word + " " + word}});
    require(events.size() == 1 && decoder.context_for(frames(2000ms)) == " " + word + " " + word,
            "prompt byte bound must preserve whole words");
    const auto oversized = std::string(240, 'b') + " Café.";
    events = decoder.update(window(2000ms, 3000ms, true), std::array{TranscriptSegment{0ms, 920ms, oversized}});
    require(events.size() == 1 && decoder.context_for(frames(3000ms)) == " Café.",
            "an oversized word broke the bounded context suffix");

    decoder.discontinuity();
    require(decoder.context_for(frames(3000ms)).empty(), "capture gap retained stale context");
    const std::array fresh{TranscriptSegment{0ms, 64ms, "Yes."}};
    events = decoder.update(window(4000ms, 4064ms, true), fresh);
    require(events.size() == 1 && events[0].revision == 4, "capture gap rolled back published revisions");
    decoder.reset();
    events = decoder.update(window(0ms, 64ms, true), fresh);
    require(events.size() == 1 && events[0].revision == 1, "new session retained the old timeline");
}
} // namespace

int main() {
    try {
        stable_prefix_and_wider_endpoint();
        agreement_requires_time_and_right_context();
        repeats_and_short_endpoints();
        context_limits_and_resets();
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
