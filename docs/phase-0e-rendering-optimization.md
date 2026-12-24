# Phase 0E: Rendering Optimization Experiment

**Branch:** `phase-0e/rendering-optimization`  
**Parent:** current `main` after Phase 0D

## Objective

Test one low-risk alternative to the current renderer without changing simulation state, the scientific model, or the public C ABI.

## Reference and candidate

- Reference: the current single-pass renderer, preserved unchanged.
- Candidate: a row-pointer traversal that accesses the current, previous, and next owner rows directly while retaining the same four-neighbour edge definition and RGBA palette.

The candidate is an experiment, not an assumed optimization. The compiler may already generate equivalent address calculations.

## Correctness gate

The standalone rendering test injects deterministic grain events, advances the simulation, renders with both implementations, and compares every output byte. Cases cover empty state, a single grain, multiple grains, overlap, edges/corners, non-square dimensions, and padded output stride.

Any mismatch blocks the performance comparison from being considered valid.

## Performance gate

The dedicated benchmark compares reference and candidate rendering on the same simulation state for the nine established workload sizes and grain counts. It uses warm-ups and repeated measurements and reports median/minimum/maximum per-frame time.

No candidate becomes the production renderer unless it:
1. passes byte-for-byte RGBA equivalence;
2. demonstrates a repeatable improvement on representative workloads;
3. does not introduce unacceptable memory or maintenance cost.

## Scope

No GPU work, parallelism, simulation-kernel changes, boundary-definition changes, or public ABI changes are included. The existing renderer remains the production path throughout this experiment.

## Verification

Run the rendering test and benchmark scripts on the same MSVC Release environment used for Phases 0C and 0D. Record the complete output before deciding whether to retain or discard the candidate.
