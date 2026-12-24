# Phase 0D: Native Profiling

**Branch:** `phase-0d/native-profiling`  
**Parent:** `phase-0c/performance-baseline`

## Goal

Collect stage-level timing and workload counters for the existing native simulation. This is diagnostic instrumentation, not an optimization.

## Measurements

For each of the nine deterministic workloads (256², 512², 1024² crossed with 16, 64, 256 grains), the profiler performs two warm-up samples and seven measured samples. Each sample starts with a fresh simulation.

It reports median/minimum/maximum for:

- nucleation generation time across four steps;
- grain-growth traversal time across four steps;
- external wall-clock time for those four steps;
- instrumented and external rendering time per frame;
- candidate pixels visited in grain bounding boxes;
- pixels passing the radial annulus test;
- successful ownership updates;
- rendered edge pixels per frame;
- transformed coverage.

The profiling build uses `MICROSTRUCTURECORE_PROFILE`. The instrumentation is compiled only into the standalone profiler executable. The shipped `MicrostructureCore` shared library has no profiling instrumentation or profiling exports.

## Run on Windows

From the repository root:

```bat
tests\run-native-profiling.cmd
```

The script builds a separate Release profiler in `build-native-profiling` and prints CSV-like output to the console.

## Interpretation and limitations

- Use external wall-clock timings from Phase 0C as the clean performance reference. Instrumented timings include measurement overhead.
- Nucleation and growth times are accumulated using coarse stage timers. Growth time includes bounding-box iteration, radial distance checks, square roots, and ownership updates; it does not isolate each instruction-level operation.
- Candidate, annulus, and ownership counters help explain the amount of work. They are counts, not timings.
- Rendering edge counts help quantify boundary work; the render stage timer covers the complete render call.
- This is application-level instrumentation, not a CPU sampling profiler. Use Visual Studio Performance Profiler or Windows Performance Recorder for instruction-level hotspot attribution after these counters identify representative workloads.
- No production algorithm, scientific model, or public ABI change is intended.

No profiler results are claimed until the executable has been built and run locally.
