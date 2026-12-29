# Stage 5 · Voice activity detection

**Status — Published and verified on clean speech, digital silence, seeded background noise, and speech mixed with that noise.**

## Implementation

Both detectors take 512-sample frames at 16 kHz and apply the same onset and release gate. Three consecutive frames above the onset threshold confirm speech and backdate the region to the first candidate frame. Twelve frames below the lower release threshold close the region. The gate's default attack and release cover 96 ms and 384 ms respectively. The energy detector computes RMS and maintains an adaptive noise estimate during quiet frames. [Energy detector and gate](../../core/vad.cpp)

Silero v6.2.0 runs on one CPU thread through the pinned whisper.cpp adapter and retains recurrent state between frames. The adapter checks the model output and resets both model and gate between independent streams. The installer validates the model checksum before making the weights available. [Silero upstream](https://github.com/snakers4/silero-vad) · [Whisper.cpp adapter](../../core/whisper_backend.cpp) · [Pinned weights](../../models/manifest.json)

The `vad` command converts supported WAV files to model-rate mono, pads the final frame for analysis, and reports half-open speech regions in 16 kHz sample positions. Reported intervals are bounded by the input length. [VAD CLI](../../cli/vad.cpp)

## Verification

Five runs per detector and scenario on Apple Silicon. The 11-second public speech clip was surrounded by two seconds on each side of silence or seeded white noise. The mixture had a 21.9 dB clip-to-noise ratio. The fixture labels the entire inserted clip, including its natural pauses. Coverage measures how much of that interval was detected. False positives measure activity outside it, or across the entire file for silence and noise-only cases.

| Scenario | Energy clip coverage | Silero clip coverage | Energy false positives | Silero false positives |
| --- | ---: | ---: | ---: | ---: |
| Digital silence | — | — | 0% | 0% |
| White noise alone | — | — | 100% | 0% |
| Clean speech with silence | 99.3% | 83.9% | 10.2% | 9.4% |
| Speech mixed with noise | 100% | 84.4% | 100% | 9.4% |

The energy gate treats noise above its onset threshold as activity, which explains the continuous speech region on this noise-only signal. Silero produced fewer false positives and shorter speech regions. On the 15-second speech-in-noise input, median detection time was 0.127 ms for energy and 40.2 ms for Silero. The timer starts after WAV conversion and model initialization. This controlled fixture establishes smoke-test behavior. Speech-frame accuracy across speakers and noise types needs a labeled corpus. [Raw measurements](../../benchmarks/results/stage-05/vad-validation.json) · [Waveform and detected regions](../../benchmarks/results/stage-05/speech-in-noise.svg)

All 14 local Debug and Release tests passed. The 18-test baseline suite passed with network access denied. The tests exercise the gate, noise adaptation, Silero reset, clip and tail bounds, and the four real-detector scenarios. [Deterministic comparison](../../benchmarks/vad_compare.py) · [Silero state test](../../tests/silero_vad_test.cpp) · [CI workflow](../../.github/workflows/ci.yml)

## Reproduce

```sh
python3 scripts/install_model.py silero-v6.2.0
cmake --preset baseline -DRESONANCE_TEST_VAD_MODEL="$PWD/models/ggml-silero-v6.2.0.bin"
cmake --build --preset baseline --parallel
ctest --preset baseline -R 'vad_'
fixture=build/baseline/_deps/whisper_cpp-src/samples/jfk.wav
./build/baseline/resonance vad "$fixture"
./build/baseline/resonance vad "$fixture" --silero models/ggml-silero-v6.2.0.bin
python3 benchmarks/vad_compare.py build/baseline/resonance "$fixture" --runs 5 --check --plot-svg build/vad.svg
```

Stage 6 uses these speech decisions to control streaming inference and retain audio from before each confirmed onset.
