# Phase 0C: Native Performance Baseline

**Branch:** `phase-0c/performance-baseline`  
**Base commit:** `f2b8214075cbe8f42a516588bf99dd0996134c28`

## Purpose

Record an initial, reproducible performance profile before changing the simulation algorithm. This phase measures the existing production implementation. It does not set machine-independent pass/fail timing thresholds.

## Workloads

The deterministic benchmark runs all combinations of:

- square domains: 256, 512, and 1024 pixels per side;
- injected grain counts: 16, 64, and 256;
- four consecutive 0.25-second simulation steps;
- twenty RGBA renders after the four steps.

The benchmark reports each step duration separately, average render duration, transformed coverage, and estimated storage sizes for the owner/arrival arrays and RGBA output buffer.

The fixed event grid and velocities make the workload repeatable and independent of random nucleation. The benchmark invokes the production `ms_step` and `ms_render_rgba` functions.

## Run on Windows

From the repository root:

```bat
tests\run-native-benchmarks.cmd
```

The runner configures CMake, builds the explicitly requested benchmark executable, and runs the dedicated CTest entry. Benchmark rows are printed as CSV to standard output.

## Interpretation

- Compare timings on the same machine, compiler, build configuration, and power mode.
- The first step may differ from later steps because each step processes a different growth annulus.
- Render time is measured separately from simulation stepping.
- Reported state memory is an estimate for the owner and arrival arrays only. RGBA buffer memory is reported separately. It excludes vector capacity overhead, grain storage, allocator metadata, executable/runtime memory, and UI bitmap storage.
- Coverage and workload geometry are reported to help interpret timing differences.
- Do not compare absolute numbers across different machines as if they were algorithmic improvements.

## Scope

No production algorithm optimization, stochastic model change, or UI change is included. Test-only grain injection is compiled only into the benchmark executable. The shipped shared library and public ABI are unchanged.

The benchmark must be run locally on the target machine before recording a baseline. No timing results are claimed by this document.
