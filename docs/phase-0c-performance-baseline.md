# Phase 0C: Native Performance Baseline

**Branch:** `phase-0c/performance-baseline`  
**Base commit:** `f2b8214075cbe8f42a516588bf99dd0996134c28`

## Purpose

Establish a repeatable performance profile before changing the simulation algorithm. The initial one-pass benchmark is retained in the conversation as preliminary evidence. This runner now performs warm-up and repeated independent measurements.

## Workloads and measurement protocol

The deterministic benchmark runs all combinations of:

- square domains: 256, 512, and 1024 pixels per side;
- injected grain counts: 16, 64, and 256;
- two complete warm-up runs per workload;
- seven measured runs per workload, each using a newly created simulation;
- four consecutive 0.25-second simulation steps per run;
- five unmeasured render warm-up calls and thirty measured renders per run.

The fixed event grid, birth times, and velocities make each run repeatable and independent of random nucleation. Every measured run starts from a fresh simulation. Step timings are recorded separately for each of the four steps. Rendering is measured after the four steps and reported separately.

For each step and render workload, the CSV reports median, minimum, and maximum across the seven measured runs. It also reports the warm-up and measured run counts, estimated owner/arrival storage, RGBA buffer size, and median transformed coverage.

Metadata rows report compiler identity, C++ language mode, and hardware concurrency. The Windows runner also prints the processor model and installed physical memory before running CTest.

## Run on Windows

From the repository root:

```bat
tests\run-native-benchmarks.cmd
```

The runner configures CMake, builds the explicitly requested benchmark executable, and invokes the dedicated CTest entry with verbose output so the CSV remains visible.

## Interpretation

- Compare results only on the same machine, compiler, build configuration, and power mode.
- Median is the primary comparison statistic. Min/max show observed spread, not a confidence interval.
- The first through fourth step timings represent successive growth intervals in one simulation; each repetition starts from a fresh simulation.
- Render timing is measured separately from simulation stepping.
- Reported state memory estimates only the owner and arrival arrays. RGBA buffer memory is reported separately. These estimates exclude vector capacity overhead, grain storage, allocator metadata, executable/runtime memory, and UI bitmap storage.
- Coverage helps verify that workload runs reached comparable states.
- Avoid comparing absolute timings across different machines as if they were algorithmic improvements.

## Scope

No production algorithm optimization, stochastic model change, or UI change is included. Test-only grain injection is compiled only into the benchmark executable. The shipped shared library and public ABI are unchanged.

The repeated benchmark must be run locally before recording a final baseline. This document intentionally contains no claimed timing results.
