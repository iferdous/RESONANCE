# Stage 1 · Foundation and architecture

## Objective and problem

Establish a runnable C++20 project whose core contracts, dependencies, build, and failure behavior can be checked before adding a model or OS capture code.

## Design and implementation

- [CMake configuration](../../CMakeLists.txt) defines a static core, a CLI, CTest integration, and target-local warnings. Debug and Release presets use separate build directories.
- [Pipeline contracts](../../include/resonance/pipeline.hpp) describe borrowed audio views, frame positions, monotonic timing, cancellable inference, and transcript events. [Architecture](../architecture/engine.md) documents planned ownership and data flow.
- [Runtime](../../core/runtime.cpp) validates configuration and uses synchronized stderr logging at the CLI boundary. Filtering is constant time and emitting a message is linear in its length. Logging is intended for control and worker threads.
- The [benchmark environment](../../benchmarks/README.md) uses Python 3.11+ and the standard library initially. The [CI workflow](../../.github/workflows/ci.yml) exercises Debug and Release on macOS and Linux.
- [Runtime tests](../../tests/runtime_test.cpp) cover rejected configuration, severity filtering, and the initial API header. [CLI contract tests](../../tests/cli_contract.cmake) check the default invocation, help, version, and the usage error. Each case verifies its exit code and stdout and stderr.

## Verification and measurement

On Apple Silicon macOS 26.6.2 with Apple Clang 16 and CMake 4.4.4, all five foundation tests passed in Debug and Release. Installing the Release build to a temporary prefix and running the installed CLI printed `Resonance 0.1.0`. Python 3.14 created the standard-library environment. The installed libc++ lacked `osyncstream` and `stop_token`, so the initial API uses a mutex for non-real-time logging and an optional atomic cancellation flag. The GitHub Actions workflow requires a run on GitHub to verify the hosted matrix.

Run the build, CTest, and CLI version commands in the [README](../../README.md). Benchmarking begins with wall-clock model initialization and inference measurements in Stage 2.

## Trade-offs and next stage

The core contracts use owned transcript strings and non-owning audio spans. This supports stable transcript ownership and limits copies at the capture boundary. Logging may allocate as it assembles a line, so the capture path will use counters for diagnostics. Stage 2 adds local model acquisition and a direct WAV transcription path. Its execution will supply the reference against which later streaming and acceleration experiments are compared.
