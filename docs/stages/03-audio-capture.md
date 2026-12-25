# Stage 3 · Audio capture and buffering

> This report includes local development evidence. See the [roadmap](../../ROADMAP.md) for the published milestone.

## Objective and problem

Move native-format audio from capture to a consumer without allocation or waiting in the engine's capture callback. Preserve capture timing and expose overflow explicitly.

## Design and implementation

The audio sources (`include/resonance/audio_sources.hpp`) support paced PCM WAV replay and a macOS Audio Queue microphone source (`core/microphone_macos.cpp`). Both supply float samples with frame positions and monotonic capture times. Replay assigns frame timestamps from an absolute origin and makes each block available only after its audio duration has elapsed. The microphone queue uses the default device's nominal rate and four preallocated 20 ms buffers. Its timestamps estimate the start of a block from arrival time and frame count.

The SPSC buffer (`core/audio_sources.cpp`) preallocates a power-of-two number of slots. A release/acquire handoff transfers ownership to the consumer. A full ring drops the incoming block while preserving subsequent positions. The next consumer read can observe the discontinuity. Copying costs O(samples) per accepted block. Storage is O(blocks × frames per block × channels), and inspecting queued frames is bounded by the number of slots. The callback's Audio Queue re-enqueue is part of the platform capture API.

## Tests and measurements

The six Debug CTest tests passed on Apple Silicon. The concurrency test produced 100,000 frames, checked ordering and sample integrity, and accounted for every frame through consumption or the drop counter. Deterministic replay exercised monotonic delivery, timing, the short final block, and 20 start-stop cycles. The macOS microphone implementation compiled and linked. The physical mic, permission flow, and device-loss scenarios require an interactive check.

## Manual verification

Run `./build/dev/resonance capture 5`, grant microphone access if prompted, then speak. The CLI reports captured frames, device sample rate, peak level, and dropped frames. Repeat after reconnecting an external input. Capture retains no audio files. Stage 4 converts source frames to 16 kHz model input.
