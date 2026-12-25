# Stage 4 · Resampling and Log-Mel features

**Status — Published. Resampling and Log-Mel features verified against independent numerical references.**

## Implementation

The PCM preprocessor normalizes and downmixes mono or stereo WAV input, then converts it to 16 kHz using a 32-tap, 256-phase windowed-sinc filter. Integer frame positions preserve the output across arbitrary input block divisions. The filter carries bounded source history and flushes its tail at end of input. A direct, double-precision convolution computes the reference at the exact fractional phase. [DSP source](../../core/dsp.cpp) · [Resampler reference test](../../tests/dsp_resample.cpp)

Feature extraction uses 400-sample periodic Hann windows, a 160-sample hop, a mixed-radix FFT, one-sided power, and area-normalized Slaney filters. It supports 80 and 128 Mel bands and produces the band-major, log-scaled matrix with trailing encoder context. The independent Python reference uses a direct double-precision DFT. [Log-Mel reference test](../../tests/dsp_reference.py) · [Whisper audio preprocessing](https://github.com/openai/whisper/blob/main/whisper/audio.py)

The `--features custom` transcription path normalizes and resamples supported input before passing its Log-Mel matrix to Whisper through `whisper_set_mel`. The adapter bounds decoding to the supplied audio duration. The built-in feature mode remains the default for the Stage 2 baseline. The custom path and spectrogram inspector accept up to 60 seconds per request. [Inference adapter](../../core/whisper_backend.cpp) · [Whisper.cpp interface](https://github.com/ggml-org/whisper.cpp/blob/v1.9.6/include/whisper.h)

## Numerical verification

| Resampler input | Maximum absolute error against direct convolution | Maximum interior error against the analytical tone |
| --- | ---: | ---: |
| 8 kHz | 1.03 × 10⁻⁷ | 4.84 × 10⁻⁶ |
| 44.1 kHz | 1.60 × 10⁻⁴ | 2.59 × 10⁻⁴ |
| 48 kHz | 8.90 × 10⁻⁸ | 4.91 × 10⁻⁴ |

Per-case output was identical across one-frame, 137-frame, and whole-file input chunks. The 12 kHz stopband tone at 48 kHz had an output RMS of 0.00124 after resampling to 16 kHz. Tests also cover clipping, nonfinite sample handling, reset, and a short tail.

Across both Mel layouts and four inputs, the largest absolute normalized Log-Mel difference was **2.92 × 10⁻⁵**, below the **0.002** test tolerance. The maximum relative L2 error was **4.05 × 10⁻⁶**. Fixtures included a 1 kHz sine, an off-bin 735 Hz sine, silence, and a one-sample file. [Raw numerical results](../../benchmarks/results/stage-04/dsp-validation.json)

## Model integration and timing

All 12 tests passed in both local Debug and Release builds. All 14 baseline tests passed with network access denied. The 80-band tiny.en and base.en models each produced the expected words on the included 11-second speech clip and its 48 kHz stereo conversion. Built-in and custom features produced the same normalized words on the original clip for both models. The 128-band layout was verified numerically.

Median 80-band feature extraction time on the 11-second clip was **13.0 ms** across five runs on Apple Silicon, ranging from 12.56 to 13.13 ms. The timer begins after PCM preprocessing and ends when the Mel matrix is ready. [Speech waveform and spectrogram](../../benchmarks/results/stage-04/jfk-spectrogram.svg)

## Reproduce

From a baseline build with tiny.en installed and `RESONANCE_TEST_MODEL` set:

```sh
ctest --preset baseline -V -R 'dsp_|custom_features_transcription'
fixture=build/baseline/_deps/whisper_cpp-src/samples/jfk.wav
./build/baseline/resonance inspect "$fixture" --spectrogram --bands 80
./build/baseline/resonance transcribe "$fixture" --features custom --output json
python3 benchmarks/plot_audio.py build/baseline/resonance "$fixture" build/spectrogram.svg
```

The validation uses controlled numerical fixtures and one spoken clip. Corpus-level equivalence and throughput comparisons are planned for the benchmarking work.
