# Resonance roadmap

GitHub currently ships Stages 1–7, through transcript reconciliation and context. Later reports record verified local development, remaining checks, and planned work. Later implementation files will be published with their stages. The project target is about 170 meaningful commits.

| Stage | Status | Evidence or next acceptance check |
| --- | --- | --- |
| [1. Foundation and architecture](docs/stages/01-foundation.md) | Published and locally validated | Five CTest cases in Debug and Release, plus an installed CLI smoke test. |
| [2. Offline baseline inference](docs/stages/02-baseline-inference.md) | Published and verified | Seven baseline tests passed with network access denied. Six CPU trials measured tiny.en and base.en. |
| [3. Capture and buffering](docs/stages/03-audio-capture.md) | Published and verified | Physical mic and real-time WAV replay delivered audio with zero drops. The concurrent ring stress test accounted for all 100,000 frames. |
| [4. Digital signal processing](docs/stages/04-dsp.md) | Published and verified | Three resampling rates and both Mel layouts passed numerical checks. Real Whisper models transcribed custom features offline. |
| [5. Voice activity detection](docs/stages/05-voice-activity-detection.md) | Published and verified | Energy and Silero tested on clean speech, digital silence, white noise, and speech in noise. |
| [6. Streaming inference](docs/stages/06-streaming-inference.md) | Published and verified | Paced Whisper replay passed with both VADs. Exact pre-roll, end-of-stream flush, and overload recovery passed. Spoken microphone accuracy remains pending. |
| [7. Transcript reconciliation](docs/stages/07-transcript-reconciliation.md) | Published and verified | Stable-prefix agreement, overlap trimming, bounded prompts, and real Whisper replay with intentional repeats. |
| [8. Concurrency and optimization](docs/stages/08-systems-optimization.md) | Local optimization measured | Backlog query improved. Local sanitizer runtimes failed at startup. |
| [9. Acceleration and quantization](docs/stages/09-hardware-acceleration.md) | Local smoke tests verified | CPU, Metal, and Q5_1 measured on one clip. Corpus comparison pending. |
| [10. Adaptive scheduling](docs/stages/10-adaptive-scheduling.md) | Local work in progress | Adaptive policy and tests drafted. Build and replay comparison pending. |
| [11. Observability](docs/stages/11-observability.md) | Local groundwork | CLI summary measurements available. Full telemetry and export planned. |
| [12. Benchmark suite](docs/stages/12-benchmarking.md) | Local groundwork | LibriSpeech subset prepared. Corpus scoring and charts planned. |
| [13. Native macOS application](docs/stages/13-macos-application.md) | Planned | SwiftUI application with C++ engine integration. |
| [14. Reliability and release](docs/stages/14-reliability-and-release.md) | Planned | Release qualification, stress and device tests, and local packaging. |
| [15. Showcase](docs/stages/15-project-showcase.md) | Planned | Recruiter demo and portfolio material backed by measured results. |
