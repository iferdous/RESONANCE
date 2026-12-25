# Stage 15 · Project showcase and portfolio

> This report includes local development evidence. See the [roadmap](../../ROADMAP.md) for the published milestone.

**Status — Showcase planned. Verified engine results are available for source material.**

## Objective

Give recruiters and engineers a short path to run Resonance, see what the engine does, and inspect the code and measurements behind the claims.

## Evidence available now

The repository can demonstrate offline CPU file transcription, numerical agreement for custom Log-Mel features, paced partial and final transcripts, deterministic overlap handling, and Metal inference on Apple M3. Each result is linked to its inputs, tests, or raw metrics in the [baseline](02-baseline-inference.md), [DSP](04-dsp.md), [streaming](06-streaming-inference.md), [reconciliation](07-transcript-reconciliation.md), and [hardware](09-hardware-acceleration.md) stage reports. These are scoped measurements. A finished adaptive comparison and native application demo are pending.

## Still planned

- Update the README with a real app screenshot, quick start, measured highlights, architecture, CLI and app usage, supported hardware and models, limitations, and an authorized license.
- Draw implementation-based diagrams for capture, DSP and VAD, streaming state, reconciliation, scheduling, CPU and Metal execution, and the Swift bridge. Keep the [current architecture diagram](../architecture/engine.md) labeled as the target data flow until its components are verified.
- Publish corpus benchmark charts and a final engineering report with commands, raw data, and limitations.
- Write `docs/portfolio.md` with two SWE and two ML systems resume bullets, a 30-second explanation, a two-minute walkthrough, interview questions, and complexity analysis. Use measured numbers only where the evidence supports the claim.
- Record the demo after [app verification](13-macos-application.md) and [local release checks](14-reliability-and-release.md).

## Planned 60–90 second demo

| Time | Evidence to show |
| --- | --- |
| 0–15 s | Launch Resonance and start microphone input |
| 15–35 s | Speak and show waveform, activity detection, and the transition from partial to final text |
| 35–55 s | Show engine-generated spectrogram and scheduling decisions from the same session |
| 55–75 s | Compare recorded fixed and adaptive results on the same workload |
| 75–90 s | Show offline operation and export a transcript |

Capture the actual app and telemetry. If recording is unavailable, keep the storyboard and steps reproducible. Publication and repository settings remain subject to the user's authorization.
