# Phase 2D — Deterministic row-parallel growth experiment

**Status:** Stage 1 correctness prototype was merged in [PR #37](https://github.com/harshn05/MicrostructureStudio/pull/37) on 2026-12-26 after owner-run Windows Release validation passed. Stage 2 serial/OpenMP performance benchmark protocol is documented in [the Stage 2 design](phase-2d-parallel-growth-benchmark-design.md); owner-run benchmark validation and capture are pending. The production solver remains unchanged.  
**Scope:** Evaluate an opt-in row-parallel implementation of the existing grain-growth traversal while retaining serial grain order and exact per-pixel ownership semantics.

## 1. Evidence and motivation

Phase 2C.1 production profiling and Phase 2C.2 isolated kernel measurements are complete.

The Phase 2C.1 reverse-order Release capture used MSVC 19.52 on an Intel Core i7-10875H with 16 logical processors. It covered 18 workloads with seven measured samples each. The aggregate ratio of pooled medians between the baseline and profile-enabled variants was +3.5%; individual workload differences ranged from -10.6% to +41.8%. This is descriptive evidence from sequential whole-suite captures, not a fully calibrated instrumentation-overhead estimate.

Two representative instrumented stage measurements show where the existing solver spends time:

| Workload | Growth-stage median | Row/chord + candidate traversal | Grain setup | Nucleation |
|---|---:|---:|---:|---:|
| Injected 1024², 256 grains | 1.885 ms | 1.832 ms | 0.021 ms | 0.000 ms |
| Stochastic 1024², expected 64 (55 actual nuclei) | 0.969 ms | 0.961 ms | 0.003 ms | 0.015 ms |

The traversal interval is approximately 97% and 99% of the measured growth-stage time in these two workloads, respectively. The absolute timings are profile-build measurements and should not be treated as exact uninstrumented stage costs. However, the gap is large enough to identify growth traversal as the next area worth investigating; grain setup and nucleation are not the primary costs in these examples.

Phase 2C.2 also found that permuting a row-span candidate index set can make its isolated ownership kernel about four times slower than ordered row-span access at 1024². The production implementation traverses rows and then increasing x positions, so the shuffled microbenchmark is a diagnostic control, not a representation of production access order. The ordered row-span results do not justify changing the owner/arrival data layout.

Detailed evidence:
- [Phase 2C.1 production profiling design and results](phase-2c-1-production-growth-profiling-design.md)
- [Phase 2C.2 isolated kernel benchmark results](phase-2c-2-kernel-benchmark-results.md)

## 2. Hypothesis

For one grain, each y iteration processes a distinct image row and therefore a disjoint interval of pixel indices. The current algorithm processes grains in ascending grain-ID order. A test-only implementation may be able to parallelize the y-row loop for the current grain, then complete that grain before moving to the next grain.

This may accelerate the dominant growth traversal while retaining the existing per-pixel order of grain evaluations. It is a hypothesis to test, not an assumption that OpenMP will improve performance. Small row ranges and repeated synchronization can cost more than the available parallel work.

## 3. Correctness argument and shared state

The current pixel index is calculated as:

```cpp
const std::size_t pixel = static_cast<std::size_t>(y) * w + x;
```

For a fixed grain, distinct y values produce disjoint pixel-index ranges. The x loop for one y value is owned by one worker. Therefore, workers processing different rows of the same grain do not write the same `owner[pixel]` or `arrival[pixel]` elements.

The following constraints are mandatory:

1. **Grain order remains serial and unchanged.** Grain IDs must be processed in the same order as the current implementation. A barrier must complete all rows for grain i before grain i+1 starts. Do not parallelize the outer grain loop.
2. **Per-pixel arithmetic remains unchanged.** Preserve the current expression order for dx, dy, squared distance, square root, arrival time, observation-time rejection and the strict `arrivalTime < arrival[pixel]` comparison.
3. **Tie behaviour remains unchanged.** Because grains are still visited serially in the same order, equal-arrival candidates encounter each pixel in the same sequence. The strict comparison must not be changed to less-than-or-equal.
4. **The transformed-pixel count needs a reduction.** `transformedPixels` is shared mutable state. Replace the inner shared increment in the experimental path with a per-worker or per-row local count, then add the reduced count once after all rows of the grain complete. Do not use an unsynchronized shared increment.
5. **Profile counters need reductions too.** If profiling is enabled in a diagnostic build, row/candidate/arrival/ownership counters must be accumulated privately and combined after the parallel row loop. Do not increment shared profile fields from parallel workers.
6. **Grain data is read-only during the row loop.** Nucleation, RNG use, grain-vector mutation, time updates and rendering remain outside the parallel region.
7. **No overlapping simulation calls.** The current simulation handle remains exclusively owned by its existing caller/worker. This design parallelizes work inside one native step; it does not make the C ABI handle concurrently callable.

The first prototype should favour a simple static row schedule. Any more complex scheduling or persistent worker-region design requires measurements showing that the simpler version is limited by scheduling/barrier overhead.

## 4. Experimental implementation boundary

The first implementation must be an opt-in experimental target compiled separately from the shipped `MicrostructureCore` library.

- Keep the default shared-library target serial and unchanged.
- Do not make OpenMP a mandatory dependency for the normal application build.
- Discover OpenMP only for the explicit experimental build. If the selected compiler/toolchain cannot provide it, the experimental configure step should report a clear unsupported-toolchain result without breaking normal builds.
- Keep the public C ABI, managed UI, run-record format and simulation physics unchanged.
- Do not merge an experimental parallel path into the production library as part of the prototype.
- Include a true serial reference path in the benchmark harness, so the one-thread result is not merely a parallel region configured with one worker.

The first pass should evaluate OpenMP row work-sharing because it is the smallest candidate consistent with the existing roadmap. A portable alternative may be considered later only if toolchain support or measurements justify it.

## 5. Correctness verification

The parallel candidate must be compared against the existing serial reference using complete simulation state, not only coverage or rendered screenshots.

Required deterministic tests:

- Exact equality of every owner ID and arrival-time value after each step.
- Exact equality of transformed-pixel count, nucleus count, coverage and final time.
- Byte-exact rendered output for identical states.
- Fixed-seed reproducibility across repeated runs and across timestep partitions already covered by the serial test suite.
- Overlapping grains, equal-arrival/tie cases, subpixel centres, domain boundaries, narrow radii, empty row spans and rows rejected by the vertical-distance test.
- Workloads with many grains and workloads where most grains have only a few eligible rows.
- Repeated runs at each supported thread count.

The test suite must contain no elapsed-time pass/fail thresholds. Where the toolchain supports a race detector or thread sanitizer for the experimental target, run it as additional evidence; lack of sanitizer support must be recorded rather than silently treated as a pass.

## 6. Performance protocol

Use uninstrumented Release builds for the primary timing comparison. The profile-enabled binary is for counters and diagnostics, not for deciding the absolute speedup.

### Workload matrix

Begin with the existing reproducible workload families:

- Injected grains at 256², 512² and 1024² with 16, 64 and 256 grains.
- Stochastic workloads at 256², 512² and 1024² with expected counts 4, 16 and 64; record actual nucleus counts.
- Fixed seed 12345, four simulation steps per sample and the existing `dt = 0.25` sequence.
- Keep rendering measurements separate from the native step measurements.

### Thread counts and repetitions

- Serial baseline.
- Parallel candidate at 1, 2, 4, 8 and 16 threads, subject to available hardware.
- At least 3 warm-up samples and 11 measured blocks per comparison group.
- Randomize variant order within each measured block and retain the order seed/position in raw output.
- Restore identical initial state before each variant. Keep setup, input injection, output validation and CSV I/O outside the timed interval.
- Measure the complete four-step workload with a monotonic clock. Do not add per-row or per-pixel timers.

Report raw elapsed times, medians, minimum, maximum, MAD, speedup relative to the serial baseline, parallel efficiency, actual nucleus count, and machine/compiler/thread metadata. Preserve raw observations and validate the summary from them.

Include small workloads to expose parallel overhead, not only the largest workloads. A speedup on one large synthetic case is not sufficient if normal workloads regress substantially.

## 7. Acceptance criteria

- [ ] Experimental parallel target is opt-in and excluded from normal builds.
- [ ] Default production library, C ABI, UI and model remain unchanged.
- [ ] Outer grain order and per-pixel arithmetic/strict ownership semantics remain unchanged.
- [ ] Shared transformed-pixel and profiling counters use correct reductions.
- [ ] Complete owner and arrival state match the serial reference exactly for all deterministic tests.
- [ ] Repeated fixed-seed output is deterministic for all tested thread counts.
- [ ] No data races are detected; available sanitizer results are recorded.
- [ ] Benchmark variants are interleaved and raw observations are independently validated.
- [ ] Scaling, efficiency, synchronization overhead and small-workload regressions are reported.
- [ ] A production change is proposed only if correctness is exact and improvements are repeatable on representative workloads.

## 8. Non-goals

- No parallelization of the outer grain loop.
- No changes to nucleation, RNG ordering, growth physics, pixel-centre conventions, row/chord bounds, arrival-time expression, or ownership tie semantics.
- No owner/arrival array layout changes, spatial indexing, tile pruning, SIMD, GPU, or renderer parallelization.
- No changes to the production shared library or managed worker lifecycle.
- No claim that a 16-thread machine will yield 16× speedup.

## 9. Implementation sequence

1. Add an isolated experimental parallel-growth implementation and a serial comparison path.
2. Add deterministic full-state equivalence tests, including the transformed-pixel reduction.
3. Build only the opt-in experimental target with OpenMP available; verify the normal build remains independent of OpenMP.
4. Run correctness tests at 1, 2, 4, 8 and 16 threads.
5. Capture interleaved uninstrumented Release timings over the workload matrix.
6. Review scaling, efficiency, small-workload overhead, and raw-data validation.
7. Decide whether to reject the prototype, refine the scheduling strategy, or propose a separate production integration PR.

**Decision rule:** Phase 2D is an experiment, not a commitment to parallelize the shipped solver. If exact equivalence is not maintained or representative workloads do not show repeatable benefit, retain the serial implementation.

## 10. Stage 1 implementation and local verification

The first opt-in implementation is isolated behind `MS_ENABLE_PHASE_2D_EXPERIMENT=ON` and the compile definition `MICROSTRUCTURECORE_EXPERIMENTAL_PARALLEL`. It compiles a separate standalone test executable from the native implementation and deterministic-reference tests. The normal `MicrostructureCore` shared-library target does not link OpenMP or define the experimental macro.

The prototype parallelizes only the y-row loop for the current grain with a static schedule. The outer grain loop remains serial. Newly transformed pixels and all profile counters updated from the row loop use OpenMP reductions. The experiment target also enables the existing profile test API so reduction counts can be compared directly with a one-thread run.

The correctness suite checks owner IDs, exact arrival values, transformed-pixel count and coverage after every simulation step against the exhaustive reference solver. It repeats deterministic cases at 1, 2, 4, 8 and 16 threads, checks the actual OpenMP team size, compares fixed-seed stochastic output across thread counts, and compares row-loop profile counters against a one-thread capture. It does not impose elapsed-time thresholds.

Run from repository-root CMD:

```cmd
tests\run-native-phase-2d-experiment.cmd
```

The runner configures the opt-in target, builds the normal serial library and both serial/experimental correctness executables, then runs:

- `MicrostructureCore.DeterministicReference`
- `MicrostructureCore.Phase2DParallelReference`

Owner-run Windows Release validation passed on 2026-12-26 with MSVC 19.52.37029.0 and OpenMP enabled. The serial `MicrostructureCore.DeterministicReference` test passed (1/1), and the parallel `MicrostructureCore.Phase2DParallelReference` test passed (1/1). The normal shared library, serial test executable, parallel test executable, and C ABI header check all built successfully. This stage establishes correctness only; no performance result or production integration is claimed. Sanitizer/race-detector validation has not been performed.

## 11. Performance-stage entry criteria

Stage 1 correctness was confirmed by owner-run Windows Release validation and merged in PR #37. Stage 2 is specified separately in [the Phase 2D Stage 2 benchmark design](phase-2d-parallel-growth-benchmark-design.md). It compares a true serial library against the uninstrumented OpenMP candidate using the same seeded workloads, randomized interleaved blocks, full-state post-sample verification, raw observations, and 1/2/4/8/16-thread variants. No performance result or production integration is implied by the benchmark implementation itself.
