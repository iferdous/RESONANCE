# Stage 2 · Offline baseline inference

**Status — Published and verified on Apple Silicon with network access denied.**

## Objective and design

Establish a local CPU reference for later streaming and acceleration experiments. The baseline reads 16 kHz mono 16-bit PCM WAV and uses Whisper's greedy English decoder. It reports timestamped segments as text or JSON. The WAV parser validates RIFF bounds, PCM metadata, padding and frame alignment, then converts the samples to floats in linear time. [WAV reader](../../core/wav.cpp) · [Inference adapter](../../core/whisper_backend.cpp) · [CLI](../../cli/transcribe.cpp)

The CPU build verifies the SHA-256 of the whisper.cpp v1.9.6 archive. The model installer checks each pinned model's SHA-256 before publishing it atomically in the model directory. It uses curl when available and accepts an already downloaded file with `--from-file`. The runtime opens the WAV and model locally. [Build configuration](../../cmake/Whisper.cmake) · [Model manifest](../../models/manifest.json) · [Installer](../../scripts/install_model.py)

## Verification

All seven CTest cases passed in the baseline build. The inference case checks actual text, JSON, timestamps and timings on the upstream JFK speech fixture. It also checks errors for missing and invalid inputs, stereo audio, invalid thread count, and missing or malformed models. Both pinned models passed the same real-model test. The installer separately rejected a file with the wrong checksum. [Inference smoke test](../../tests/offline_transcribe.py)

The baseline suite, the installed executable's base.en test, and all six measured trials ran with macOS network access denied. A socket probe under the same profile returned `EPERM`. A separate Ubuntu CI job downloads the pinned tiny.en weights during setup and runs the baseline suite. [CI workflow](../../.github/workflows/ci.yml)

## Measured CPU baseline

Apple Silicon macOS 26.6.2, 16 GiB RAM, four inference threads, and the same 11-second clip. Each model ran in three fresh processes. The OS page cache was uncontrolled. Model initialization and inference were timed separately. Peak RSS covers the whole process.

| Model | Weight file | Median model load | Median inference | Real-time factor | Peak RSS |
| --- | ---: | ---: | ---: | ---: | ---: |
| tiny.en, mostly FP16 | 74.1 MiB | 34.8 ms | 192.7 ms | 0.0175 | 198.7 MiB |
| base.en, mostly FP16 | 141.1 MiB | 53.0 ms | 385.3 ms | 0.0350 | 307.5 MiB |

Both models produced the expected normalized words on this fixture. Their segment boundaries differed. The measured inference time ranged from 188.8 to 196.2 ms for tiny.en and 384.3 to 396.5 ms for base.en. These runs establish an integration baseline. Corpus accuracy and live latency require separate evaluations. [tiny.en trials](../../benchmarks/results/stage-02/cpu-tiny-en-smoke.json) · [base.en trials](../../benchmarks/results/stage-02/cpu-base-en-smoke.json)

## Reproduce

See the [manual testing guide](../manual-testing.md) for installation, a real-model CTest run, and a network-denied invocation. Stage 3 adds native capture, paced replay, and bounded buffering.
