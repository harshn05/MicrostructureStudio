# Phase 2C — Conservative tile-level growth pruning design

**Status:** Experiment completed and rejected for production use; no production solver changes  
**Experiment branch:** `phase-2c/tile-pruning-prototype`  
**Parent:** Current `main` after Phase 2B-2 P5.4  
**Scope:** Establish a mathematically conservative tile-pruning condition and an experiment plan. This document does not authorize changing the production growth loop.

## 1. Objective

Reduce repeated grain/pixel candidate evaluation while preserving the current model exactly:

- isotropic constant-velocity radial growth;
- pixel-centre geometry;
- earliest-arrival ownership;
- strict `arrivalTime < arrival[pixel]` replacement;
- grain iteration order and existing grain IDs;
- timestep-partition-independent results.

The optimization may skip a tile for one grain only when it proves that this grain cannot improve the owner or arrival value of any pixel in that tile.

The current row/chord scan and exact per-pixel calculation remain authoritative whenever a tile is not proven skippable.

## 2. Baseline evidence and motivation

The local MSVC profiling run on an Intel Core i7-10875H (2.30 GHz, 16 hardware threads) showed:

- For injected workloads, growth median was approximately 0.49 ms at 16 grains, 2.0–2.1 ms at 64 grains, and 6.9–8.8 ms at 256 grains across 256²–1024² domains.
- At a fixed injected grain count, growth time changed relatively little with resolution. Grain count was the dominant measured growth-cost driver in this workload matrix.
- For 1024² with 256 injected grains, the profiler counted 404,032 row-scan pixels and 343,568 pixels passing the exact disk test, but only 184,624 ownership updates.
- Therefore many exact candidate evaluations do not change ownership. A conservative exclusion test is worth evaluating, but candidate counts alone do not establish a wall-clock improvement.

Rendering is a separate stage and is not part of this proposal.

## 3. Exact pruning condition

For a tile (T), let (P(T)) be its set of pixel centres. For a grain (g), define the same floating-point arrival expression used by the production pixel loop:

[
A_g(p) = b_g + \frac{\sqrt{(p_x-x_g)^2+(p_y-y_g)^2}}{v_g}
]

where (p_x=x+0.5), (p_y=y+0.5), (b_g) is birth time, and (v_g>0).

Let the current arrival field be (A(p)). A grain changes a pixel only if (A_g(p) < A(p)).

Define:

[
L(g,T)=\min_{p\in P(T)} A_g(p)
]
[
U(T)=\max_{p\in P(T)} A(p)
]

A tile is safely skippable for grain (g) when both conditions hold:

1. every pixel in the tile has a finite current arrival value; and
2. (L(g,T) \ge U(T)).

For every pixel (p\in P(T)), the definitions imply:

[
A_g(p) \ge L(g,T) \ge U(T) \ge A(p)
]

Thus (A_g(p) < A(p)) is impossible for every pixel in the tile. Equality is safe because the production update uses strict less-than and therefore preserves the existing owner on ties.

If even one pixel is untransformed, its arrival is positive infinity. The tile must not be skipped. This explicitly protects partially transformed tiles.

## 4. Computing the grain-to-tile minimum

Tiles are axis-aligned rectangles in pixel-index space. Their pixel centres form a Cartesian product of discrete x- and y-coordinate sets.

The minimum squared distance over the tile is separable:

[
d^2_{min}(g,T)=
\min_{x\in[x_0,x_1]}(x+0.5-x_g)^2+
\min_{y\in[y_0,y_1]}(y+0.5-y_g)^2
]

The implementation must compute the nearest valid pixel-centre coordinate on each axis. Because the centres are discrete, clamp the two integer candidates around (x_g-0.5) and (y_g-0.5) to the tile bounds, evaluate the small candidate set using the same double-precision subtraction and multiplication pattern as the pixel loop, and take the minimum. Do not substitute a continuous rectangle-distance bound without proving that its floating-point implementation remains conservative.

Then evaluate the arrival expression in the same operation order as the production loop: square-root, divide by velocity, then add birth time. The selected nearest pixel centre gives the minimum over the tile under the same monotone floating-point operations. The prototype must include adversarial tests around half-pixel coordinates and tile boundaries.

The pruning comparison itself is exact double comparison against the stored maximum arrival. No epsilon is added: an epsilon could only make pruning more conservative, but its value and direction would need an explicit numerical contract. The initial prototype should use the exact condition above and separately test near-equality cases.

## 5. Tile summary state

A prototype may maintain, per tile:

- `untransformed_count`: number of pixels whose arrival is infinite;
- `maximum_arrival`: maximum finite arrival in the tile, valid only when `untransformed_count == 0`;
- `maximum_dirty`: whether the cached maximum must be recomputed before the next pruning query.

Initialization:
- `untransformed_count` equals the tile's pixel count;
- `maximum_arrival` is infinity;
- `maximum_dirty` is false.

On a successful pixel ownership update:
1. If the old arrival was infinite, decrement `untransformed_count).
2. If the tile has no finite maximum yet, initialize it from the new arrival.
3. If the old finite arrival equals the cached maximum, mark `maximum_dirty`.
4. Store the new arrival and owner exactly as the current solver does.

Before using a fully transformed tile for pruning, recompute its maximum by scanning the tile if `maximum_dirty` is true, then clear the dirty flag. A replacement can only lower one pixel's arrival, so a cached maximum remains valid when the replaced value was strictly below it. If the replaced value was the maximum, lazy recomputation is required. This avoids maintaining a complex ordered structure in the first prototype.

The summary must never be used while the tile contains an untransformed pixel. Tile dimensions at right and bottom domain edges use their actual clipped pixel counts.

## 6. Correctness obligations and adversarial cases

The prototype must demonstrate all of the following:

- **Partially transformed tiles:** one or more infinite arrivals disable pruning for the entire tile.
- **Fully transformed tiles:** pruning is permitted only after the cached maximum is valid.
- **Strict ties:** if candidate arrival equals the tile maximum, no pixel can be strictly improved; existing grain-ID tie behaviour is preserved.
- **Earlier grain ownership:** equal arrival does not replace the grain processed earlier.
- **Tile boundaries:** clipped right/bottom tiles and grains centred on or near tile edges.
- **Domain boundaries:** grains close to all four domain edges.
- **Subpixel centres:** grain coordinates around half-integer pixel-centre locations.
- **Near-equal floating-point values:** candidate minimum immediately below, equal to, and above the tile maximum.
- **Maximum invalidation:** replacing the pixel that held the cached maximum forces a correct recomputation.
- **Reset:** all tile summaries return to the all-untransformed initial state.
- **Future grains:** a grain with birth time after the observation time is ignored exactly as today.
- **Partition independence:** identical event stream and final time retain exact owner and arrival arrays across different timestep partitions.

The existing exhaustive reference solver remains the oracle. The optimized and reference paths must be compared for every pixel owner and arrival value, not only coverage or rendered images.

## 7. Why this is only a candidate

This condition is mathematically sufficient but may be selective only after a tile is fully transformed. It can also incur costs:

- per-tile summary memory;
- per-grain tile traversal;
- nearest-pixel-centre bound calculations;
- lazy tile scans when a cached maximum is invalidated;
- extra branches in the hot growth loop.

A low skip count or higher wall-clock time means this approach should be rejected, even if it is correct. Correctness is necessary, not evidence of usefulness.

## 8. Experiment plan

### Stage A — Pure bound validation

Implement a test-only helper for the tile minimum calculation. Exhaustively compare its result with the minimum of the production arrival expression over every pixel centre in many small tiles and adversarial coordinate cases. This stage does not alter the production solver.

### Stage B — Summary invariant tests

Implement a small independent tile-summary test model. Exercise initialization, first transformation, partial transformation, full transformation, maximum replacement, lazy recomputation and reset. Compare every summary query with a direct scan of the authoritative arrival values.

### Stage C — Instrumented prototype

The isolated test-only prototype and repeated production-baseline harness were executed locally on an Intel Core i7-10875H system using MSVC Release. All production/reference/prototype exact owner and arrival comparisons passed across the 27 benchmark combinations (3 resolutions × 3 grain counts × 3 tile sizes).

The benchmark used two warmups and seven measured runs, alternating execution order. Every tile configuration was slower than the existing production row/chord solver. Best prototype median by workload was still approximately 3.1× to 39× slower:

| Resolution | Grains | Production median (ms) | Best tile median (ms) | Slowdown |
|---|---:|---:|---:|---:|
| 256² | 16 | 0.909 | 5.956 | 6.6× |
| 256² | 64 | 2.975 | 13.584 | 4.6× |
| 256² | 256 | 12.073 | 37.595 | 3.1× |
| 512² | 16 | 1.009 | 12.563 | 12.4× |
| 512² | 64 | 3.165 | 22.189 | 7.0× |
| 512² | 256 | 12.466 | 63.797 | 5.1× |
| 1024² | 16 | 0.891 | 34.776 | 39.0× |
| 1024² | 64 | 3.869 | 54.553 | 14.1× |
| 1024² | 256 | 15.050 | 129.954 | 8.6× |

The prototype rebuilds its tile summary at each of four observation points, whereas production maintains its simulation state. This is a known architectural disadvantage of the prototype. However, even the best observed prototype configuration is substantially slower, and the experiment does not justify introducing persistent summary complexity in the absence of evidence that it can overcome the gap.

**Decision: reject conservative tile-level pruning for production integration in this experiment.** Preserve the mathematical bound, summary tests and benchmark as reproducible research evidence. Do not modify the production growth loop or add tile metadata to runtime state. Revisit spatial acceleration only if new profiling identifies a materially different opportunity and a new design can be measured against the production row/chord baseline from the outset.

Record:
- tiles considered and safely skipped;
- pixel candidates avoided;
- summary recomputation count and pixels scanned;
- tile metadata bytes;
- growth wall-clock median/min/max/MAD;
- exact owner and arrival equivalence.

Use the existing 18-workload benchmark matrix where applicable, plus targeted overlap-heavy and partial-coverage cases. Keep setup and instrumentation costs visible. Do not mix render timings into growth timings.

### Stage D — Production decision

Promote the prototype only if:
- exact equivalence passes, including partition-independence tests;
- the pruning rate is material on representative workloads;
- repeated uninstrumented wall-clock measurements show a stable improvement that exceeds measurement noise;
- memory and summary-maintenance costs are acceptable.

Otherwise retain the existing solver and document the negative result. Do not add a slower optimization merely because it reduces a counter.

## 9. Non-goals

- No change to nucleation, growth physics, arrival-time definition or tie semantics.
- No OpenMP or parallel ownership updates.
- No persistent grain-to-tile spatial index in this milestone.
- No approximate pruning.
- No rendering or managed-worker changes.
- No production algorithm change before the experiment is reviewed.

## 10. Acceptance criteria for the design/prototype milestone

- [x] The tile skip condition and its proof are documented for review.
- [x] Test-only tile minimum calculations are compared against exhaustive pixel-centre enumeration across small domains, clipped tiles, subpixel centres and deterministic random cases.
- [x] A test-only tile summary model covers initialization, partial-to-full transition, lazy maximum recomputation, maximum replacement, reset and clipped edge tiles.
- [x] Partial tiles and strict tie semantics are covered by focused tests.
- [ ] The mathematical design is reviewed and accepted.
- [x] Production/reference/prototype exact owner and arrival equivalence passed locally across all 27 benchmark configurations.
- [x] Repeated production-baseline benchmark completed (2 warmups, 7 measured runs); all tile configurations were slower.
- [x] Production decision recorded: reject tile-level pruning; keep production solver unchanged.

The standalone test target compiles production code only into its own executable using test-only hooks. The shipped shared library and production growth loop remain unchanged. Exact equivalence passed, but repeated measurements showed a substantial slowdown. This candidate is rejected for production integration.
