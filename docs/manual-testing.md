# Test Resonance on a Mac

## Stage 1 foundation

```sh
cmake --preset dev
cmake --build --preset dev --parallel
ctest --preset dev
./build/dev/resonance --version
```

## Stage 2 · Offline file transcription

From the repository root, build and install the model with network access during setup.

```sh
python3 scripts/install_model.py tiny.en
cmake --preset baseline -DRESONANCE_TEST_MODEL="$PWD/models/ggml-tiny.en.bin"
cmake --build --preset baseline --parallel
ctest --preset baseline
```

Use the bundled speech clip or prepare a recording with your own reference text.

```sh
./build/baseline/resonance transcribe build/baseline/_deps/whisper_cpp-src/samples/jfk.wav
afconvert -f WAVE -d LEI16@16000 -c 1 recording.m4a recording.wav
./build/baseline/resonance transcribe recording.wav --output json
```

After setup, the following command runs the bundled clip with network access denied on macOS.

```sh
sandbox-exec -p '(version 1) (allow default) (deny network*)' \
  ./build/baseline/resonance transcribe build/baseline/_deps/whisper_cpp-src/samples/jfk.wav --output json
```

The JSON shows the transcript, timestamps and measured timings. Run the benchmark harness for repeated CPU trials.

```sh
python3 benchmarks/baseline.py build/baseline/_deps/whisper_cpp-src/samples/jfk.wav --runs 3
```

## Stage 3 preview · Microphone ingestion

Run this check after the microphone CLI is published.

```sh
./build/dev/resonance capture 5
```

Allow microphone access if macOS prompts, then speak. Look for a nonzero frame count and peak. Check **System Settings → Privacy & Security → Microphone** if access was denied. The command retains no recording.
