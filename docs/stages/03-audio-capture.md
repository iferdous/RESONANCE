# Stage 3 · Audio capture and buffering

**Status — Published. Physical microphone capture, paced WAV replay, and bounded buffering verified on Apple Silicon.**

## Implementation

- The default macOS input feeds mono floating-point PCM into four preallocated, approximately 20 ms Audio Queue buffers. The callback anchors the monotonic timeline using Core Audio host time when available and advances it by frame position. It copies audio into the consumer queue and returns the system buffer. Microphone access uses the CLI's usage description, and the diagnostic outputs frame counts and levels. [Microphone source](../../core/microphone_macos.cpp) · [Audio Queue API](https://developer.apple.com/documentation/audiotoolbox/audioqueuenewinput(_:_:_:_:_:_:_:)) · [Microphone usage description](https://developer.apple.com/documentation/bundleresources/information-property-list/nsmicrophoneusagedescription)
- The single-producer, single-consumer buffer hands off fixed-capacity slots with acquire and release atomics. When full it drops the incoming block, counts the dropped frames, and keeps later source positions intact. Copy cost is linear in the accepted block. Storage is proportional to block capacity times frames per block times channels. [Audio buffer and replay source](../../core/audio_sources.cpp)
- WAV replay waits until the end time of each block, anchored to one monotonic origin. It preserves the final short block and allows stop to wake an in-progress wait. The diagnostic consumes live and replayed audio through the same queue. [Capture diagnostics](../../cli/capture.cpp)

## Verified results

| Check | Result |
| --- | --- |
| Physical microphone, five seconds requested | 219,574 mono frames at 44.1 kHz. Nonzero peak, monotonic timestamps, zero drops and discontinuities. |
| Paced 11-second WAV | All 176,000 frames at 16 kHz in 11.009 seconds. Peak matched the fixture, with zero drops and discontinuities. |
| Concurrent buffer stress | 100,000 produced, 94,497 consumed, 5,503 deliberately dropped. The test verified ordering, sample values and frame accounting. |

Ten CTest cases passed in both Debug and Release on macOS. The baseline preset passed eleven, including offline transcription. The tests cover wraparound, full and empty reads, oversized blocks, interleaved stereo data, short final blocks, and repeated replay start and stop. The physical microphone run used the default input. Permission denial and device switching still need separate validation. [Raw aggregate measurements](../../benchmarks/results/stage-03/audio-sources-smoke.json)

## Reproduce

Use the [manual test guide](../manual-testing.md) to exercise the default microphone, real-time replay and overflow tests. Stage 4 will convert native PCM to model-rate mono and compute Log-Mel features.
