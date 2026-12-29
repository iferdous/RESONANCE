# Resonance

Resonance is an on-device speech recognition engine under development. The project targets Apple Silicon macOS with a portable C++20 core. Its goal is to turn local model predictions into a live transcript through custom audio processing, transcript reconciliation, and adaptive inference scheduling.

## Build and test

Stage 1 ships a C++20 core, CMake presets, a command-line executable, and tests. The [roadmap](ROADMAP.md) links all 15 stage reports.

Install a C++20 toolchain, CMake 3.24 or later, and Python 3.11 or later for tests and model tooling. On macOS the Xcode Command Line Tools provide the C++ compiler.

```sh
cmake --preset dev
cmake --build --preset dev --parallel
ctest --preset dev
./build/dev/resonance --version
```

The `release` preset builds with optimizations. See the [architecture](docs/architecture/engine.md) for component contracts.

## Transcribe a WAV offline

The initial build and model downloads require an internet connection. Transcription runs locally after setup.

```sh
cmake --preset baseline
cmake --build --preset baseline --parallel
python3 scripts/install_model.py tiny.en
./build/baseline/resonance transcribe build/baseline/_deps/whisper_cpp-src/samples/jfk.wav --output json
```

Use any 16 kHz mono 16-bit PCM WAV in place of the included clip. The `--model base.en` option selects the larger model after it is installed. Plain-text output includes segment timestamps. JSON also includes model identity, model-load and inference times, real-time factor, and peak process RSS where available. On macOS, convert supported recordings with `afconvert -f WAVE -d LEI16@16000 -c 1 input.m4a recording.wav`.

See the [manual test guide](docs/manual-testing.md) and the [baseline measurements](docs/stages/02-baseline-inference.md).

## Check audio capture and replay

```sh
./build/dev/resonance capture 5 --json
./build/baseline/resonance capture --replay build/baseline/_deps/whisper_cpp-src/samples/jfk.wav --json
```

The microphone command uses the default macOS input and reports aggregate levels and frame counts. WAV replay delivers audio at its original cadence through the same bounded buffer. [Audio capture report](docs/stages/03-audio-capture.md)

## Inspect and transcribe custom Log-Mel features

```sh
fixture=build/baseline/_deps/whisper_cpp-src/samples/jfk.wav
./build/baseline/resonance inspect "$fixture" --spectrogram --bands 80
./build/baseline/resonance transcribe "$fixture" --features custom --output json
```

The custom path accepts supported mono or stereo PCM WAV and resamples to 16 kHz when needed. The inspector can report either 80 or 128 bands. [DSP verification and example spectrogram](docs/stages/04-dsp.md)

## Inspect voice activity

```sh
fixture=build/baseline/_deps/whisper_cpp-src/samples/jfk.wav
./build/baseline/resonance vad "$fixture"
python3 scripts/install_model.py silero-v6.2.0
./build/baseline/resonance vad "$fixture" --silero models/ggml-silero-v6.2.0.bin
```

The command returns speech regions in 16 kHz sample positions. [VAD verification and noise comparison](docs/stages/05-voice-activity-detection.md)

## Stream a transcript

```sh
fixture=build/baseline/_deps/whisper_cpp-src/samples/jfk.wav
./build/baseline/resonance replay "$fixture" --interval-ms 700 --json
./build/baseline/resonance live --seconds 30 --silero models/ggml-silero-v6.2.0.bin
```

Replay delivers audio at its original pace. Live uses the default macOS microphone. Both use energy VAD by default and retain recent audio while the detector confirms the onset. `--silero` selects installed Silero weights. [Stage 6 verification and measurements](docs/stages/06-streaming-inference.md)

The default consensus decoder can finalize a stable prefix before speech ends. Later windows can use finalized text from earlier audio as a prompt. Use `--decoder endpoint` to finalize at speech endpoints, eight-second splits, or the end of input. [Stage 7 design and comparison](docs/stages/07-transcript-reconciliation.md)
