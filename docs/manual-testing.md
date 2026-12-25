# Test Resonance on a Mac

## Stage 1 foundation

```sh
cmake --preset dev
cmake --build --preset dev --parallel
ctest --preset dev
./build/dev/resonance --version
```

The following sections describe checks for later milestones.

## Stage 2 · Offline file transcription

From the repository root, build and install the model with network access during setup.

```sh
cmake --preset baseline
cmake --build --preset baseline --parallel
ctest --preset baseline
python3 scripts/install_model.py tiny.en
```

Use the bundled speech clip or prepare a recording with your own reference text.

```sh
./build/baseline/resonance transcribe build/baseline/_deps/whisper_cpp-src/samples/jfk.wav
afconvert -f WAVE -d LEI16@16000 -c 1 recording.m4a recording.wav
./build/baseline/resonance transcribe recording.wav --output json
```

Disable Wi-Fi after setup and repeat the transcription. Inspect the transcript, timestamps, and model settings in the JSON result. To reproduce a CPU smoke measurement, run:

```sh
python3 benchmarks/baseline.py build/baseline/_deps/whisper_cpp-src/samples/jfk.wav --runs 3
```

## Stage 3 · Microphone ingestion

```sh
./build/dev/resonance capture 5
```

Allow microphone access if macOS prompts, then speak. Look for a nonzero frame count and peak. Check **System Settings → Privacy & Security → Microphone** if access was denied. The command retains no recording.
