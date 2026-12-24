# Phase 0E: Rendering Optimization Experiment

**Branch:** `phase-0e/rendering-optimization`  
**Parent:** current `main` after Phase 0D

## Objective

Test one low-risk alternative to the current renderer without changing simulation state, the scientific model, or the public C ABI.

## Reference and candidate

- Reference: the original single-pass renderer, preserved as a test-only implementation.
- Production: the row-pointer traversal, promoted after byte-exact equivalence and four independent benchmark runs showed a repeatable improvement.

The optimized implementation accesses the current, previous, and next owner rows directly while retaining the same four-neighbour edge definition and RGBA palette.

## Correctness gate

The standalone rendering test injects deterministic grain events, advances the simulation, renders with the preserved reference and production implementations, and compares every output byte. Cases cover empty state, a single grain, multiple grains, overlap, edges/corners, non-square dimensions, and padded output stride.

Any mismatch blocks the performance comparison from being considered valid.

## Performance gate

The dedicated benchmark compares reference and production rendering on the same simulation state for the nine established workload sizes and grain counts. It uses warm-ups and repeated measurements and reports median/minimum/maximum per-frame time.

The production renderer is retained only while it:
1. passes byte-for-byte RGBA equivalence;
2. demonstrates a repeatable improvement on representative workloads;
3. does not introduce unacceptable memory or maintenance cost.

## Scope

No GPU work, parallelism, simulation-kernel changes, boundary-definition changes, or public ABI changes are included. The original renderer remains available to test builds as the regression oracle; the optimized renderer is used by the production C ABI.

## Verification

The author reported four independent MSVC benchmark runs. Across 36 workload/run comparisons, the optimized renderer was faster in every case, with a mean improvement of approximately 45.85%. Local re-verification is required after this promotion.
