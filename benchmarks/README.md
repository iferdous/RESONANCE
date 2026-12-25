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
