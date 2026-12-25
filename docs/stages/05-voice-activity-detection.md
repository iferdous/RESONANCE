# Stage 5 · Voice activity detection

> This report includes local development evidence. See the [roadmap](../../ROADMAP.md) for the published milestone.

## Objective and design

Skip inference during silence and preserve audio around detected speech. Both detectors use the same speech gate (`core/vad.cpp`), with three consecutive onset frames and twelve release frames at 32 ms each. The energy detector compares RMS to a drifting noise floor with separate onset and release thresholds. It processes each frame in O(samples) time and O(1) state. Silero v6.2.0 uses its official converted weights and keeps recurrent state across frames. The streaming stage adds a bounded pre-roll and keeps the gate's release audio as post-roll.

## Tests and measured results

Nine CTest cases passed. The VAD unit case checks sustained silence, a short leading candidate, onset positioning and release. Both real detectors ran on an 11-second public speech clip placed between deterministic silence and seeded wideband noise. The raw comparison (`benchmarks/results/vad-controlled.jsonl`) treats the entire inserted clip as positive, including its natural pauses. It estimates discrimination between clip and noise regions. It does not measure per-word or true frame-level speech recall.

| Detector | Clip-region precision | Clip-region recall | Outside-region false-positive rate | Processing time for 17 s |
| --- | ---: | ---: | ---: | ---: |
| Energy | 71.5% | 100% | 73.2% | 0.138 ms |
| Silero | 93.6% | 83.3% | 10.4% | 47.49 ms |

Silero suppressed more of the noise. Energy detection merged noise with speech on this fixture. Timing offsets in the raw report are relative to the inserted clip and include its natural silence. Controlled onset and release test cases check the gate itself.

## Reproduction

```sh
python3 scripts/install_model.py silero-v6.2.0
python3 benchmarks/vad_compare.py build/baseline/resonance build/fixtures/jfk.wav build/fixtures/vad-noise.wav
```

Use energy VAD for a portable baseline. Select Silero explicitly where noise suppression is useful and the weights are installed. Replay-based validation can exercise both before interactive microphone tests.
