# Resonance

Resonance is an on-device speech recognition engine under development. The project targets Apple Silicon macOS with a portable C++20 core. Its goal is to turn local model predictions into a live transcript through custom audio processing, transcript reconciliation, and adaptive inference scheduling.

## Build and test

Install a C++20 toolchain, CMake 3.24 or later, and Python 3.11 or later for benchmark tooling. On macOS the Xcode Command Line Tools provide the C++ compiler.

```sh
cmake --preset dev
cmake --build --preset dev --parallel
ctest --preset dev
./build/dev/resonance --version
```

The `release` preset builds with optimizations. See the [roadmap](ROADMAP.md) for the status of each milestone and the [architecture](docs/architecture/engine.md) for component contracts.
