# Benchmark development environment

The initial harness targets Python 3.11 or later and uses the standard library. From the repository root:

```sh
python3 -m venv .venv
. .venv/bin/activate
python -m compileall -q benchmarks
```

Keep fixture generation separate from timed runs. Store downloaded datasets and exploratory results outside tracked files. Publish benchmark inputs, settings, and measured raw results with any reported comparison.

## Stage 2 CPU smoke trials

The recorded runs use the same 11-second upstream speech clip and four inference threads. Each trial launches a fresh process. The [Stage 2 report](../docs/stages/02-baseline-inference.md) documents the methodology and links both sets of raw trials.

```sh
python3 benchmarks/baseline.py build/baseline/_deps/whisper_cpp-src/samples/jfk.wav --runs 3
```

## Stage 4 numerical validation

Run `ctest --preset baseline -V -R 'dsp_'` to reproduce the reference comparisons. The [Stage 4 report](../docs/stages/04-dsp.md) also links the raw validation data and a waveform and spectrogram generated from the bundled speech clip.

## Stage 5 voice activity

The [Stage 5 report](../docs/stages/05-voice-activity-detection.md) links the recorded energy and Silero comparison. The harness generates temporary WAV fixtures and can export a waveform with both sets of detected regions.

## Stage 6 paced inference

`streaming.py` compares dispatch intervals using fresh processes and a supplied transcript for word error rate. It records input and model hashes, end-to-end process time, inference time, event counts, dropped frames, and peak queued audio. [Stage 6 setup and recorded trials](../docs/stages/06-streaming-inference.md)

## Stage 7 transcript reconciliation

Use `--decoders endpoint consensus` with a shared dispatch interval and partial window to compare transcript policies. The report includes repeated-word counts relative to the reference, partial revisions, context use, segment finalization delay, and decoder execution time. [Stage 7 setup and recorded trials](../docs/stages/07-transcript-reconciliation.md)
