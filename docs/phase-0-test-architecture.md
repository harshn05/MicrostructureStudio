# Phase 0 Test Architecture

**Status:** Proposed test design, not yet implemented  
**Baseline:** `34b0699764a5532af6a28588ca0fe5c6929acf91`

## 1. Goals

Phase 0 establishes an independent correctness oracle and a performance baseline before changing the native algorithm. The test system must distinguish scientific-model changes from implementation defects and optimizations.

The reference implementation must be deliberately simple and independent of the production scanline/annulus traversal. It should prioritize clarity over speed.

## 2. Proposed repository layout

```text
tests/
  CMakeLists.txt
  reference/
    ReferenceSolver.h
    ReferenceSolver.cpp
  native/
    SimulationTests.cpp
    GeometryTests.cpp
    DeterminismTests.cpp
  benchmarks/
    SimulationBenchmark.cpp
```

This is a proposed layout. No files in this tree are created by the Phase 0A documentation overlay.

## 3. Deterministic event input seam

Seed-only tests are insufficient for comparing different timestep partitions because the current engine samples Poisson counts independently per step. The test architecture should provide a deterministic event-input seam for tests, without making that seam part of the public end-user ABI unless later justified.

A test event record should contain at least:

- stable event/grain identifier;
- continuous position `(x, y)`;
- birth time;
- growth velocity;
- optional colour, if rendering is tested.

The same fixed event list must be supplied to both the reference solver and the production engine adapter. The engine must process events whose birth times fall within the simulated observation horizon. Event ordering and tie-breaking must be explicitly controlled.

The production seam should be narrow and test-only where practical. Avoid adding a public API solely to make tests convenient.

## 4. Reference solver contract

For each pixel centre and observation time:

1. Iterate over every event in the supplied event list.
2. Ignore events born after the observation time.
3. Compute Euclidean distance from the event position to the pixel centre.
4. Compute analytical arrival time `birth + distance / velocity`.
5. Ignore arrivals later than the observation time.
6. Select the smallest arrival time.
7. On exact equality, apply the explicitly documented production tie policy (earlier processed owner retained under strict-less-than replacement).
8. Return owner identifier and arrival time, or the untransformed sentinel.

The reference solver must not reuse production annulus bounds, row clipping, cached distances, or candidate-selection optimizations.

## 5. Correctness test groups

### Geometry

- One nucleus at a known position and fixed velocity.
- Pixel centres at known distances, including exactly-on-radius and just-outside cases.
- Nucleus near each domain edge and corner.
- Two equal-velocity grains with a known bisector.
- Two unequal-velocity grains with analytically calculable arrival-time boundary.
- Exact arrival-time tie and deterministic tie resolution.

### Ownership and time

- No events: all pixels untransformed.
- Event born after observation time: no effect.
- Event at time zero: expected initial growth.
- Multiple events with overlapping growth fronts.
- Later event that reaches a pixel earlier than an earlier-born, slower grain.
- Ownership replacement must not decrement historical reached-pixel coverage.

### Randomness

- Same seed and same ordered timestep sequence: repeatable output within the same supported build/runtime.
- Same fixed event list with different observation partitioning: identical owner/arrival result at the same final observation time, subject to the documented numerical tolerance and event handling contract.
- Do not require same seed with different timestep partitions to yield the same random event list unless a timestep-independent event generator is implemented.

### API and robustness (to be implemented with the C ABI safety phase)

- Null simulation handles.
- Invalid dimensions and allocation failure paths.
- Non-finite and out-of-range parameters.
- Invalid `dt` values.
- Null render destination and insufficient stride.
- Large grain counts and integer conversion boundaries.

These tests should assert the documented API result/status after the C ABI is revised. Until then, avoid asserting error semantics that the current void-returning API cannot report.

## 6. Comparison rules

- **Owner identifiers:** exact match when both implementations consume the same ordered event list and tie policy.
- **Arrival times:** compare only for transformed pixels; use an explicitly selected absolute/relative tolerance appropriate to double precision and the tested scale.
- **Historical coverage:** exact integer pixel count, then exact fraction derived from that count.
- **Nucleus/event count:** exact match for the injected event list; stochastic end-to-end tests compare generated event records only within the same runtime/build unless distribution portability is separately addressed.
- **Rendering:** test separately from physical ownership so visual boundary styling does not mask simulation-state errors.

## 7. Performance baseline

Benchmark native stepping and rendering separately. Record:

- source commit SHA;
- compiler and version;
- operating system and CPU model;
- build configuration and optimization flags;
- domain resolution;
- nucleation rate and velocity interval;
- seed or exact event list;
- timestep sequence and simulated duration;
- grain count and coverage at measurement;
- warm-up policy and number of repetitions;
- median, mean, and 95th percentile duration;
- peak memory where available.

Initial resolutions: `800x600`, `1600x1600`, `2048x2048`, and `4096x4096`, subject to machine memory limits. A benchmark that cannot complete must report the failure and resource limit rather than omit the case silently.

Do not encode a speedup expectation as a pass criterion. First collect the baseline, then compare optimized code on identical event inputs and equivalent final states.

## 8. Acceptance criteria for Phase 0

Phase 0 is complete when:

- the current model contract is reviewed and accepted;
- a deterministic event-input path is available to tests;
- the independent reference solver exists;
- core geometry and ownership tests pass against the current implementation;
- any known discrepancies are documented before optimization;
- baseline step/render benchmarks are recorded;
- no unapproved change to the physical model is introduced.

## 9. Out of scope

- phantom-free/JMAK nucleation mode;
- anisotropic or curvature-driven growth;
- phase-field implementation;
- OpenMP or other parallelization;
- approximate ownership algorithms;
- UI redesign;
- performance claims before measurement.
