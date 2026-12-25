# Stage 7 · Transcript reconciliation and context

> This report includes local development evidence. See the [roadmap](../../ROADMAP.md) for the published milestone.

## Objective and implementation

The consensus decoder (`core/reconcile.cpp`) keeps one previous mutable hypothesis, a committed audio watermark, and up to 24 normalized context words. It confirms a stable prefix when adjacent windows agree on normalized text and start/end timestamps within 320 ms, and later predicted speech gives the prefix at least 640 ms of context. Endpoints commit pending eligible segments. Segments fully covered by the watermark are discarded. A straddling segment can lose a repeated prefix through suffix-prefix alignment. A similar phrase at a later, disjoint time is kept.

The decoder uses only segment-level timestamps supplied by the model. It provides the committed prompt back to the backend, with a 240-byte cap. It discards backward audio-window positions. The streaming worker dispatches requests serially, so equal-window updates arrive in invocation order.

## Complexity and trade-offs

For a hypothesis of T text bytes, tokenization and stable-prefix comparisons take O(T). Checking all overlap lengths takes O(K²) token comparisons per straddling segment, with K capped at 24. Space is one prior hypothesis plus the bounded prompt and committed words. Local agreement can still stabilize a consistently wrong prediction. On straddling rewrites, word-level alignment would require reliable word timing or a richer model output.

## Tests and measurements

Eleven CTest cases passed. The reconciliation case covers partial revisions, early confirmation, overlap deduplication, timestamp clipping, stale windows and repeated phrases at disjoint times. The real CPU consensus run (`benchmarks/results/replay-consensus.jsonl`) produced the same normalized final text as the endpoint-only run (`benchmarks/results/replay-fixed-700.jsonl`). At this scale, both had zero added duplicate words against the spoken reference. First partial was 818 ms and the last endpoint-to-final measurement was 222 ms. The fixture lacks difficult overlapping speech, so the measured comparison establishes integration behavior.

## Reproduction

```sh
ctest --preset baseline -R reconcile
./build/baseline/resonance replay build/fixtures/jfk.wav --decoder consensus --json
./build/baseline/resonance replay build/fixtures/jfk.wav --decoder endpoint --json
```
