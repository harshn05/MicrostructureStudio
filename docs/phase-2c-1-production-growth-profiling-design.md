# Phase 2C.1 — Production row/chord growth profiling design

**Status:** Implementation in progress  
**Branch:** `phase-2c/production-growth-profiling-design`  
**Scope:** Opt-in native profiling only. The production growth algorithm and shipped library remain unchanged.

## 1. Context and motivation

The production growth loop already uses a conservative row-wise chord to reduce candidate pixels relative to the rectangular grain bounding box. The existing profiler reports total nucleation/growth/render time and aggregate counters:

- bounding-box pixels,
- row-scan pixels,
- pixels passing the exact circle-distance test (annulus pixels),
- successful ownership updates.

The previous Phase 2C tile-pruning prototype preserved exact owner/arrival results in all 27 tested workload configurations, but every tested tile size was slower than the production row/chord implementation. The prototype is therefore rejected for production integration. Further acceleration must start from evidence about the existing production path.

## 2. Questions this profiling work must answer

1. How much growth time is spent setting up each grain's bounding box?
2. How much is spent computing row geometry and conservative chord bounds?
3. How much work is performed in the row-scan candidate loop, and how many candidates survive the exact distance test?
4. Of those candidates, how many require arrival-time evaluation, and how many update ownership?
5. Is the observed cost primarily arithmetic (including square roots), branch/control flow, or memory traffic to the arrival/owner arrays?
6. How much does profiling instrumentation perturb the measured workload?

The profiler must be able to conclude that the evidence is insufficient or that no further optimization is justified.

## 3. Measurement strategy

Use two layers. Do not put a `steady_clock` timer around each pixel. Per-pixel timers would dominate the operations being measured and distort the result.

### Layer A — Coarse production-loop stage timing and exact counters

Add opt-in profile fields, compiled only for `MicrostructureCoreProfiler`, for the following stages:

| Stage | Timing boundary | Associated counters |
|---|---|---|
| Grain setup | Per eligible grain, bounding-box coordinate and radius setup | grains visited, grains skipped because observation time precedes birth, non-empty bounding boxes |
| Row/chord traversal | Per row, row geometry, square-root half-width and conservative chord-bound calculation | rows visited, rows rejected by vertical-distance check, rows with non-empty candidate spans |
| Candidate processing | Sum of timers around each non-empty row candidate loop, accumulated per grain | candidate pixels visited, exact-distance hits, arrival evaluations, ownership comparisons, successful updates |
| Existing total growth | Existing outer growth-stage timer | Retain as the authoritative instrumented growth total |

Timing boundaries should be coarse enough to avoid timer calls per pixel. Candidate counters may be incremented inside the loop because they are simple integer operations, but their perturbation must be evaluated.

The grain-setup timer and combined growth-traversal timer are disjoint intervals within the existing growth timer. The combined traversal timer is taken once per eligible grain. There are no per-row, per-span or per-pixel timer calls. Do not sum the stage totals with nucleation or render timings.

### Layer B — Controlled kernel experiments if Layer A leaves ambiguity

If the coarse profile shows candidate processing dominates but cannot distinguish arithmetic from memory effects, add a separate benchmark-only kernel experiment. It must use immutable, pre-generated inputs and compare carefully isolated variants:

- distance/arrival arithmetic on preloaded coordinates and grain parameters;
- square-root and arrival evaluation on a fixed set of distance values;
- owner/arrival comparison and update over pre-generated arrays with controlled hit/update ratios;
- sequential versus representative access patterns only where those patterns match the production loop.

These are microbenchmarks, not replacements for the production solver. Keep their input generation outside the timed region, use warmups and repeated measurements, and report compiler/build metadata. Do not infer whole-solver speedup directly from a microbenchmark.

## 4. Required counters and reconciliation

Preserve the existing counters and add only those needed to answer the questions above. The intended relationships for one profiling sample are:

- `row_scan_pixels` equals candidate pixels entering the inner `x` loop.
- `annulus_pixels` counts candidates passing the exact squared-distance rejection.
- `arrival_evaluations` counts candidates for which arrival time is calculated after the exact-distance test.
- `ownership_comparisons` counts arrival values compared against the stored arrival field.
- `ownership_updates` counts strict successful `arrivalTime < arrival[pixel]` updates.

For the current algorithm, ownership comparisons may be fewer than arrival evaluations: an exact-distance hit is evaluated for arrival, but a candidate whose calculated arrival exceeds the observation time is skipped before reading the owner/arrival arrays. Therefore `ownership_comparisons <= arrival_evaluations <= annulus_pixels <= row_scan_pixels`; successful updates cannot exceed ownership comparisons. Tests must assert these inequalities rather than equality.

Bounding-box and row-scan counters retain their existing meanings. Do not rename or silently redefine existing CSV columns.

## 5. Correctness and perturbation controls

- The production arithmetic expression order, loop order, branch conditions, and strict ownership comparison must not change.
- Instrumentation must be guarded by `MICROSTRUCTURECORE_PROFILE` and remain absent from the normal shared-library target.
- Profile and non-profile builds must produce identical final owner IDs, arrival values, coverage and grain counts for the same deterministic workloads. Use the existing test seam/reference facilities where practical.
- Add tests for counter relationships and zero-work cases; do not test elapsed-time thresholds.
- Compare the profiler's external wall-clock step time with its instrumented growth-stage totals. Record the difference rather than assuming instrumentation is free.
- Where feasible, run the same fixed workload through a non-instrumented benchmark build to estimate the aggregate profiler perturbation.
- Never subtract nested timer totals or describe overlapping stage times as additive.

## 6. Workloads and protocol

Retain the existing native profiler workload matrix unless a specific additional case is justified:

- Injected grains: 256², 512² and 1024² with 16, 64 and 256 grains.
- Stochastic nucleation: 256², 512² and 1024² with expected nuclei 4, 16 and 64.
- Fixed seed 12345.
- Two warmup runs and seven measured runs.
- Four simulation steps per sample, each with `dt = 0.25`.
- Existing render measurements remain separate from growth profiling.

Report median, minimum, maximum and preferably MAD for timings and counters where repeated observations are meaningful. Keep workload outcomes (actual stochastic nucleus count) visible rather than treating expected nuclei as a forced count.

## 7. Output format and metadata

Prefer extending the existing profiler CSV in a backward-conscious way, or add a separate clearly versioned stage-profile CSV if changing the existing schema would make parsing ambiguous.

Every output must identify:

- workload type, resolution, injected grain count or expected stochastic nuclei;
- seed, warmups, measured repetitions and steps per sample;
- compiler/version, build configuration, architecture and hardware thread count;
- CPU model and OS where available;
- source revision where available;
- profiling schema/version.

Raw observations should be retained alongside summaries. Do not publish a single median without its spread or raw data.

## 8. Acceptance criteria

- [ ] Stage boundaries and counter meanings are documented and unambiguous.
- [ ] Existing counters retain their current definitions.
- [ ] New counters reconcile with the production loop and have automated tests.
- [ ] No per-pixel wall-clock timer is introduced.
- [ ] Profile instrumentation remains opt-in and absent from the shipped shared library.
- [ ] Profile and non-profile builds preserve identical deterministic simulation results.
- [ ] Instrumentation overhead is measured and reported.
- [ ] Existing fixed-seed workload matrix remains reproducible.
- [ ] Findings identify a measured bottleneck or explicitly recommend no further optimization.
- [ ] No production algorithm change is included in this milestone.

## 9. Non-goals

This design does not authorize tile pruning, spatial indexing, SIMD, OpenMP, parallel execution, physics changes, altered floating-point evaluation, or changes to rendering. Any such work requires a separate evidence-backed design and correctness/benchmark plan.

## 10. Proposed implementation sequence

1. Review and approve this measurement contract.
2. Add profile-only stage fields and coarse timing boundaries without changing production calculations.
3. Add counter reconciliation and deterministic equivalence tests.
4. Extend the profiler output and validator with a versioned schema.
5. Run the fixed workload matrix and quantify instrumentation overhead.
6. If necessary, add isolated kernel benchmarks to distinguish arithmetic from memory costs.
7. Document results and propose the next optimization only after reviewing the evidence.

## 11. Initial implementation notes

The implementation branch adds these profile-only fields:

- Grain setup: grains visited, grains skipped before birth, non-empty bounding boxes, bounding-box pixels and setup nanoseconds.
- Combined growth traversal: rows visited, vertically rejected rows, non-empty candidate spans, row-scan candidates, exact-distance hits, arrival evaluations, ownership comparisons, successful updates and combined traversal nanoseconds.

The growth-traversal timer is taken twice per eligible grain, once immediately before row traversal and once after it completes. It combines row/chord calculations and candidate processing. Per-row, per-span and per-pixel clock reads have been removed. Grain setup remains separately timed per eligible grain. Detailed counters are accumulated in grain-local uint64_t variables and added to MS_ProfileMetrics after the grain's traversal. This preserves the counters' definitions while avoiding repeated writes to the profile structure inside row and candidate loops.

The profile-enabled deterministic-reference executable runs the same reference comparisons as the ordinary native test executable. This directly checks that adding the instrumentation does not change owners, arrival values, coverage, event reproducibility or rendered output.

A second profiler executable compiles the same workload harness without `MICROSTRUCTURECORE_PROFILE`. The profiling runner executes both binaries over the same seeded workload matrix. Compare their external step and render timings to estimate instrumentation perturbation. The instrumented run also reports the internal stage timings and candidate counters.

### Local verification

Build and run the profile-enabled deterministic reference suite:

```cmd
cmake --build build_msvc --config Release --target MicrostructureCoreProfileTests
ctest --test-dir build_msvc -C Release -R "MicrostructureCore.ProfileDeterministicReference" -V
```

Run the matched uninstrumented/instrumented workload matrix:

```cmd
tests\\run-native-profiling.cmd
```

The profiling runner builds both `MicrostructureCoreProfilerBaseline` and `MicrostructureCoreProfiler`. By default it runs baseline first; pass `-InstrumentedFirst` to reverse the order while retaining the same output file names and validator. It reports CPU and memory context; the profiler output reports compiler, build configuration, source revision, hardware thread count, seed/workload protocol and profiling schema.

The profiler now writes versioned per-run raw observations to separate baseline and instrumented CSV files. Each file contains 126 rows (18 workloads × 7 measured runs), with schema, instrumentation mode, build configuration, source revision, compiler, hardware thread count, seed and run protocol repeated on each row. The runner invokes `tests/profiling/ValidateNativeProfilingCsv.py` after both captures; it checks schema, metadata consistency, Release configuration, complete workload coverage, run indices, finite numeric values and paired baseline/instrumented metadata, then reports per-workload external-step medians and instrumentation overhead.

Raw outputs are written under `<build-directory>/profiling-output/` as `baseline-raw.csv` and `instrumented-raw.csv`. CPU model and installed physical memory are printed by the runner. The existing console summary remains available. Raw CSVs are the primary retained observations; summary values are derived from the seven measured runs.

## 12. Release verification results

Verified locally by the repository owner on the Release configuration, source revision `87f729cbc48a`, MSVC 19.52, Intel Core i7-10875H @ 2.30 GHz, 16 logical processors and 31.81 GiB installed physical memory. The runner completed both baseline and instrumented captures and the automatic validator passed.

- 18 workloads × 7 measured runs = 126 raw observations in each CSV.
- Both CSVs report Release, seed 12345, two warmups, four steps per sample, 30 render iterations, and the same source revision/compiler/hardware-thread metadata.
- The validator confirmed schema, metadata consistency, finite numeric fields, complete workload coverage, and run indices 1–7.
- Per-workload external-step median overhead ranged from +23.8% to +151.9%.
- The validator's aggregate ratio of medians across all 126 observations was +87.3%. This is a descriptive aggregate, not a paired per-workload statistic.

Selected Release external-step medians (ms per four-step sample):

| Workload | Baseline | Instrumented | Overhead |
|---|---:|---:|---:|
| Injected 256², 16 grains | 0.1433 | 0.2493 | +74.0% |
| Injected 256², 64 grains | 0.5057 | 1.0492 | +107.5% |
| Injected 256², 256 grains | 1.6431 | 4.1385 | +151.9% |
| Injected 512², 256 grains | 2.0426 | 3.4598 | +69.4% |
| Injected 1024², 256 grains | 1.9654 | 3.4529 | +75.7% |
| Stochastic 1024², 64 nuclei | 1.2089 | 1.4963 | +23.8% |

For injected 1024² / 256 grains, the instrumented medians were approximately 0.022 ms grain setup and 2.724 ms combined row/chord plus candidate traversal, against 3.453 ms external step time. Candidate processing is the largest measured instrumented stage, but these internal stage proportions must be treated as diagnostic only: the instrumentation increases external step time substantially. The per-row and per-nonempty-span clock reads are a likely contributor to this perturbation.

**Conclusion:** profiling and raw-data validation are operational, and counter observations provide a useful workload map. However, the current timer placement perturbs execution too heavily for confident attribution of absolute production-stage costs. Do not select or implement a production optimization from these timings. The next profiling task should reduce timer-call overhead (for example, coarser/batched timing while retaining the counters), then repeat the Release comparison. Production solver code remains unchanged.


## 13. Lower-overhead timing revision

The follow-up implementation removes clock reads from the row loop and candidate spans. `growth_traversal_nanoseconds` measures combined row/chord and candidate traversal with two clock reads per eligible grain. All existing row, candidate, arrival and ownership counters remain intact. The raw CSV schema is versioned as `2C1-raw-v2`; old v1 files are rejected because timing semantics differ. The combined interval does not separately measure row geometry versus candidate processing. Finer attribution, if needed, belongs in isolated kernel experiments.


## 14. Batched counter accumulation

After the first per-grain timing revision, paired Release measurements still showed a 26.1% aggregate ratio delta between instrumented and uninstrumented external-step medians. The detailed counters were still incrementing fields in MS_ProfileMetrics from inside the row and candidate loops.

The follow-up implementation now accumulates these counters locally for each eligible grain:

- rows visited;
- rows rejected by the vertical-distance test;
- rows with candidate spans;
- row-scan pixels;
- exact-distance hits (annulus_pixels);
- arrival evaluations;
- ownership comparisons;
- successful ownership updates.

At the end of each grain traversal, the local totals are added to the corresponding profile fields once. The counter definitions and CSV schema remain unchanged (2C1-raw-v2). Grain-level counters and timing fields retain their existing boundaries. No solver expression, loop order, branch, ownership comparison or production-build code is intentionally changed.

The next required check is a fresh Release build, deterministic-reference test and paired baseline/instrumented capture. The previous 26.1% result predates this batching change and must not be presented as the overhead of the current revision.


## 15. Execution-order confound check

The first batched-counter Release capture (source revision \`836d1e78d7da\`) validated 126 rows in each CSV, with matching metadata and deterministic workload outcomes. Its aggregate observation-median ratio delta was +9.3%.

One workload, stochastic 1024² with an expected 64 nuclei, showed +105.7% median external-step overhead (0.9386 ms baseline, 1.9305 ms instrumented). Its final outcomes matched across builds (55 nuclei and 0.117 coverage). Within the instrumented capture, the counters were stable across all seven measured runs: 126 grains visited, 4,839 rows visited, 214,692 row-scan pixels, 198,942 annulus pixels and 124,048 ownership updates. However, instrumented external-step observations rose from 1.2589–1.5704 ms in measured runs 1–3 to 1.9305–2.0694 ms in runs 4–7. The instrumented run-index/time correlation is strongly positive (approximately 0.86).

The runner currently executes the complete baseline workload matrix and then the complete instrumented matrix. Therefore run indices are not temporally paired, and the comparison is exposed to run-order, thermal/power-state and background-load effects. The CSV evidence does not establish which of those effects caused this particular rise. The +105.7% result must not be attributed to counter overhead without a reversed-order check.

The runner now accepts \`-InstrumentedFirst\`. Repeat the Release capture with the reverse order and compare the same workload's seven raw observations, medians and run-index trend against the already retained baseline-first capture. If the high timings follow whichever executable runs second, host-state/order bias is implicated. If the instrumented workload remains substantially slower when it runs first as well, the remaining difference is more consistent with instrumentation cost or a build-specific effect. This whole-suite reversal is a diagnostic check, not a replacement for fully interleaved paired sampling.

No production solver changes are indicated by this investigation.


## 16. Reverse-order Release verification

The reverse-order capture was completed by the repository owner on source revision \`e1a0d42152c3\`, MSVC 19.52, Release, Intel Core i7-10875H, 16 logical processors and 31.81 GiB installed physical memory. Instrumented workloads ran first, followed by the uninstrumented baseline workloads.

Both CSVs contain 126 raw observations (18 workloads × 7 runs), use schema \`2C1-raw-v2\`, and have matching source revision, compiler, configuration, seed and run-protocol metadata. The validator completed successfully. Coverage and final nucleus-count outcomes match between baseline and instrumented variants for all workload/run pairs.

For stochastic 1024² / expected 64 nuclei, the earlier baseline-first capture showed +105.7% median external-step overhead (0.9386 ms baseline, 1.9305 ms instrumented). In the reverse-order capture:

| Measurement | Baseline (second executable) | Instrumented (first executable) |
|---|---:|---:|
| External-step median | 0.9853 ms | 0.9840 ms |
| Minimum–maximum | 0.9070–1.2345 ms | 0.9531–1.3223 ms |

The new median difference is -0.1%. The previous progressive increase in instrumented run indices 4–7 did not recur: the reverse-order instrumented series had a first-three median of 1.1551 ms and last-four median of 0.9676 ms. The baseline series, which ran second, also showed no comparable directional rise (first-three median 0.9853 ms; last-four median 0.9915 ms).

Across all 126 observations, the validator's aggregate ratio of pooled medians is +3.5% (baseline 0.33035 ms, instrumented 0.34195 ms). Individual workload median differences range from -10.6% to +41.8%, including large percentages for very short workloads where small absolute timing fluctuations have a large relative effect.

**Interpretation:** The +105.7% stochastic outlier is not reproducible in the reverse-order capture and should not be attributed to instrumentation. The evidence is consistent with transient host/run-order variability in the earlier capture, but it does not isolate the exact cause. The +3.5% aggregate result is a useful low-overhead indication for this capture, not a fully calibrated instrumentation-overhead estimate: the runner still executes each complete variant sequentially rather than interleaving matching workload repetitions.

No production solver changes are indicated. Before using small per-workload timing differences to select an optimization, a future benchmark revision should interleave baseline and instrumented repetitions (or otherwise randomize order) and retain the raw order metadata.
