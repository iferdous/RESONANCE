# Stage 6 · Streaming transcription

**Status — Verified on paced WAV replay with energy and Silero VAD. The macOS microphone smoke test verified capture and quiet-input gating. Interactive speech through the microphone remains pending.**

## Stream behavior

The input producer keeps capturing while the consumer resamples audio, checks VAD, and runs Whisper. The consumer accumulates 512-sample frames at 16 kHz and keeps seven previous frames while quiet. When the VAD confirms speech, the first inference can include 224 ms before confirmation. With the default three-frame attack, this preserves up to 160 ms before the backdated onset and both earlier onset frames. Leading silence beyond the rolling buffer never reaches Whisper. The quiet microphone test ran for two seconds with no inference calls or dropped source frames. [Streaming core](../../core/stream.cpp)

The fixed scheduler defaults to a 700 ms dispatch interval and a 600 ms minimum sample window. `--window-ms` caps each overlapping partial window. A speech endpoint or end of input finalizes the entire retained window. Continuous speech splits at eight seconds to bound memory. Partial events replace the visible hypothesis and finals append segments. Segment timestamps use the original audio timeline. Ctrl+C stops CLI capture and drains accepted blocks. The C++ cancellation token can instead abort an active inference and discard pending audio. [C++ API](../../include/resonance/stream.hpp) · [CLI](../../cli/stream.cpp)

The queue holds 64 source blocks. When it fills, the producer drops new blocks and counts the lost frames. At the next discontinuity the consumer finishes the old timeline, clears the VAD and pre-roll, and emits `audio_gap` before processing new audio. The summary includes drops at the end of the stream, where no later block is available to locate a gap. [Capture buffer](../../core/audio_sources.cpp)

## Verification

- The scripted paced replay compares the exact pre-roll samples received by inference, verifies a partial during speech, and checks source timestamps and a short final block. Other cases verify silence gating, bounded partial and final windows, cancellation, and explicit recovery after queue overflow. [Pipeline tests](../../tests/stream_test.cpp)
- Real tiny.en CPU replay processes silence and a speech clip padded with silence. Both VADs skip inference during silence, emit a partial before the release endpoint, and finalize the expected phrase without frame drops. [Model-backed tests](../../tests/stream_replay.py)
- The macOS Debug and Release suites passed 15 tests each. The macOS baseline passed 23 tests with network access denied. The Ubuntu baseline installs both pinned models and runs both streaming integration tests. [CI workflow](../../.github/workflows/ci.yml)

## Fixed intervals

The benchmark uses the bundled 11-second speech fixture, tiny.en, four CPU threads, and energy VAD. Each interval runs three times in alternating order on Apple Silicon. First partial is measured from VAD onset. Last finalization is measured from the last window's audio end. Inference real-time factor divides cumulative decode time by source duration. Word error rate uses normalized final text and the known spoken words. [Raw trials](../../benchmarks/results/stage-06/fixed-intervals.json)

| Dispatch interval | First partial | Last finalization | Process time | Inference calls | Inference real-time factor | Peak backlog | Word error rate |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 700 ms | 820 ms | 230 ms | 11.29 s | 17 | 0.315 | 3,520 frames | 0% |
| 1,200 ms | 1,327 ms | 210 ms | 11.26 s | 10 | 0.186 | 3,200 frames | 0% |

Values are medians across trials. All six trials had zero dropped frames and the same normalized final text. The 700 ms interval produced a first partial about half a second earlier and spent 69% more time in inference. The largest observed backlog was 3,840 frames in one 1,200 ms trial.

## Reproduce

```sh
python3 scripts/install_model.py tiny.en
python3 scripts/install_model.py silero-v6.2.0
cmake --preset baseline \
  -DRESONANCE_TEST_MODEL="$PWD/models/ggml-tiny.en.bin" \
  -DRESONANCE_TEST_VAD_MODEL="$PWD/models/ggml-silero-v6.2.0.bin"
cmake --build --preset baseline --parallel
ctest --preset baseline -R '^stream_'
fixture=build/baseline/_deps/whisper_cpp-src/samples/jfk.wav
./build/baseline/resonance replay "$fixture" --silero models/ggml-silero-v6.2.0.bin --json
./build/baseline/resonance live --seconds 30
python3 benchmarks/streaming.py "$fixture" --reference \
  'And so my fellow Americans ask not what your country can do for you ask what you can do for your country'
```

Stage 7 adds stable-prefix reconciliation and committed context for revising overlapping hypotheses. A speaker- and noise-diverse corpus is needed to estimate general streaming accuracy.
