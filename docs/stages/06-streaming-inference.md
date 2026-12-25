# Stage 6 · Streaming transcription

> This report includes local development evidence. See the [roadmap](../../ROADMAP.md) for the published milestone.

## Objective and design

Run Whisper on overlapping windows while capture advances. Keep acquisition on its producer thread and model processing on one worker with exclusive context ownership. The stream orchestrator (`core/stream.cpp`) applies the preprocessor, VAD, pre-roll, fixed inference policy, and decoder in that worker. It keeps an eight-second in-memory utterance and a bounded queue of native capture blocks. Input gaps flush the old timeline before starting a new one. End of replay drains capture and residual samples, then flushes the final transcript. The public C++ API accepts cooperative cancellation.

`replay` and macOS `live` emit incremental events. Each carries a monotonic revision and model segment times mapped to the original audio. JSON Lines supports analysis. At this stage, partials revise the whole visible hypothesis and endpoints commit the final segment. Inference calls cost up to one bounded window each. Memory is fixed by the ring, window, frame scratch space, and model state.

## Tests and measured results

Ten CTest cases passed. The streaming case uses paced input and a deterministic scripted backend to verify early partials, bounded windows, cancellation, and an end-of-stream final. The table uses the real tiny.en CPU backend and the same 11-second JFK speech file paced at wall-clock speed. Each configuration ran once.

| Fixed dispatch interval | First partial | Last endpoint to final | Inference calls | Total inference time | Dropped source frames |
| --- | ---: | ---: | ---: | ---: | ---: |
| 700 ms | 828 ms | 201 ms | 17 | 3.61 s | 0 |
| 1200 ms | 1324 ms | 236 ms | 10 | 2.06 s | 0 |

Both final transcript texts matched after punctuation and case normalization. The 700 ms run peaked at 4480 queued input frames and the 1200 ms run at 3200. 700 ms event log (`benchmarks/results/replay-fixed-700.jsonl`) and 1200 ms event log (`benchmarks/results/replay-fixed-1200.jsonl`).

## Reproduction and limitations

```sh
./build/baseline/resonance replay build/fixtures/jfk.wav --interval-ms 700 --json
./build/baseline/resonance live --seconds 30
```

Replay exercises the same processing path as live capture and provides timed input without an interactive mic. Physical microphone confirmation remains pending. Stage 7 adds committed context and overlap handling for revising hypotheses.
