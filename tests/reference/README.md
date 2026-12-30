# Reference Solver

This directory contains the independent, deliberately exhaustive reference solver used by the native simulation tests.

The reference implementation is an oracle for deterministic grain-growth cases. It computes the expected owner and arrival time for every pixel directly from the complete event list, without using the production solver's optimized bounding-box or row-scan traversal. The native tests compare the production engine against this result at successive observation times.

## Files

| File | Responsibility |
|---|---|
| [ReferenceSolver.h](ReferenceSolver.h) | Declares the reference event, per-pixel state, full result and solver interface. |
| [ReferenceSolver.cpp](ReferenceSolver.cpp) | Implements the exhaustive per-pixel/per-event reference calculation. |

The principal consumer is [../native/SimulationTests.cpp](../native/SimulationTests.cpp). CMake adds `ReferenceSolver.cpp` to the serial deterministic-reference test target and the opt-in parallel reference test target. See [../../native/CMakeLists.txt](../../native/CMakeLists.txt) for the target definitions.

## Data model

The reference solver uses four small data structures in the `reference` namespace.

### `GrainEvent`

A grain event contains:
- `x`, `y`: grain centre coordinates.
- `birth`: time at which the grain becomes active.
- `velocity`: radial growth velocity.

Events are supplied in vector order. Their vector index is the owner ID stored in the result.

### `PixelState`

Each pixel stores:
- `owner`: index of the event that reaches the pixel first, or `-1` if the pixel has not transformed by the observation time.
- `arrival`: calculated first-arrival time for an owned pixel. Unowned pixels retain the default value in the reference result.

### `Result`

The result records:
- Domain width and height.
- A row-major vector of `PixelState` entries.
- `transformed_pixels`: number of pixels assigned to an event at the observation time.

The pixel index is `y * width + x`.

## Reference calculation

The solver visits every pixel centre. For integer pixel coordinate `(x, y)`, the physical sample point is `(x + 0.5, y + 0.5)`.

For each pixel, it examines every event in the input vector. An event is ignored when its x or y coordinate is not finite, its birth time is not finite, its velocity is not finite, its velocity is non-positive, or its birth time is later than the requested observation time.

For every remaining event, the reference computes the radial arrival time:

```text
arrival = birth + sqrt((px - event.x)^2 + (py - event.y)^2) / velocity
```

An event can own the pixel only when its arrival time is no later than the observation time and is strictly smaller than the best arrival time seen so far.

The solver therefore implements a simple exhaustive minimum-arrival calculation with complexity `O(width * height * number_of_events)`. This intentionally avoids the production implementation's spatial pruning and scan bounds. The extra work is acceptable for the small, carefully selected reference-test cases and makes the oracle structurally independent of the optimization being checked.

## Ownership and tie-breaking

Events are processed in their original vector order. The best arrival is replaced only when a candidate is strictly earlier: `arrival < best`.

An exact arrival-time tie therefore keeps the first event in the input vector. This behaviour is part of the reference contract and is explicitly exercised by the native test suite.

A later event may replace the current owner when its arrival time is earlier, even when the earlier-indexed event was processed first. Ownership represents the minimum arrival time, not simply the first event processed.

## Input validation and observation time

The solver returns an empty result with the requested dimensions when width or height is non-positive, observation time is non-finite, or observation time is negative.

For valid dimensions and observation time, it allocates one pixel state per domain pixel and performs the exhaustive calculation.

Invalid individual events are skipped rather than causing the entire solve to fail. Events born after the observation time are also skipped.

## How native tests use the oracle

The native test helper `compare_case_once`:
1. Creates a production simulation with deterministic event injection.
2. Disables stochastic nucleation for that case.
3. Inserts the supplied `GrainEvent` sequence in order.
4. Advances the production engine in intervals no larger than 0.25.
5. At every resulting simulation time, calls `reference::solve` with the complete event list.
6. Compares every production pixel owner against the reference owner.
7. Compares arrival values, transformed-pixel count, historical transformed count and coverage.

For owned pixels, the test requires a finite production arrival and compares it with the reference value within the stated tolerance. For unowned pixels, the production engine must retain an infinite arrival value.

When the experimental OpenMP build is enabled, the same deterministic reference cases are repeated with requested OpenMP team sizes of 1, 2, 4, 8 and 16. That test path checks exact arrival equality in addition to the owner and numerical comparisons.

## Behaviour covered by the reference comparisons

The deterministic cases in [../native/SimulationTests.cpp](../native/SimulationTests.cpp) exercise:
- No grain events.
- A single nucleus.
- An event born inside a simulation interval.
- An event born after the observation time.
- Overlapping grains with unequal velocities.
- Domain edges and corners.
- Conservative row-scan bounds, including sub-pixel centres, narrow radii and scanline tangencies.
- A later, faster grain taking ownership when it has an earlier arrival time.
- Exact arrival-time ties preserving the first event.

These cases compare the optimized production growth path against the exhaustive calculation at intermediate simulation times, not only at the final state.

## What this oracle does not test

The reference solver accepts a supplied deterministic list of grain events. It does not independently generate the stochastic event stream, reproduce the production random-number generator, or implement the production simulation clock.

Stochastic behaviour is covered by separate native tests for fixed-seed replay, timestep-partition independence, reset behaviour, thread-count determinism in the experimental parallel build, and available-area nucleation intensity.

The reference solver also does not validate rendering. Rendering equivalence has its own test coverage.

## Build integration

The reference source is compiled into these native test executables when `BUILD_TESTING=ON`:
- `MicrostructureCoreTests`: serial deterministic-reference suite.
- `MicrostructureCoreProfileTests`: deterministic-reference suite with profile instrumentation enabled.
- `MicrostructureCoreParallelTests`: opt-in experimental OpenMP deterministic-reference suite when `MS_ENABLE_PHASE_2D_EXPERIMENT=ON`.

The reference solver is test support. It is not part of the shipped `MicrostructureCore` shared library or the managed application runtime.

## Maintenance guidance

When modifying the reference solver:
1. Keep it exhaustive and independent of production spatial pruning and row traversal.
2. Preserve event vector order and strict-less-than tie handling unless the model contract itself changes.
3. Keep invalid-event and invalid-observation handling explicit.
4. Update native comparison cases when adding or changing growth semantics.
5. Do not silently make the oracle reuse production helper functions, since that would weaken its independence.
6. Document any changed result semantics or comparison tolerances here.

The reference solver is intended to be a straightforward mathematical check on the optimized growth implementation. It favours clarity and independence over performance.
