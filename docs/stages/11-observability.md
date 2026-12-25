# Stage 11 · Observability and performance telemetry

> This report includes local development evidence. See the [roadmap](../../ROADMAP.md) for the published milestone.

**Status — CLI summary measurements verified during replay. Full telemetry subsystem planned.**

## Objective

Explain latency, resource use, and transcript behavior using measurements that can be traced to individual engine decisions.

## Available evidence

The stream runner (`core/stream.cpp`) uses a monotonic clock for inference duration and records source-frame backlog and drops. The CLI (`cli/stream.cpp`) reports first-partial time, latest finalization latency, total inference time, event counts, and peak queued frames. These fields were emitted by the real [paced replay runs](06-streaming-inference.md). The engine also defines a [metrics collector interface](../../include/resonance/pipeline.hpp) and has hooks for scheduler interval and window length. Export and runtime validation of the scheduler hooks are pending.

| Metric | Definition |
| --- | --- |
| Model initialization | Elapsed time from entering model setup to a usable inference context |
| Inference duration | Wall time inside each decode call, including extraction of returned segments |
| First-partial latency | Estimated captured time of the first VAD onset to the first nonempty partial for the session |
| Endpoint-to-final latency | Captured end time of the endpoint input to publication of its final transcript result |
| Source backlog | Number of accepted native-format input frames still queued at sampling time |
| Dropped source frames | Input frames rejected by the full or undersized capture buffer |

Finalization semantics need refinement before aggregating results. Early consensus commits and end-of-utterance commits currently share the final event type. A separate endpoint marker would allow the exporter to report these latencies independently.

## Still planned

Add bounded metric retention and typed events for preprocessing duration, queue wait, VAD transitions, transcript revisions, scheduler decisions, and errors. Record session-relative monotonic timestamps and units. Export JSON Lines or CSV and expose a read interface for the native app. Keep audio and transcript content out of operational telemetry by default. The current transcript event stream includes text when explicitly requested.

Validate timing with controlled replay, check buffer rollover and dropped-metric accounting, and measure the overhead with collection enabled and disabled. Stages 12 and 13 consume the validated schema.
