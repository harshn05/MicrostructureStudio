# Phase 2D Stage 2 — Interleaved serial/OpenMP growth benchmark

**Status:** Implementation and owner-run Windows Release capture are complete in [PR #38](https://github.com/harshn05/MicrostructureStudio/pull/38). The contract test passed, all 1,188 raw observations were independently validated, and results are documented in [the Phase 2D benchmark results report](phase-2d-parallel-growth-benchmark-results.md). The measured candidate did not provide broad speedups; production remains serial. Process-memory and race-detector evidence remain outstanding.  
**Base:** Phase 2D Stage 1 correctness prototype, merged in PR #37.  
**Scope:** Measure complete four-step native simulation workloads using an uninstrumented serial engine and the isolated OpenMP row-parallel engine. Production remains serial.

## 1. Questions

1. Does row-parallel growth improve complete native step time on representative injected and stochastic workloads?
2. How does speedup and parallel efficiency change from 1 to 16 OpenMP threads?
3. At which domain/grain-count combinations does parallel-region overhead outweigh the available row work?
4. Are the results stable when all variants are interleaved in randomized blocks?
5. Does every timed variant continue to produce the exact same simulation state as the serial implementation?

This is a measurement stage, not a production integration proposal. A speedup in an isolated case is insufficient to change the shipped solver.

## 2. Engine isolation and instrumentation boundary

Build two test-only shared libraries from the same native/MicrostructureCore.cpp source and the same Release compiler configuration:

- **Serial baseline:** MicrostructureCorePhase2DSerial, compiled without MICROSTRUCTURECORE_EXPERIMENTAL_PARALLEL.
- **Parallel candidate:** MicrostructureCorePhase2DParallel, compiled with MICROSTRUCTURECORE_EXPERIMENTAL_PARALLEL and linked to OpenMP.

A single benchmark executable loads both libraries dynamically. This allows the six variants to execute in randomized order inside one process, avoiding a separate process launch for each sample. The serial baseline is a genuinely serial build, not an OpenMP build configured to use one worker.

Neither benchmark library defines MICROSTRUCTURECORE_PROFILE. No profile timers or profile counters are enabled in the timed engines. The normal MicrostructureCore shared-library target, UI, C ABI, and production build configuration are not changed by enabling this benchmark option.

The only additional C ABI symbol is a MICROSTRUCTURECORE_TESTING-only bulk state-copy function. It is compiled into the two benchmark-only libraries and copies owner/arrival arrays after a timed run. It is not part of the shipped library or public production API.

## 3. Workload matrix and variants

Use the existing reproducible native workload families:

| Family | Domain sizes | Injected grains / expected nuclei |
|---|---|---|
| Injected | 256², 512², 1024² | 16, 64, 256 |
| Stochastic | 256², 512², 1024² | 4, 16, 64 expected |

This yields 18 workload groups. Each simulation uses seed 12345, four steps of dt = 0.25, and a final simulation time of 1.0. Injected grain coordinates follow the existing deterministic grid placement and use the existing per-grain velocity sequence. Stochastic cases use the existing 35–65 velocity range and a nucleation rate derived from the expected count and domain area over the one-unit sample duration. Actual nucleus counts are recorded.

Compare six variants in every workload group:

- True serial baseline.
- OpenMP candidate at 1, 2, 4, 8, and 16 threads.

The explicit parallel_1 result is retained because it measures OpenMP-region/reduction overhead relative to the true serial baseline.

## 4. Measurement protocol

For every workload group:

- Run 3 warm-up blocks.
- Run 11 measured blocks.
- Execute all six variants once per block.
- Shuffle variant order deterministically within each block using a recorded order seed.
- Record block index and variant order position for every raw sample.
- Verify that the OpenMP runtime creates the requested team sizes before the capture.
- Use std::chrono::steady_clock around only the four ms_step calls.

Simulation creation, parameter setup, deterministic grain injection, state copying, rendering, equality checks, and CSV output are all outside the timed interval. Rendering is used only for post-sample byte-exact validation and is not included in the step timing.

For each block, run the true serial variant and every parallel variant from the same workload definition and seed. After all variants finish, compare every result against that block's serial snapshot:

- final simulation time and coverage, bit-exact;
- nucleus count;
- every owner ID;
- every arrival-time value, bit-exact;
- rendered RGBA bytes, exact.

Only after every variant in the block matches the serial snapshot are its measured rows written to the raw CSV. A mismatch aborts the capture rather than accepting a timing result for a non-equivalent state.

## 5. Raw observations and independent validation

Raw schema: 2D-growth-v1.

The raw file contains 18 workloads × 6 variants × 11 measured blocks = **1,188 observations**. Each row records:

- workload family, size, count/expected count, and seed;
- variant, requested and actual thread count;
- block index, order seed, and order position;
- step count, timestep, elapsed nanoseconds, nanoseconds per step, and step throughput;
- final time, coverage, actual nucleus count, state hash, and state-verification status;
- compiler, compiler version, C++ standard, Release configuration, OS, architecture, hardware thread count, CPU model, machine name, source revision, and OpenMP version.

ValidatePhase2DBenchmarkCsv.py independently checks the schema, metadata consistency, complete workload/variant/block coverage, randomized order-position coverage, thread counts, finite positive timings, derived throughput arithmetic, fixed-seed state reproducibility, and state equality across all variants in every block.

The validator creates a separate summary CSV with 108 rows (18 workloads × 6 variants). For every workload and measured block, paired speedup is:

    serial_elapsed_ns / variant_elapsed_ns

The summary reports median/minimum/maximum/MAD elapsed time, median throughput, median/minimum/maximum/MAD paired speedup, and parallel efficiency (median_speedup / requested_threads). Raw observations remain the primary evidence; summaries are derived and independently reproducible.

## 6. CMD workflow

From repository-root CMD, first run the build and dynamic-loading/state-equivalence contract test only:

    tests\run-native-phase-2d-benchmarks.cmd -ContractOnly

After that passes, start the full Release capture and independent CSV validation:

    tests\run-native-phase-2d-benchmarks.cmd

The runner configures only the opt-in benchmark option and builds the two benchmark libraries plus the benchmark executable. The `-ContractOnly` switch stops after the smoke state-equivalence test; without it, the runner continues through the full interleaved capture and independent validator.

Default build directory: build_phase_2d_benchmark. Output files:

- build_phase_2d_benchmark/phase2d-benchmark-output/phase2d-growth-raw.csv
- build_phase_2d_benchmark/phase2d-benchmark-output/phase2d-growth-summary.csv

The runner rejects non-Release configurations. Both the CMake option and benchmark targets are excluded from normal builds.

## 7. Interpretation and decision rules

- Report all 18 workloads, including small cases that may regress.
- Treat parallel_1 versus serial as the cost of entering the parallel implementation with one worker.
- Compare parallel thread counts against the true serial baseline using paired per-block ratios.
- Do not infer a whole-solver speedup from the Phase 2C.2 isolated kernel results.
- Do not select a production thread count or integrate OpenMP solely from the fastest individual workload.
- If results are noisy, inconsistent, or show broad small-workload regressions, retain the serial implementation and consider whether a later scheduling design is justified.
- No performance conclusion is valid until owner-run Release capture and independent raw-data validation pass.

## 8. Non-goals

- No production solver integration or change to the shipped MicrostructureCore library.
- No changes to grain order, per-pixel arithmetic, tie semantics, nucleation, RNG, growth physics, or rendering.
- No profile instrumentation in the timed engine variants.
- No timing thresholds in the contract test.
- No claim of race-detector or sanitizer coverage from this benchmark stage.
