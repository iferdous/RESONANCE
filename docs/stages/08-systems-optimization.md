# Stage 8 · Concurrency and systems optimization

> This report includes local development evidence. See the [roadmap](../../ROADMAP.md) for the published milestone.

## Objective and implementation

Backlog is sampled on every drained audio block, so its cost used to rise during overload. The audio buffer (`core/audio_sources.cpp`) now publishes the cumulative accepted frame count with each slot. The consumer subtracts its last drained total. The latest published slot cannot be overwritten while it is still unread. The lookup therefore stays O(1) without introducing another atomic exchange or changing overflow accounting. The stream worker also reserves its resampling output buffer based on the native block length.

Capture and replay producers operate independently of inference. Model sessions are reused, and each context is owned by one worker. A bounded synchronous worker avoids expensive copies and stale jobs across additional queues.

## Measurement and verification

Before and after builds used the same microbenchmark (`benchmarks/audio_queue.cpp`), Apple Clang `-O3`, 48 pending blocks, five trials, and two million backlog reads per trial. Median time went from 52.04 ns to 1.10 ns per query. The raw data (`benchmarks/results/audio-queue.csv`) measures the query with a prefilled queue. It does not imply a corresponding end-to-end speedup. The concurrent CTest fixture still accounts for all frames during overflow.

AddressSanitizer and ThreadSanitizer binaries built locally. Apple Clang 16's ASan runtime aborted during allocator initialization on this macOS installation, and TSan executables failed at startup, including the version command. Both persisted when run outside the command sandbox. The same tests passed in the normal Release build. Linux sanitizer jobs were added to CI and require a hosted run to verify.

## Manual verification

```sh
c++ -O3 -std=c++20 -pthread -I include benchmarks/audio_queue.cpp core/audio_sources.cpp core/runtime.cpp -o build/bench/audio-queue
./build/bench/audio-queue
ctest --preset release
```

The optimization leaves queue sizes and policies unchanged. Stage 9 adds hardware mode selection and evaluates model size and precision on identical inputs.
