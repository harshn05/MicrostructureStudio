# Phase 2D — Serial/OpenMP growth benchmark results

**Status:** Owner-run Windows Release capture and independent raw-data validation completed on 2026-12-26. The experimental implementation remains test-only; the production solver remains serial.

## Executive summary

The Phase 2D row-parallel candidate is exactly state-equivalent to the true serial implementation across all measured workload blocks, but it does **not** provide a general performance improvement on the tested machine.

- 18 workloads: injected and stochastic, 256²/512²/1024².
- 6 variants per workload: true serial and OpenMP at 1/2/4/8/16 threads.
- 3 warm-up blocks and 11 measured blocks per workload/variant.
- 1,188 raw observations and 108 independently derived summary rows.
- All 198 measured blocks contained the complete randomized variant set and passed exact serial/parallel state verification.
- Across the 18 workload-level median paired speedups, the median was below 1.0 at every OpenMP thread count. The 16-thread variant was slower in every workload.
- A few 2-thread and 4-thread configurations improved selected 64-nucleus/grain workloads, but these gains were not broad enough to justify production integration.

**Decision:** Retain the current serial production solver. Keep the OpenMP implementation as an opt-in experiment. The results do not justify enabling OpenMP by default or changing the production execution path.

## 1. Capture environment

| Property | Value |
|---|---|
| Source revision | `d7ca7cdcec61` |
| Compiler | MSVC 19.52.37029.0 |
| C++ standard | C++17 |
| Configuration | Release |
| Operating system | Windows 11 Pro 10.0.26300 |
| Architecture | AMD64 |
| CPU | Intel Core i7-10875H @ 2.30 GHz |
| Hardware threads reported | 16 |
| OpenMP version metadata | 200203 |

These results describe one machine and one compiler/runtime configuration. They are not a general performance guarantee.

## 2. Method

The benchmark compared two separately built test-only shared libraries: a true serial implementation and the OpenMP row-parallel candidate. Six variants were measured in deterministic randomized order within each block: serial, parallel-1, parallel-2, parallel-4, parallel-8 and parallel-16.

The workload matrix contained nine injected-grain cases (three domain sizes × three grain counts) and nine stochastic cases (three domain sizes × three expected nucleus counts). Every measured sample executed four native simulation steps at dt = 0.25. Each workload used three warm-up blocks followed by eleven measured blocks.

Only the four native step calls were timed. Simulation setup, state copying, rendering, equality checks and CSV output were outside the timed interval. After each block, every variant was compared against that block's true serial result, including final time, coverage, nucleus count, all owner IDs, all arrival values and rendered RGBA bytes.

The independent validator checked the raw schema, metadata consistency, workload and variant coverage, randomized order positions, requested/actual thread counts, timing arithmetic, fixed-seed state reproducibility and equality of state hashes within every block. It then recomputed the summary CSV from the raw observations.

## 3. Validation outcome

| Check | Result |
|---|---|
| Contract-only dynamic-loading/state-equivalence test | Passed, 1/1 |
| Release benchmark libraries and executable | Built successfully |
| Workload groups | 18/18 |
| Raw observations | 1,188/1,188 |
| Measured blocks | 198/198 complete |
| Variants per block | 6/6 |
| Samples per workload/variant | 11 |
| Summary groups | 108 |
| Raw state verification flags | All true |
| Exact state hashes across variants in each block | All matched |
| Build metadata | Release, consistent across capture |

The state-equivalence result is strong evidence for the tested deterministic cases and configurations. It is not, by itself, a formal proof that no data race can occur for every possible input or runtime schedule. No sanitizer or dedicated race-detector result is claimed.

## 4. Paired speedup results

For each workload and measured block, speedup is computed as:

    serial_elapsed_ns / variant_elapsed_ns

The summary value is the median of the eleven paired block ratios for that workload. The table below reports the median across the 18 workload-level median speedups, the number of workloads with speedup greater than 1.0, and the median parallel efficiency across workloads.

| OpenMP threads | Median speedup across 18 workloads | Workloads faster than serial | Median parallel efficiency |
|---:|---:|---:|---:|
| 1 | 0.925× | 1/18 | 0.925 |
| 2 | 0.730× | 6/18 | 0.365 |
| 4 | 0.647× | 5/18 | 0.162 |
| 8 | 0.448× | 2/18 | 0.056 |
| 16 | 0.210× | 0/18 | 0.013 |

The one-thread OpenMP path was slower than true serial in 17 of 18 workloads, indicating that entering the parallel implementation has measurable overhead on this workload matrix. Increasing the thread count did not improve aggregate performance. Sixteen threads regressed in every workload.

### Per-workload median paired speedup

Values below are ratios relative to the true serial variant. Values above 1.0 indicate a faster measured median; values below 1.0 indicate a regression.

| Workload | 1 thread | 2 threads | 4 threads | 8 threads | 16 threads |
|---|---:|---:|---:|---:|---:|
| injected_1024_16 | 0.872 | 0.527 | 0.396 | 0.287 | 0.129 |
| injected_1024_256 | 0.962 | 0.903 | 0.968 | 0.971 | 0.341 |
| injected_1024_64 | 0.928 | 0.911 | 0.793 | 0.639 | 0.318 |
| injected_256_16 | 0.964 | 0.545 | 0.336 | 0.225 | 0.112 |
| injected_256_256 | 1.024 | 1.064 | 0.854 | 0.824 | 0.299 |
| injected_256_64 | 0.915 | 1.061 | 1.056 | 0.853 | 0.353 |
| injected_512_16 | 0.813 | 0.508 | 0.337 | 0.229 | 0.106 |
| injected_512_256 | 1.000 | 0.953 | 1.022 | 0.798 | 0.406 |
| injected_512_64 | 0.978 | 1.172 | 0.993 | 0.600 | 0.257 |
| stochastic_1024_16 | 0.995 | 0.542 | 0.501 | 0.295 | 0.163 |
| stochastic_1024_4 | 0.609 | 0.139 | 0.069 | 0.046 | 0.022 |
| stochastic_1024_64 | 0.900 | 1.248 | 1.368 | 1.137 | 0.731 |
| stochastic_256_16 | 0.922 | 0.506 | 0.466 | 0.220 | 0.103 |
| stochastic_256_4 | 0.798 | 0.080 | 0.050 | 0.028 | 0.014 |
| stochastic_256_64 | 0.979 | 1.274 | 1.224 | 1.097 | 0.563 |
| stochastic_512_16 | 0.989 | 0.557 | 0.416 | 0.233 | 0.127 |
| stochastic_512_4 | 0.783 | 0.116 | 0.073 | 0.044 | 0.025 |
| stochastic_512_64 | 0.921 | 1.180 | 1.281 | 0.974 | 0.621 |

### Workload-family geometric means

| Workload family | 1 thread | 2 threads | 4 threads | 8 threads | 16 threads |
|---|---:|---:|---:|---:|---:|
| Injected | 0.937× | 0.811× | 0.681× | 0.526× | 0.231× |
| Stochastic | 0.868× | 0.416× | 0.335× | 0.217× | 0.117× |

The strongest individual results occurred in the expected-64 stochastic cases: 1.368× at four threads for 1024², 1.281× at four threads for 512², and 1.274× at two threads for 256². Selected injected cases also showed modest improvements. These isolated wins coexist with substantial regressions elsewhere and should not be presented as general scaling.

## 5. Regression pattern and interpretation

The stochastic expected-4 cases were especially poor under parallel execution:

| Workload | 2 threads | 4 threads | 8 threads | 16 threads |
|---|---:|---:|---:|---:|
| stochastic_256_4 | 0.080× | 0.050× | 0.028× | 0.014× |
| stochastic_512_4 | 0.116× | 0.073× | 0.044× | 0.025× |
| stochastic_1024_4 | 0.139× | 0.069× | 0.046× | 0.022× |

A plausible explanation is that OpenMP team/region setup, synchronization and row scheduling costs exceed the useful row work in these cases. The benchmark did not separately instrument or quantify those costs, so this remains an interpretation rather than a directly measured decomposition.

The decline at higher thread counts is consistent with insufficient parallel work and synchronization/dispatch overhead on this implementation and workload mix. The current evidence does not establish which individual overhead component dominates.

## 6. Memory and safety evidence limitations

The raw schema does not record process working set, peak private bytes, committed memory or per-variant memory deltas. The runner reported 31.81 GiB of installed physical memory; that is host capacity, not benchmark memory consumption. Therefore memory use has **not** been measured and the memory-use acceptance criterion remains open.

No sanitizer or dedicated race-detector run is included in this capture. Exact state matching across 198 measured blocks and the separate contract test are correctness evidence, but they do not replace race detection. The no-data-races acceptance criterion remains open pending suitable additional verification.

## 7. Engineering decision

1. Keep the shipped MicrostructureCore implementation serial and unchanged.
2. Keep the OpenMP candidate opt-in and excluded from normal builds.
3. Do not select a default OpenMP thread count from these results.
4. Do not claim general parallel speedup. Report only workload-specific measured gains with their regressions.
5. If parallel growth is revisited, first investigate reducing parallel-region/barrier overhead and increasing useful work per parallel region. Any revised design must repeat exact equivalence and interleaved Release measurements.
6. Complete memory-use measurement and available race/sanitizer assessment before treating all Phase 2D acceptance criteria as satisfied.

## 8. Reproduction

From repository-root CMD on the same branch:

    tests\run-native-phase-2d-benchmarks.cmd -ContractOnly
    tests\run-native-phase-2d-benchmarks.cmd

The capture used source revision `d7ca7cdcec61`. The raw CSV and derived summary CSV are retained as the measurement artifacts from the owner-run capture; the summary is reproducible from the raw data using the committed independent validator.

---

**Conclusion:** The experiment establishes deterministic state equivalence for the tested matrix, but the current row-parallel implementation is not a general performance win. Retaining the serial production solver is the evidence-supported decision.
