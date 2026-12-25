# Stage 14 · Reliability, edge cases, and release

> This report includes local development evidence. See the [roadmap](../../ROADMAP.md) for the published milestone.

**Status — Release qualification planned. Earlier component checks are available.**

## Verified groundwork

Eleven CTest cases passed in the ordinary Release and Metal builds during earlier stages. The automated checks cover malformed and missing WAV input, ring wraparound and overflow, concurrent frame accounting, repeated replay start and stop, resampling, silence, stream flush and cancellation, and transcript reconciliation. A WAV passed as a model returned a model-load error. The sanitizer binaries built, but the tested Apple Clang 16 runtimes failed at startup on this macOS installation. Hosted Linux sanitizer jobs have been defined and have yet to be verified. [Stage 2](02-baseline-inference.md) · [Stage 8](08-systems-optimization.md) · [Stage 9](09-hardware-acceleration.md)

## Still planned

| Area | Acceptance checks |
| --- | --- |
| Input quality and formats | Sustained and short speech, prolonged silence, rapid speech, background noise, accents, empty files, corrupt model weights, and unsupported formats |
| Real-time and resource pressure | Extended capture and replay with RSS samples, CPU contention, pressure-induced queue overflow, and observable drops |
| Device and permissions | Permission denial and recovery, disconnect and reconnect, and device switching where supported |
| Lifecycle | Rapid start and stop, cancellation during real inference, app shutdown during capture and file import, and stale-event rejection |
| Ownership | Review thread and context ownership, callback lifetimes, data races, deadlocks, leaks, and file cleanup on failure |
| Release checks | Build and run C++, Python, and Swift tests where applicable, retry sanitizers on a supported toolchain, and run performance smoke tests |

Record OS, hardware, backend, model, input, steps, expected outcome, and observed result for each scenario. Document failure recovery and any engine or tooling limitations.

## Planned local release

Produce and verify a clean macOS app bundle, then repeat launch, import, microphone, export, and offline checks from the packaged app. Document local build and installation without making a paid Developer account a prerequisite for development. Signing and notarization for distribution require separate verification. The local CLI builds are available. App packaging, notarization, and publication remain pending.
