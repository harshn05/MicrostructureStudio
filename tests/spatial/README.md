# Spatial Test Support

This directory contains isolated tests for the conservative tile-level pruning support introduced during the spatial optimization work.

The code here validates two mathematical/data-structure contracts:

1. A tile lower bound must equal the minimum grain-arrival time over the discrete pixel centres inside that tile.

2. A tile arrival summary must track untransformed pixels and cached maximum arrival values correctly, so a tile is skipped only when doing so cannot change pixel ownership.

These are support tests for spatial-pruning ideas. They do not compile or modify the production solver and do not establish that tile pruning is enabled in the production growth path. They are distinct from the [standalone kernel contracts and benchmarks](../kernels/README.md), which measure selected arithmetic and ownership operations rather than tile-level spatial bounds and summaries.

## Files

| File | Responsibility |
|---|---|
| [TilePruningTestSupport.h](TilePruningTestSupport.h) | Defines test-only grain/tile data, the discrete tile minimum arrival calculation, and the independent lazy `ArrivalSummary` model. |
| [TilePruningSupportTests.cpp](TilePruningSupportTests.cpp) | Exercises tile-bound correctness, invalid inputs, summary transitions, maximum-cache invalidation, reset and randomized updates against direct scans. |

The isolated CMake target is declared in [../../native/CMakeLists.txt](../../native/CMakeLists.txt) as `MicrostructureCoreTilePruningSupportTests`, with the CTest name `MicrostructureCore.TilePruningSupport`.

## Tile lower-bound calculation

`minimum_arrival(grain, tile)` computes the minimum possible arrival time for one grain over all discrete pixel centres in an inclusive rectangular tile.

A pixel `(x, y)` is sampled at its centre `(x + 0.5, y + 0.5)`. For a grain with centre `(grain.x, grain.y)`, birth time `grain.birth` and positive velocity `grain.velocity`, the arrival expression is:

```text
arrival = birth + distance(pixel centre, grain centre) / velocity
```

The minimum squared distance over an axis-aligned tile can be found by selecting the nearest discrete pixel-centre coordinate on each axis. The helper identifies the floor/ceiling candidate indices around `grain coordinate - 0.5`, clamps them to the tile bounds, and evaluates the resulting corner combinations.

The resulting minimum arrival is compared exactly with an exhaustive scan over every pixel centre in the tile. This direct scan is used only by the test executable as an independent expected value.

### Input contract

The helper throws `std::invalid_argument` when:

- Tile coordinates start outside the non-negative domain.

- Tile maximum coordinates are smaller than their minimum coordinates.

- Grain coordinates, birth time or velocity are non-finite.

- Grain velocity is non-positive.

The tile is inclusive: both `(x0, y0)` and `(x1, y1)` are part of the tested pixel rectangle.

## Exhaustive lower-bound verification

`check_bound_against_exhaustive_pixels` uses a fixed `std::mt19937_64` seed and tests a broad collection of small domains:

- Widths from 1 through 17.

- Heights from 1 through 13.

- Tiles laid out in 5-pixel horizontal and 4-pixel vertical steps, clipped at domain edges.

- 80 grain samples for every generated tile.

- Both carefully selected special coordinates and deterministic random coordinates, birth times and velocities.

For every case, the test compares `minimum_arrival` with the exhaustive minimum over all discrete pixel centres and requires exact equality.

This check is targeted at coordinate rounding, sub-pixel grain centres, negative/off-domain grain positions, boundary clipping and the discrete pixel-centre convention.

The test also verifies that non-positive velocity and an inverted tile are rejected.

## ArrivalSummary model

`ArrivalSummary` is a standalone test model of a proposed lazy tile summary. It stores the authoritative per-pixel arrival values and compact per-tile metadata.

Each tile summary tracks:

- `untransformed`: how many pixels still have infinite arrival.

- `maximum`: cached maximum arrival among pixels in a fully transformed tile.

- `maximumDirty`: whether the cached maximum must be recomputed before it can be used.

The class also retains the complete arrival array. This lets tests compare summary metadata and pruning decisions with direct pixel scans.

### Update rules

`update(x, y, newArrival)` models a successful production update and accepts only a finite arrival that strictly improves the pixel's previous value.

When a pixel changes from infinite to finite, the tile's untransformed count decreases. When the final untransformed pixel is reached, the maximum cache is marked dirty because the new arrival could be below values written earlier.

When an already transformed pixel currently equal to the cached maximum is improved, the maximum cache is also marked dirty. Improving a value below a clean cached maximum does not invalidate that maximum.

### Safe skip rule

`can_skip(tx, ty, candidateMinimum)` returns false when the candidate minimum is non-finite or the tile still contains any untransformed pixel.

When the tile is fully transformed, a dirty maximum is recomputed lazily by scanning the tile's authoritative arrivals. The tile can be skipped when:

```text
candidateMinimum >= maximum arrival in the tile
```

This equality is safe because the ownership rule replaces a pixel only for a strictly earlier arrival. A candidate equal to the tile's maximum cannot improve any pixel in the tile.

The helper rejects invalid pixel updates and uses bounds-checked tile access for summary queries.

## Summary invariants covered by tests

`TilePruningSupportTests.cpp` checks the following behaviours:

### Partial and full tile transitions

- A non-divisible 5 × 3 domain is divided into 4 × 2 tiles.

- Edge tiles are clipped to the actual domain.

- A tile begins with every pixel marked untransformed.

- One remaining infinite pixel prevents pruning.

- The transition to fully transformed marks the maximum dirty.

- The maximum is recomputed lazily before a pruning decision.

- Equality between candidate minimum and tile maximum is safely skippable.

### Maximum replacement and lazy recomputation

- A fully transformed tile can use its initial maximum.

- Replacing the cached maximum marks it dirty.

- The next skip query recomputes the correct maximum.

- Replacing a value below the maximum leaves a clean maximum valid.

### Reset behaviour

- All arrivals return to infinity.

- Per-tile untransformed counts return to their clipped pixel counts.

- Dirty flags are cleared.

- A reset tile cannot be skipped while pixels remain untransformed.

### Randomized summary consistency

- A fixed-seed shuffled pixel order is used.

- Every pixel receives a sequence of strictly improving finite arrivals.

- After every update, every tile's untransformed count is compared with a direct scan of its pixels.

- Fully transformed tile maxima and skip decisions are checked against direct maxima.

- Partially transformed tiles must never be skipped.

## Running the tests

The test is registered with CTest when `BUILD_TESTING=ON`. From an existing configured build directory, build the target and run its test:

```powershell
cmake --build build --config Release --target MicrostructureCoreTilePruningSupportTests
ctest --test-dir build -C Release -R MicrostructureCore[.]TilePruningSupport --output-on-failure
```

The target is also included in the repository's general test documentation at [../README.md](../README.md). There is no dedicated spatial-only CMD/PowerShell runner at present.

## Build and production boundary

The target compiles only `TilePruningSupportTests.cpp`, which includes the header-only test support. It does not compile or link `MicrostructureCore.cpp`.

It is registered as a CTest test and is excluded from the normal build through `EXCLUDE_FROM_ALL`. Building the target explicitly is required.

The support header is not included by the production engine and is not part of the shipped `MicrostructureCore` library. Passing these tests validates the tile-bound formula and summary model in isolation; it does not prove production integration, whole-solver speedup or end-to-end application improvement.

## Maintenance guidance

When changing this support code:

1. Preserve the discrete pixel-centre convention used by the production growth model.

2. Keep the exhaustive minimum scan independent from the optimized tile-bound calculation.

3. Preserve strict-improvement update semantics and the safe equality condition for skipping.

4. Keep partial tiles, including right and bottom clipped edges, in the test matrix.

5. Continue comparing summary metadata against direct scans after updates and resets.

6. Update this README if the helper contracts, tile-summary invariants or CMake registration change.

This README describes the isolated spatial test-support implementation. It does not claim that tile pruning is currently integrated into the production solver.
