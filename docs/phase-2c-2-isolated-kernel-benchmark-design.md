# Phase 2C.2 — Isolated arithmetic and ownership kernel benchmarking

**Status:** Implemented, measured and complete in [PR #34](https://github.com/harshn05/MicrostructureStudio/pull/34). See [Phase 2C.2 kernel benchmark results](phase-2c-2-kernel-benchmark-results.md) for the validated capture and interpretation.  
**Design branch:** `phase-2c-2/isolated-kernel-benchmark-design`  
**Scope:** Standalone, benchmark-only C++ kernels. No production solver, C ABI, UI, or simulation-physics changes.

## 1. Context

Phase 2C.1 added opt-in timing and counters to the production row/chord growth loop. The reverse-order Release capture on revision `e1a0d42152c3` validated 126 observations per variant and reported a +3.5% aggregate pooled-median ratio delta. The earlier stochastic 1024²/64 +105.7% outlier did not reproduce when execution order was reversed. The remaining sequential whole-suite timing limitation means small per-workload timing differences must still be treated cautiously.

The production profile can measure grain setup and combined row/chord plus candidate traversal, but it cannot reliably separate distance arithmetic, square-root/arrival calculation, ownership comparison/update, and memory-locality costs. This phase isolates those operations in standalone kernels with fixed, pre-generated inputs.

The purpose is diagnosis, not prediction of whole-solver speedup. A faster microkernel does not by itself justify changing the production solver.

## 2. Questions

1. What is the relative cost of squared-distance arithmetic, square root, and the production arrival-time expression when inputs are already available?
2. How much additional work is associated with the current strict ownership comparison and conditional owner/arrival writes?
3. How sensitive is that ownership kernel to access locality when candidate count, update fraction, and working-set dimensions are controlled?
4. Are observed differences stable across repeated, interleaved measurements, or are they within host/timing noise?
5. Does the evidence identify a worthwhile next experiment, or should the current production row/chord implementation remain unchanged?

## 3. Benchmark families

### 3.1 Geometry and arrival arithmetic

Implement small standalone kernels using pre-generated coordinate and grain-parameter arrays. Preserve the current production expression order for the production-style combined case:

```cpp
const double dx = pixel_x - grain_x;
const double dy = pixel_y - grain_y;
const double distance_squared = dx * dx + dy * dy;
const double arrival_time = birth + std::sqrt(distance_squared) / velocity;
const bool reached_by_observation = arrival_time <= observation_time;
```

Measure the following separately:

- **Squared distance:** `dx * dx + dy * dy`, with runtime input coordinates.
- **Square root:** `std::sqrt(distance_squared)` over pre-generated finite, non-negative values.
- **Arrival transform:** `birth + std::sqrt(distance_squared) / velocity` over pre-generated distances and grain parameters.
- **Combined arithmetic/eligibility:** the complete expression above, including the observation-time comparison.

Each case must consume its results so the compiler cannot remove the work. Use a low-overhead result/checksum strategy and a checksum/control case to expose harness cost. Do not put `volatile` writes or clock reads in the element loop. Report the control separately; do not blindly subtract its timing from a measured kernel.

### 3.2 Ownership comparison and update

Implement the production ownership rule over pre-generated candidate records and separate `owner[]` and `arrival[]` arrays, matching the current structure-of-arrays layout:

```cpp
if (candidate_arrival < arrival[pixel_index])
{
    arrival[pixel_index] = candidate_arrival;
    owner[pixel_index] = candidate_owner;
}
```

Measure:

- **Compare-only control:** load the current arrival and perform the same strict comparison without owner/arrival stores.
- **Compare-and-update:** perform the strict comparison and conditionally update both arrays, as production does.

Control the successful-update fraction at 0%, 25%, 50%, and 100%. Construct the initial arrival values and candidate arrivals outside the timed region so each requested fraction is exact and deterministic. Use unique target indices within a sample so the prescribed update fraction is not changed by earlier candidates in the same pass. Reset mutable arrays before each measured sample, outside the timed region.

The comparison is intended to expose the cost of the conditional update path. It is not a replacement for production grain ordering, impingement, or multi-grain competition.

### 3.3 Memory-access locality

Use the same ownership kernel, candidate count, initial values, and update fraction while changing only the target-index traversal pattern:

- **Contiguous row-major:** consecutive pixel indices.
- **Row-span pattern:** deterministic, increasing row-major indices generated from 2D horizontal spans with gaps between spans. This approximates the locality shape of row/chord candidate traversal without calling or copying production solver code.
- **Permuted row-span:** the exact same row-span index set in a deterministic shuffled order. This is a locality control, not a claim about production access order.

Run domain sizes 256², 512², and 1024². Report the full owner/arrival working-set size, candidate count, touched-index count, access pattern, and update fraction. Do not label a data set as L1/L2/LLC/DRAM-resident: cache capacities and placement vary by processor and runtime state. The permuted case is diagnostic only and must not be presented as a production workload.

The first implementation keeps the current separate owner and arrival arrays. Array-of-structures layouts, cache blocking, SIMD, prefetching, and alternate ownership representations are explicitly deferred.

## 4. Input generation and correctness

- Generate all coordinates, distances, candidate arrivals, owner IDs, row spans, and index permutations before timing.
- Use a fixed, recorded seed (12345) for deterministic input generation. Do not call an RNG, allocate memory, format text, or perform file I/O inside a timed kernel.
- Use finite, valid coordinates, positive velocities, finite arrival times, and in-domain indices. Include boundary and near-zero-distance values in arithmetic correctness tests, but keep pathological inputs out of throughput summaries unless reported as a separate named case.
- Keep input arrays immutable during arithmetic measurements. For ownership measurements, restore the mutable owner/arrival state before each measured pass, outside the timed region.
- Provide a simple scalar reference for every arithmetic and ownership case. Tests must verify arithmetic results/checksums within a documented floating-point tolerance and verify exact owner IDs, arrival values, and successful-update counts for ownership cases.
- Assert that generated index sets are in range, unique where required, and that requested update fractions are met exactly.
- Tests must not assert elapsed-time thresholds. Their purpose is semantic correctness and benchmark-input validity.

The kernels should live under a test/benchmark-only directory (proposed: `tests/kernels/`) and compile independently of `native/MicrostructureCore.cpp`. They must not call the simulation C ABI. This keeps kernel timings isolated from the solver, profile counters, UI, and runtime lifecycle.

## 5. Measurement protocol

Use `std::chrono::steady_clock` around whole kernel batches only. There must be no per-element or per-candidate timers.

For each comparison group (same kernel family, data size, access pattern, and update fraction where applicable):

- Prepare and validate inputs before the measured block.
- Run 3 warm-up blocks.
- Run 11 measured blocks.
- Execute each compared variant once per block.
- Deterministically shuffle variant order within each block using a recorded order seed. This interleaves variants and reduces bias from monotonic changes in CPU frequency, temperature, and background load.
- Restore mutable arrays between measured variants outside the timed region.
- Record the block number and the variant's order position. A raw sample is one timed kernel batch; if a fixed inner repetition count is needed to make a short kernel measurable, select it during an untimed calibration and record it for every sample in that comparison group.

Use identical compiler, Release configuration, floating-point mode, and input data across variants. Do not enable fast-math or change floating-point contraction settings for an individual variant. Report the build/compiler configuration rather than assuming all compilers generate identical instructions.

Report raw elapsed nanoseconds, nanoseconds per candidate, candidates per second, checksum/result validation value, and successful update count where applicable. Summaries must include median, minimum, maximum, and median absolute deviation (MAD). Keep raw samples as the primary evidence.

## 6. Output and metadata

Write a separate, versioned CSV; do not modify the Phase 2C.1 raw schema. Proposed schema identifier: `2C2-kernel-v1`.

Each raw row should identify:

- kernel family and operation variant;
- domain dimensions and candidate count;
- access pattern and requested update fraction, where applicable;
- measured block index and randomized order position;
- inner repetition count, elapsed nanoseconds, normalized time, and throughput;
- checksum/result value and actual successful-update count;
- input-generation seed and order-randomization seed;
- compiler/version, C++ standard, Release configuration, OS, architecture, hardware thread count, CPU/machine identity where available, and source revision.

Include an automatic validator that checks schema, metadata consistency, complete case/block coverage, order-position coverage, finite numeric output, exact update fractions, and summary recomputation from raw observations. Summary records must not silently replace or discard raw observations.

A CMD entry point should invoke the PowerShell runner, following the repository's existing test-runner convention. The runner should configure/build only the opt-in kernel benchmark and correctness-test targets, execute the correctness test, run the Release benchmark, and invoke the CSV validator. The benchmark executable remains excluded from normal builds.

## 7. Proposed implementation layout

- `tests/kernels/KernelBenchmarkKernels.h/.cpp`: pure arithmetic, comparison/update, input generation, and result structures.
- `tests/kernels/KernelBenchmarkTests.cpp`: correctness and input-generation contract tests.
- `tests/kernels/KernelBenchmarkMain.cpp`: standalone benchmark harness and raw CSV export.
- `tests/kernels/ValidateKernelBenchmarkCsv.py`: schema and raw/summary validation.
- `tests/run-native-kernel-benchmarks.ps1` and `tests/run-native-kernel-benchmarks.cmd`: Release build, execution, host metadata, and validation.
- `native/CMakeLists.txt`: opt-in `EXCLUDE_FROM_ALL` executable and CTest target only; do not change the production `MicrostructureCore` target or its compile definitions.

Names and file boundaries may be adjusted during implementation if the same separation and contracts are retained.

## 8. Implementation sequence

1. Add deterministic input generators and scalar reference functions; add tests for coordinates, distances, arrivals, index sets, update fractions, and strict ownership semantics.
2. Implement arithmetic kernels and checksum/control measurements. Verify that each benchmark returns the expected scalar-reference result.
3. Implement compare-only and compare-and-update kernels with the four controlled update fractions.
4. Implement contiguous, row-span, and permuted row-span target-index patterns for the three domain sizes.
5. Add the randomized-block harness, steady-clock batch timing, raw CSV schema, machine/compiler metadata, and independent validator.
6. Add opt-in CMake targets and CMD/PowerShell runner. Confirm normal application/shared-library builds do not include the benchmark.
7. Run correctness tests and the complete Release benchmark locally. Inspect raw observations, medians, MAD, randomized order, and any outliers.
8. Document measured findings and recommend either (a) a separately designed production experiment with correctness/equivalence tests, or (b) no production change.

## 9. Acceptance criteria

- [x] Arithmetic kernels preserve the documented production expression order and pass scalar-reference checks.
- [x] Ownership kernels preserve the strict `candidate_arrival < arrival[pixel_index]` rule and exact owner/arrival updates.
- [x] The 0%, 25%, 50%, and 100% update cases are generated and validated exactly.
- [x] Contiguous, row-span, and permuted patterns use validated in-domain indices and report their working sets.
- [x] All timed inputs are pre-generated; timed regions contain no allocation, RNG, formatting, file I/O, or per-element timers.
- [x] Compared variants are interleaved in deterministic randomized blocks and raw order positions are retained.
- [x] Release metadata and versioned raw observations are exported; the validator independently recomputes summaries.
- [x] Correctness tests are registered with CTest and contain no machine-dependent timing thresholds.
- [x] Benchmark and test targets are opt-in and excluded from normal builds.
- [x] The benchmark compiles independently of the production simulation core and does not change the shipped library or C ABI.
- [x] Results are interpreted as relative kernel evidence only, not as predicted whole-solver speedups.
- [x] No production algorithm, physics, or rendering change is included in this phase.

## 10. Non-goals

- No production solver modifications or direct optimization in this PR.
- No changes to grain nucleation, row/chord geometry, arrival-time formula, ownership/tie semantics, or floating-point operation order.
- No SIMD, OpenMP, multithreading, GPU, spatial index, tile pruning, cache blocking, software prefetch, or altered data layout.
- No end-to-end simulation benchmark or Avalonia/UI measurement.
- No claims that a microbenchmark result guarantees an application-level speedup.

## 11. Local verification

The implementation is available on `main` through [PR #34](https://github.com/harshn05/MicrostructureStudio/pull/34). From a repository-root CMD session, run:

```cmd
tests\run-native-kernel-benchmarks.cmd
```

The runner configures/builds the focused kernel test and benchmark targets, executes CTest, captures the Release matrix, and validates the raw CSV. The reviewed outputs are:

```text
build_msvc\kernel-benchmark-output\kernel-benchmark-raw.csv
build_msvc\kernel-benchmark-output\kernel-benchmark-summary.csv
```

The raw and summary outputs are the primary measurement evidence. Retain the full runner console transcript with future captures for a complete verification archive.

## 12. Results

See [Phase 2C.2 kernel benchmark results](phase-2c-2-kernel-benchmark-results.md) for the machine/compiler metadata, validated sample counts, median/MAD tables, locality observations, and limitations. The results are diagnostic microbenchmark evidence only; no production algorithm or physics change is warranted by this capture alone.
