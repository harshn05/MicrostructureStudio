# Phase 1C: Event-Based Reproducibility

**Status:** Specification committed, implementation pending  
**Base:** `12a5916e74cf7ae4ed511e98f99fcb3adb30a29f`  
**Depends on:** Phase 1B run records (PR #8)

## Objective

Make the stochastic nucleation event stream independent of the application's timestep partitioning.

For the same seed, dimensions, nucleation rate, velocity bounds, compatible native build/runtime, and identical final accumulated simulation time, the engine must generate the same nuclei and produce the same microstructure even when that time interval is divided into different `ms_step(dt)` calls.

This is stronger than Phase 1B's replay guarantee, which records the exact timestep sequence.

## Scientific model contract

Preserve the existing model:

- Homogeneous spatial Poisson nucleation with intensity `lambda * width * height` events per unit simulation time.
- Nucleus positions are uniform over the domain.
- Each nucleus has a birth time, velocity sampled uniformly from the configured bounds, and a display colour.
- Every generated event is accepted, including phantom nuclei that own no pixel centres.
- Growth remains isotropic radial growth; pixel ownership remains earliest arrival time.
- No curvature-driven migration, rejection of phantom nuclei, or other physical-model changes.

The implementation must not draw a new Poisson count independently for every timestep. Instead, it will generate one ordered global event stream from the seeded RNG:

1. Sample an inter-arrival interval from the exponential distribution with rate `lambda * width * height`.
2. Accumulate the absolute event time.
3. For each event, sample its position, velocity, and colour from the same seeded engine in a documented, fixed draw order.
4. During `step(dt)`, materialize every not-yet-created event whose absolute birth time is at or before the step's end time.
5. Retain the next event time and RNG state between steps.

A zero nucleation rate produces no events and consumes no event-stream random draws.

The per-timestep expected-count clamp must not be retained: a cap applied separately to each timestep makes the event process depend on timestep partitioning. The event intensity is the configured `lambda * width * height`. Resource limits, if needed, must be explicit and must fail/report rather than silently truncate or change the stochastic process.

## Determinism boundary

- The guaranteed comparison is within the same compatible application/native build and standard-library/runtime implementation.
- The final accumulated binary64 simulation time must be identical for both runs. Mathematically equal timestep sums that produce different binary64 values are different observation times.
- Cross-compiler and cross-standard-library bitwise identity is not promised.
- The event draw order must be stable and documented.
- Reset with the same seed must reset both the RNG and the pending-event clock.
- Changing parameters or dimensions continues to create a fresh run, as defined in Phase 1B.

## Growth partition independence

The same event stream is necessary but not sufficient. Tests must also verify that incremental annulus updates produce identical pixel owners and arrival times when the same events are processed using different timestep partitions ending at the same binary64 time.

If tests expose boundary-rounding gaps in the annulus traversal, fix them without changing the arrival-time ownership rule:
`arrival = birth + distance / velocity`, with strict-earlier replacement and existing tie behaviour preserved.

## Tests and acceptance criteria

Add native deterministic tests that:

1. Create two simulations with identical configuration and seed.
2. Advance one using a coarse partition and the other using a different fine partition.
3. Ensure both reach exactly the same accumulated simulation time.
4. Compare nucleus counts, coverage, every pixel owner, every pixel arrival value, and rendered RGBA output.
5. Repeat after resetting both simulations with the same seed.
6. Verify that changing the seed changes the event stream.
7. Verify zero-rate runs create no nuclei regardless of timestep partition.
8. Verify events with birth times inside a step are processed at their absolute event times, not at the step boundary.
9. Verify all events are retained, including nuclei that own no pixel centres.

Use small domains and bounded simulation times so the tests remain fast and deterministic.

## Phase 1B run-record integration

- Keep recording the actual `dt` sequence for provenance and exact replay.
- Update the JSON reproducibility note to distinguish event-stream reproducibility from cross-toolchain bitwise identity.
- Do not claim that two records are comparable unless configuration and final accumulated simulation time match.
- The exported timestep sequence remains useful for replay/debugging, but it is no longer required to match in order to reproduce the same event stream at the same final time.

## Scope exclusions

- No changes to the C ABI unless implementation proves unavoidable.
- No UI redesign.
- No parallel nucleation or growth.
- No mid-run save/restore of RNG internals.
- No import/replay UI.
- No change to radial growth physics, earliest-arrival ownership, tie semantics, or colour mapping.
