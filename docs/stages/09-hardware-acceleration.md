# Stage 9 · Hardware acceleration and quantization

> This report includes local development evidence. See the [roadmap](../../ROADMAP.md) for the published milestone.

**Status — CPU and Metal smoke tests verified. Corpus comparison planned.**

## Objective

Make inference execution selectable and measure how hardware and weight precision affect startup, throughput, and memory on the same input.

## Implemented and verified

The Whisper adapter (`core/whisper_backend.cpp`) supports `cpu`, `metal`, and `auto`. The Metal build (`cmake/Whisper.cmake`) embeds shader source. Before selecting Metal, the adapter checks that the backend is registered and can allocate a device buffer. The test environment denied a Metal buffer allocation. After the allocation check was added, `auto` transcribed the same file on CPU. Outside that restricted environment, the Metal trace identified the Apple M3 and confirmed that Whisper selected its Metal backend. The CPU remained available for operations handled by CPU backends.

The model manifest (`models/manifest.json`) pins the tested tiny.en weights in mostly FP16 and Q5_1 formats. These runs each used four threads and the same 11-second speech clip. Values are medians of three fresh processes per configuration.

| Configuration | Model size | Model load | Inference | Real-time factor | Peak RSS |
| --- | ---: | ---: | ---: | ---: | ---: |
| CPU, mostly FP16 | 74.1 MiB | 50.6 ms | 224.2 ms | 0.0204 | 198.7 MiB |
| CPU, Q5_1 | 30.7 MiB | 27.6 ms | 259.4 ms | 0.0236 | 155.9 MiB |
| Metal with CPU, mostly FP16 | 74.1 MiB | 96.8 ms | 103.4 ms | 0.0094 | 237.6 MiB |

The three configurations produced matching normalized text on the clip. Q5_1 used less storage and peak RSS but took longer to infer on CPU in this measurement. The Metal run had lower median inference time and higher median model-load time and RSS. The runs used different builds and occurred at different times. Shader and OS caches were uncontrolled.

CPU FP16 trials (`benchmarks/results/cpu-tiny-en-smoke.json`) · CPU Q5_1 trials (`benchmarks/results/cpu-tiny-en-q5-smoke.json`) · Metal FP16 trials (`benchmarks/results/metal-tiny-en-smoke.json`)

## Reproduce

```sh
cmake --preset metal
cmake --build --preset metal --parallel
ctest --preset metal
python3 scripts/install_model.py tiny.en
python3 scripts/install_model.py tiny.en-q5_1
./build/metal/resonance diagnostics
python3 benchmarks/baseline.py build/metal/_deps/whisper_cpp-src/samples/jfk.wav \
  --binary build/metal/resonance --backend metal --runs 3
```

## Still planned

Compare CPU and Metal under matched cold and warm conditions using the same binary, weights, recordings, and thread settings. Measure corpus WER, streaming latency, resource use, and the behavior of explicit Metal selection on unsupported devices. FP32, INT8, Core ML, Neural Engine, and ONNX execution remain unevaluated. Stage 12 supplies the corpus and comparison framework.
