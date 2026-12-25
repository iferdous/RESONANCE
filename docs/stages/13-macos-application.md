# Stage 13 · Native macOS application

> This report includes local development evidence. See the [roadmap](../../ROADMAP.md) for the published milestone.

**Status — Application planned. CLI engine and paced replay available.**

## Objective

Expose the C++ engine in a native SwiftUI application that supports local microphone and file transcription and shows measured engine state.

## Planned implementation

Use a C-compatible bridge for model configuration, session lifecycle, cancellation, transcript events, and telemetry. Define ownership for every handle and callback payload. Keep inference and audio processing off the main actor. Use a session identifier to discard late UI updates after stop or restart.

| View | Functionality |
| --- | --- |
| Live transcription | Start and stop, microphone state, waveform, VAD indicator, elapsed time, replaceable partial text, finalized text, model selection, and export |
| Audio analysis | Engine waveform, Log-Mel spectrogram, speech regions, buffer occupancy, and inference windows |
| Performance | Active backend, scheduler mode, labeled latency and RTF values, recent decode timings, and available CPU and memory metrics |
| Benchmark lab | Compare recorded runs across scheduler, backend, model, and precision using Stage 12 results |
| Settings | Available models and backends, scheduler policy, VAD thresholds, window parameters, and supported input devices |
| File transcription | File picker and drag-and-drop, supported format validation, progress, cancellation, timestamped output, and supported TXT, JSON, or subtitle export |

Use native controls, system appearance, and keyboard and VoiceOver accessibility. Display permission denial with a route to System Settings. Visibly indicate microphone activity and retain audio only when explicitly requested.

## Verified dependencies and acceptance checks

The [offline CLI](02-baseline-inference.md) transcribes supported WAV files. [Paced replay](06-streaming-inference.md) drives real partial and final events through the engine. The microphone source compiled, but interactive device and permission checks remain pending. No SwiftUI launch, native engine bridge, or app workflow has been verified.

Acceptance requires a real microphone session, import and cancellation of a supported file, responsive UI while inference runs, accessible controls, and app values that match underlying engine measurements. Stage 14 tests lifecycle and packaging after these workflows exist.
