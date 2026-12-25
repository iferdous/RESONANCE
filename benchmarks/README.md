# Benchmark development environment

The initial harness targets Python 3.11 or later and uses the standard library. From the repository root:

```sh
python3 -m venv .venv
. .venv/bin/activate
python -m compileall -q benchmarks
```

Keep fixture generation separate from timed runs. Store downloaded datasets and exploratory results outside tracked files. Publish benchmark inputs, settings, and measured raw results with any reported comparison.
