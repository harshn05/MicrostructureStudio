# Phase 2C.2 — Kernel benchmark results

**Status:** Capture reviewed; implementation merged in [PR #34](https://github.com/harshn05/MicrostructureStudio/pull/34).  
**Capture source revision:** `0feb6b17196e`  
**Review date:** 2026-12-26

## 1. Scope

This report records the isolated arithmetic, ownership-update, and memory-locality microbenchmark capture produced by the Phase 2C.2 harness. It is diagnostic evidence for the current implementation, not a production solver benchmark.

The benchmark executable uses standalone sources under `tests/kernels/`. It does not compile or link `native/MicrostructureCore.cpp`, call the production C ABI, or alter the simulation engine, UI, or physics.

## 2. Capture environment and protocol

| Item | Captured value |
|---|---|
| Compiler | MSVC 19.52.37029.0 |
| Language standard | C++17 |
| Configuration | Release |
| Operating system | Windows 11 Pro 10.0.26300 |
| Architecture | AMD64 |
| CPU | Intel Core i7-10875H @ 2.30 GHz |
| Hardware threads | 16 |
| Source revision | `0feb6b17196e` |
| Input-generation seed | `12345` |
| Domain sizes | 256², 512², 1024² |
| Candidate count | 25% of domain pixels, unique per workload |
| Warm-up / measured blocks | 3 / 11 per comparison group |
| Raw schema | `2C2-kernel-v1` |

Variant order was deterministically shuffled per measured block. Each raw sample times one complete kernel pass with `std::chrono::steady_clock`. Input generation, allocation, randomization, mutable-state restoration, result consumption and CSV writing are outside the timed kernel. The checksum/control traversal is reported as its own measured case and is not subtracted from other timings.

At 1024², the separate owner and arrival arrays occupy 12 MiB in total (12 bytes per pixel).

## 3. Capture integrity

The supplied raw and summary CSVs were independently checked:

- 957 raw observations across 87 variant groups.
- Exactly 11 measured samples per variant group.
- Complete block and randomized order-position coverage, with consistent order seeds within each block.
- All 87 summary groups match the raw groups.
- Independently recomputed median, minimum, maximum and median absolute deviation (MAD) match the supplied summary with zero mismatches.
- Nanoseconds-per-candidate and candidates-per-second fields are internally consistent.
- Result checksums are stable across measured blocks.
- Compiler, build, host, workload and source-revision metadata are consistent across the capture.

The CSV uploads did not include a separate CTest console transcript. The runner executes the focused CTest target before starting the benchmark capture; the capture reached its CSV generation and validation stages. For stronger archival evidence, retain the complete runner console output alongside future raw and summary CSVs.

## 4. Ownership and locality observations

The following are 1024² median nanoseconds per candidate. All three access patterns use the same candidate count. The permuted row-span case uses exactly the same target-index set as row-span, in a seeded shuffled order.

| Ownership variant | Contiguous | Row-span | Permuted row-span |
|---|---:|---:|---:|
| Compare-and-update, 0% updates | 1.60 | 1.57 | 2.88 |
| Compare-and-update, 25% updates | 3.03 | 3.33 | 5.45 |
| Compare-and-update, 50% updates | 4.33 | 4.67 | 12.31 |
| Compare-and-update, 100% updates | 1.83 | 2.24 | 9.02 |
| Compare-only (candidate set from 100% workload) | 1.44 | 1.52 | 4.82 |

Key observations:

1. **Access order matters in this isolated ownership kernel.** At 100% compare-and-update, permuting the row-span index set increases the median from 2.24 to 9.02 ns/candidate, approximately 4.0×. For compare-only, the corresponding increase is 1.52 to 4.82 ns/candidate, approximately 3.2×.
2. **Zero-update compare-and-update is close to compare-only for ordered patterns.** This is consistent with conditional stores not being taken when no candidate improves the current arrival value.
3. **The 25–50% update cases are often slower than the 100% case.** Less predictable conditional outcomes and branch prediction are possible explanations, but this benchmark does not collect branch-miss counters or otherwise isolate that mechanism. Treat it as a hypothesis, not a measured cause.
4. **Contiguous and row-span are different spatial distributions.** Contiguous uses a consecutive prefix of row-major indices; row-span distributes horizontal spans across the domain. Their comparison is a pattern comparison, not a pure permutation test. The row-span versus permuted-row-span comparison is the controlled same-index-set ordering comparison.

## 5. Arithmetic observations

For 1024² arithmetic cases, median nanoseconds per candidate and MAD as a percentage of the median were:

| Kernel | Median ns/candidate | MAD / median |
|---|---:|---:|
| Squared distance | 2.016 | 9.0% |
| Square root | 0.816 | 1.1% |
| Arrival transform | 2.916 | 1.5% |
| Combined eligibility | 4.209 | 7.6% |
| Checksum/control traversal | 4.267 | 1.7% |

The 512² arithmetic measurements were substantially noisier: MAD was approximately 39.5% for arrival transform, 38% for combined eligibility, and 51.9% for squared distance. Those measurements should not be used to rank small arithmetic differences.

## 6. Measurement limitations

- These timings are specific to this machine, compiler, build and capture environment. They are not universal cost constants.
- The benchmark isolates one kernel pass and does not reproduce the full solver's grain ordering, multi-grain competition, production row/chord traversal, rendering, worker lifecycle or end-to-end cache behaviour.
- Result checksums are consumed after each timed kernel and before the next variant. That work is outside the timed region, but its traversal can affect cache state for the following variant. Randomized interleaving reduces monotonic order bias; it does not eliminate this cache-state interaction.
- The permuted row-span case is a diagnostic locality control, not a claim about the production solver's actual access order.
- The benchmark does not measure hardware cache misses, memory bandwidth, branch misses or whole-solver throughput.
- No production-level speedup can be inferred from these results.

## 7. Conclusion and follow-up

Phase 2C.2 successfully delivered isolated arithmetic and ownership measurements, deterministic workload generation, interleaved sampling, raw evidence and independent summary validation.

The clearest result is sensitivity to target-index ordering in the isolated ownership kernel. The data does **not** identify a production change that is justified on its own. In particular, it does not justify changing the production owner/arrival data layout, ownership comparison, row/chord traversal, physics, or enabling parallel execution.

**Production solver remains unchanged.** Any follow-up optimization must begin with a separate production-profile hypothesis, an explicit design, and exact reference-equivalence tests. Phase 2D remains a separate planned investigation, not an automatic consequence of this microbenchmark.
