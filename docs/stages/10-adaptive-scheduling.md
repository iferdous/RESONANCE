# Stage 10 · Adaptive inference scheduling

> This report includes local development evidence. See the [roadmap](../../ROADMAP.md) for the published milestone.

**Status — Policy and test code present. Build, execution, and comparison pending.**

## Objective

Control how often streaming inference runs and how much audio it reprocesses when decode time or capture backlog rises. Use the fixed policy from [Stage 6](06-streaming-inference.md) as the reference.

## Implementation to verify

The adaptive scheduler (`core/scheduler.cpp`) uses recently available model-rate frames, the most recent inference duration, audio backlog, and endpoint state. Each decision uses constant time and space. The CLI (`cli/stream.cpp`) accepts `--scheduler fixed` and `--scheduler adaptive`. The test cases (`tests/scheduler_test.cpp`) cover initial dispatch, overload entry, hysteresis, recovery, and endpoint behavior. These cases have yet to be run.

- Under normal load, the policy uses a bounded cadence scaled to recent inference cost. It requires at least 600 ms of available audio for a partial.
- Backlog above 320 ms enters the pressured state. Backlog of 160 ms or less exits it. These thresholds create hysteresis when occupancy fluctuates.
- In the pressured state, the policy increases the interval between partials and limits the partial window to three seconds. It still requests the full bounded utterance at an endpoint.

```text
if endpoint:
    decode available utterance and finalize
else:
    update pressure state from backlog and hysteresis
    calculate a bounded dispatch interval from target cadence and last decode cost
    dispatch when enough new audio has accrued
    use a shorter partial window under pressure
```

## Verified baseline

Paced fixed-policy replay produced first partials at 828 ms with a 700 ms cadence and 1324 ms with a 1200 ms cadence on the same clip. The runs made 17 and 10 inference calls respectively. Those are fixed-policy results. [Stage 6 measurements](06-streaming-inference.md)

## Still planned

Run the scheduler test and compare fixed and adaptive replay on bursty speech, sustained speech, silence, and controlled CPU contention. Use paired inputs, model weights, thread counts, and decoder settings. Save per-run WER, p50/p95/p99 latency where sample counts support them, finalization latency, inference time, call count, CPU time, RSS, backlog, and drops. Check for repeated mode switches near the thresholds and accuracy loss from shortened partial windows. Stage 11 provides the decision history used for these comparisons.
