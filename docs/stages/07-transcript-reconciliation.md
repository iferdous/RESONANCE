# Stage 7 · Transcript reconciliation and context

**Status — Verified with deterministic decoder tests, scripted streaming, and real Whisper replay. Corpus-scale accuracy remains pending.**

## Local agreement and overlap

The default consensus decoder compares the pending segment prefix across consecutive hypotheses. A segment can finalize early when normalized words agree, both absolute timestamps are within 320 ms, the intervals overlap, and at least 640 ms of later transcript remains. The first disagreement leaves the rest of the hypothesis revisable. An endpoint finalizes the eligible tail and an empty endpoint clears a visible partial. Final events append immutable segments. Partial events replace the current hypothesis. [Consensus decoder](../../core/reconcile.cpp)

Candidates covered by finalized audio are discarded. A segment that straddles the committed boundary can lose its longest normalized prefix matching a suffix of committed words from the overlapping interval. Its start is clipped to the boundary. A later repetition at a disjoint time is preserved. Results are ordered by the end of their audio range so an endpoint can re-decode a wider window, even when it ends at the same sample as the preceding partial. Older results and duplicate endpoints leave the published transcript alone.

The decoder uses model segment timestamps. It clips them to the source window and the committed boundary, and preserves the unmatched text of a straddling segment when its words cannot be aligned. Changes in segment boundaries can delay agreement until an endpoint. The implementation has no word-level timestamps and cannot verify the exact timing of trimmed words.

## Prompt carryover

The streaming worker passes a prompt from up to 24 committed words and 240 bytes of history. A word is eligible when its entire source segment ends at or before the next window begins. The prompt preserves original spelling and punctuation. A capture gap clears the prompt and tentative history while preserving transcript revisions. Ordinary silence between utterances retains context. The endpoint decoder remains available for comparison through `--decoder endpoint`. [Streaming integration](../../core/stream.cpp)

With T text bytes across the current and previous hypotheses and S straddling segments, local agreement and history bookkeeping take O(T) time. Each suffix search checks at most O(K²) word comparisons for K ≤ 24, with spelling comparison bounded by the history byte limit. The decoder retains one previous hypothesis and bounded committed history between updates. Each update also holds its candidates and emitted events.

## Verification

- Decoder tests cover overlapping windows, revised tails, stable prefixes, timestamp clipping, short endpoints, intentional repeated words after a pause, stale results, and context limits. [Decoder tests](../../tests/reconcile_test.cpp)
- Scripted streaming checks the exact prompt passed to inference and confirms that a capture gap clears it. [Pipeline tests](../../tests/stream_test.cpp)
- Real Whisper replay uses a 1.4-second partial window and two copies of the same spoken phrase separated by silence. It checks one finalized occurrence per utterance, monotonic revisions and segment timestamps, context use, and zero frame drops. [Model-backed test](../../tests/stream_replay.py)
- On macOS, all 16 tests passed in both Debug and Release, and all 26 baseline tests passed with network access denied. [CI workflow](../../.github/workflows/ci.yml)

## Decoder comparison

Both policies used the same 11-second bundled speech fixture, tiny.en, four CPU threads, energy VAD, a 700 ms dispatch interval, and a three-second partial window. Three fresh-process trials ran per decoder in alternating order on Apple Silicon. [Raw results](../../benchmarks/results/stage-07/decoder-comparison.json)

Word error rate counts edits against the normalized reference. The excess reference-word rate counts surplus occurrences of words present in the reference, including repeats, relative to reference length. Partial revision rate counts updates that change or retract earlier visible words, excluding finals and simple extensions. Segment finalization delay uses each segment's audio end and the time the decoder produces the final.

| Median across three trials | Endpoint | Consensus |
| --- | ---: | ---: |
| Final word error rate | 0% | 0% |
| Excess reference-word rate | 0% | 0% |
| Partial revision rate | 61.5% | 61.5% |
| Prompted inference calls | 0 | 5 |
| Mean segment finalization delay | 202 ms | 219 ms |
| Total reconciliation time per replay | 0.012 ms | 0.022 ms |

All six replays produced the same normalized final text and had zero dropped frames. This fixture produced no early finals. The early-final path was verified on deterministic multi-segment hypotheses with known overlap and timing.

## Reproduce

```sh
ctest --preset baseline -R 'transcript_reconciliation|stream_pipeline|stream_replay_consensus'
fixture=build/baseline/_deps/whisper_cpp-src/samples/jfk.wav
./build/baseline/resonance replay "$fixture" --decoder consensus --window-ms 3000 --json
python3 benchmarks/streaming.py "$fixture" --intervals 700 --window-ms 3000 \
  --decoders endpoint consensus --runs 3 --reference \
  'And so my fellow Americans ask not what your country can do for you ask what you can do for your country'
```

Stage 8 profiles the streaming pipeline and validates the behavior under sustained load.
