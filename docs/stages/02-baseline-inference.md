# Stage 2 · Offline baseline inference

> This report includes local development evidence. See the [roadmap](../../ROADMAP.md) for the published milestone.

## Objective and problem

Establish a reference configuration for later experiments using the same weights and prepared input audio. Measure model initialization and decoding independently.

## Design and implementation

- CMake (`cmake/Whisper.cmake`) verifies the SHA-256 of the [whisper.cpp v1.9.6 release archive](https://github.com/ggml-org/whisper.cpp/releases/tag/v1.9.6). The dependency is scoped to the inference build. The baseline uses a static link and CPU execution with Apple Accelerate available on macOS.
- The installer (`scripts/install_model.py`) checks a versioned manifest (`models/manifest.json`) before installing tiny.en or base.en. It handles local downloads with `--from-file` and publishes a model atomically after validation.
- The WAV reader (`core/wav.cpp`) checks RIFF bounds, chunk padding, PCM metadata and data alignment. It converts little-endian samples to floats in linear time with a single decoded buffer. The baseline entry point requires 16 kHz mono.
- The inference adapter (`core/whisper_backend.cpp`) owns the model context, uses greedy English decoding with a fixed temperature and CUDA/Metal disabled, and returns bounded segment timestamps. The CLI (`cli/transcribe.cpp`) reports output as timestamped text or JSON and measures with a monotonic clock.

## Tests actually executed

Five CTest tests passed in the baseline Release build. The WAV test generated deterministic fixtures, including odd-size metadata, malformed encoding, and truncated, empty, and missing files. The real model produced timestamped speech on the bundled JFK speech sample in the network-restricted environment. A WAV used as a model was rejected with exit code 4. An empty recording was rejected with exit code 3.

## Benchmark method and results

The benchmark runner (`benchmarks/baseline.py`) invoked a fresh process three times on the 11-second [JFK speech clip included in whisper.cpp](https://github.com/ggml-org/whisper.cpp/tree/v1.9.6/samples). Each run used tiny.en with mostly FP16 weights, four threads, and Apple Silicon macOS 26.6.2. The OS page cache was uncontrolled. Model initialization ended when the backend finished constructing its context. Inference timing included decoding and segment extraction. Reported peak RSS covers the entire process.

| Metric | Median across three runs |
| --- | ---: |
| Model initialization | 50.6 ms |
| Inference | 224.2 ms |
| Real-time factor | 0.0204 |
| Peak RSS | 198.7 MiB |

Raw trials (`benchmarks/results/cpu-tiny-en-smoke.json`) include the artifact checksums and per-run timestamped transcripts. The working tree had no Git commit. The sandbox limited machine model and total RAM queries. One clip provides an integration measurement. Corpus-level accuracy, model comparisons, and live latency require separate experiments.

## Manual verification

Follow the [manual testing guide](../manual-testing.md). The capture stage adds paced replay and a microphone source. Those sources will feed the streaming system while the offline baseline remains available for comparisons.
