# Engine architecture

The diagram describes the target data flow. Consult the [roadmap](../../ROADMAP.md) for implemented and validated stages.

```mermaid
flowchart LR
    Mic[macOS microphone] --> Ring[Bounded SPSC buffer]
    Paced[Paced file replay] --> Ring
    Ring --> Prep[Downmix and resample]
    Prep --> VAD[Speech segmentation]
    VAD --> Window[Inference windows]
    Window --> Features[Log-Mel features]
    Features --> Backend[Local inference backend]
    WAV[Offline WAV] --> Baseline[Direct offline inference]
    Baseline --> Backend
    Scheduler[Inference policy] --> Window
    VAD --> Scheduler
    Backend --> Decoder[Transcript reconciliation]
    Decoder --> Context[Bounded committed context]
    Context --> Backend
    Decoder --> Clients[CLI and SwiftUI]
    Baseline --> Clients
    Ring --> Metrics[Bounded telemetry]
    Backend --> Metrics
    Decoder --> Metrics
    Metrics --> Clients
```

## Ownership and time

The audio producer transfers short-lived sample views to a preallocated buffer. It has one consumer on a processing worker. Source frames are monotonically numbered, including gaps from dropped audio. The producer may reuse the input memory after `AudioSink::push` returns. The consumer's view uses storage supplied by that consumer. Stop quiesces the source before the sink is destroyed. Platform capture belongs behind `AudioSource`.

Audio positions are integer frame indices at a known sample rate. Model-input positions refer to 16 kHz mono frames. Frame origins and discontinuities must be carried across resampling. Relative transcript timestamps use milliseconds. Capture and latency measurements use a monotonic clock.

## Component contracts

| Interface | Responsibility |
| --- | --- |
| `AudioSource` | Supply native-format samples and their source position |
| `AudioBuffer` | Bound the producer-consumer handoff and count drops |
| `AudioPreprocessor` | Downmix and resample while retaining state across blocks |
| `VoiceActivityDetector` | Emit speech decisions from fixed-size model-rate frames |
| `FeatureExtractor` | Produce a model-specific band-major Log-Mel matrix |
| `InferenceBackend` | Decode one model-rate window with optional context and cancellation |
| `StreamingDecoder` | Convert window-local hypotheses into transcript events |
| `InferenceScheduler` | Choose when and how much recent audio to decode |
| `TranscriptEvent` | Carry a replaceable partial or an append-only final |
| `MetricsCollector` | Receive typed duration and count measurements |

The inference worker owns its model context. Cancellation is cooperative. Worker events can be forwarded over a C-compatible API to Swift. Keep UI updates on the main actor. Keep inference, logging, and allocation outside the microphone callback.

## Error and configuration boundaries

Configuration is validated before a transcription session starts. Recoverable command failures carry an error code and a message. The CLI sends diagnostics to stderr and reserves stdout for explicitly requested output. Runtime telemetry should exclude transcripts and microphone samples by default. The portable layer can be tested with deterministic files without initializing a capture device.
