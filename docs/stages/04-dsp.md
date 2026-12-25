# Stage 4 · Preprocessing and Log-Mel features

> This report includes local development evidence. See the [roadmap](../../ROADMAP.md) for the published milestone.

## Objective and problem

Convert microphone and file PCM to model-rate mono while preserving continuity across blocks. Produce model-compatible features independently.

## Design and implementation

The preprocessor (`core/dsp.cpp`) averages finite, clamped channels and uses a 32-tap, 256-phase windowed-sinc filter for rate conversion. Its integer phase counter keeps the result independent of input chunk boundaries. A bounded history carries filter state. Filtering is O(32) per output sample.

The feature extractor takes 400-sample periodic Hann windows at a 160-sample hop, computes a mixed-radix FFT, projects the one-sided power spectrum through 80 or 128 area-normalized Slaney filters, and applies Whisper's log-floor and scaling. It writes band-major matrices and supplies the model's trailing context padding. Time is O(F × (N log N + B + N)) for F frames, FFT length N and B bands. The feature matrix needs O(F × B) memory. The CLI limits analysis and custom feature inference to 60 seconds in one request.

Whisper normally uses its built-in transform. `--features custom` passes Resonance's matrix into the model with `whisper_set_mel`. The duration is explicitly bounded to the input length despite trailing context padding. The preprocessor's rate conversion is exercised by the inspector and is shared with live input.

## Tests and measurements

The 48 kHz stereo fixture matched the expected 16 kHz mono sine and produced identical output across different read block sizes. An independent Python DFT and Mel projection on a 1 kHz PCM fixture had a maximum absolute normalized feature error of 0.00000715, below the 0.002 test tolerance. An 11-second speech clip produced the same two transcript segments using custom features as it did in the CPU baseline. Feature extraction took 13.25 ms in a single optimized run. This is a smoke measurement, with a single audio file.

## Reproduction and trade-offs

```sh
ctest --preset baseline -R dsp -V
./build/baseline/resonance transcribe build/fixtures/jfk.wav --features custom
python3 benchmarks/plot_audio.py build/baseline/resonance build/fixtures/jfk.wav build/fixtures/jfk-spectrogram.svg
```

The custom FFT prioritizes a compact portable implementation. DSP speedups and model equivalence on a corpus need broader measurement. The VAD stage segments model-rate frames before repeated inference.
