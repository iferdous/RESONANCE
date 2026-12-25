# Resonance roadmap

A stage is **Implemented** when its code is present and **Validated** when its acceptance criteria have been exercised. **Blocked** identifies the missing environment capability or input. These stages organize the work and carry no commit quotas.

| Stage | Status | Evidence or next acceptance check |
| --- | --- | --- |
| 1. Foundation and architecture | Validated | Four foundation tests passed in both Debug and Release on Apple Silicon |
| 2. Offline baseline inference | Not started | Checksum-pinned local model and timed WAV transcription |
| 3. Capture and buffering | Not started | Microphone, deterministic file replay, bounded SPSC audio buffer |
| 4. Digital signal processing | Not started | Model-compatible features tested against an independent numerical reference |
| 5. Voice activity detection | Not started | Measure segmentation errors and endpoint latency |
| 6. Streaming inference | Not started | Paced partial and final transcript delivery with bounded backlog |
| 7. Transcript reconciliation | Not started | Revisions, overlap deduplication, and bounded context |
| 8. Concurrency and optimization | Not started | Profile first, then verify changes and run sanitizers |
| 9. Acceleration and quantization | Not started | Compare verified execution modes and weight formats |
| 10. Adaptive scheduling | Not started | Controlled fixed and adaptive replay with accuracy and latency measurements |
| 11. Observability | Not started | Bounded metrics with defined clocks and exports |
| 12. Benchmark suite | Not started | Repeatable dataset-level evaluation, raw results, and charts |
| 13. Native macOS application | Not started | Live and file workflows driven by the C++ engine |
| 14. Reliability and release | Not started | Stress and device tests, then local packaging |
| 15. Showcase | Not started | Real demo, benchmark evidence, and portfolio documentation |
