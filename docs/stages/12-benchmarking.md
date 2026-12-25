# Stage 12 · Reproducible benchmarking

> This report includes local development evidence. See the [roadmap](../../ROADMAP.md) for the published milestone.

**Status — Dataset preparation and smoke workloads verified. Corpus scoring and benchmark suite planned.**

## Objective

Measure accuracy, latency, performance, and robustness with reproducible inputs and paired comparisons.

## Verified groundwork

The dataset preparation script (`benchmarks/prepare_librispeech.py`) checked the official archive checksum and produced a manifest for 24 LibriSpeech test-clean utterances, two from each of 12 speakers selected by numeric ID. This is a deterministic development subset. It has not been scored. The source audio and decoded WAV files are stored locally in the ignored benchmark dataset directory. [OpenSLR LibriSpeech](https://www.openslr.org/12)

The project already has measured CPU and Metal smoke trials, two paced fixed-policy replay runs, a VAD comparison, a DSP reference check, and a queue timing microbenchmark. The [benchmark directory](../../benchmarks/) contains the scripts and available raw outputs.

## Still planned

1. Implement transcript normalization and edit-distance scoring. Apply the same case, punctuation, apostrophe, and whitespace rules to every configuration. Report substitutions, deletions, insertions, reference word count, and corpus WER. Add character error rate where useful.
2. Use offline decoding for throughput and deterministic real-time replay for streaming latency. Report first-partial and endpoint-to-final distributions. Add word-finalization latency only when the source provides suitable word alignment.
3. Compare direct CPU inference, supported accelerated or quantized configurations, and fixed and adaptive streaming. Hold model, clips, threads, decoder, and replay conditions constant except for the variable under test. Include noise, silence, CPU contention, and long-running sessions.
4. Save hardware and OS, commit, model checksum and precision, backend, thread count, scheduler settings, dataset split, sample count, trial count, and cache or warm-up policy. Keep per-clip measurements alongside aggregate results.
5. Plot measured WER, real-time factor, latency distributions, peak RSS by precision, CPU versus Metal results, fixed versus adaptive results, accuracy versus latency, backlog, silence efficiency, and memory during sustained operation.

Check a broader LibriSpeech split before drawing corpus-level conclusions. Add Common Voice for accent coverage when the dataset terms and collection requirements are met. Consider FLEURS once multilingual inference is supported. The stage is complete when another developer can regenerate results from the manifests and commands and account for negative findings as well as improvements.

## Reproduce the prepared subset

```sh
curl -fL https://www.openslr.org/resources/12/test-clean.tar.gz \
  -o build/downloads/librispeech-test-clean.tar.gz
python3 benchmarks/prepare_librispeech.py build/downloads/librispeech-test-clean.tar.gz \
  benchmarks/datasets/librispeech-test-clean
```

Preparation needs FFmpeg or a Python environment with SoundFile. This workspace successfully prepared the subset using SoundFile 0.13.1.
