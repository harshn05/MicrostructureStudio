# Phase 1B: Reproducible Run Records

**Status:** Implemented, pending local verification  
**Base:** `8b6a4b57be36ccda3be688d15b85ce7b46bfc494`

## Objective

Make a simulation run identifiable and reproducible within the supported build/runtime by exposing its random seed and preserving the complete set of inputs that determine the stochastic run.

This phase does not change the scientific model, random-number generator, native C ABI, or growth algorithm.

## Current behaviour

- The managed UI generates a random seed when creating a simulation.
- Reset generates another random seed rather than repeating the current run.
- The seed is not visible or editable.
- The UI does not export the run configuration or the actual timestep sequence.
- The engine uses `std::mt19937`, but distribution and floating-point behaviour can vary between standard-library/compiler implementations.

## Decisions and requirements

### 1. Seed lifecycle

- The seed is an unsigned 32-bit integer (`uint`), matching the native API.
- The seed input is visible in the controls and accepts decimal integer notation only.
- A newly created simulation uses the seed currently entered by the user.
- **Reset reuses the current run's seed**, recreating the same initial stochastic state for the same parameter configuration and timestep sequence.
- An explicit **New seed** action generates a new seed, updates the input, and resets the simulation with that seed.
- Applying a new resolution starts a new run using the currently entered seed.
- Invalid seed input must not mutate the active simulation.

### 2. Run configuration snapshot

At run creation/reset, capture an immutable configuration snapshot containing:
- schema version;
- seed;
- width and height;
- nucleation rate;
- minimum and maximum growth velocity;
- application version if available, otherwise repository revision may be omitted;
- UTC creation timestamp for provenance only (not a simulation input).

Parameters changed during an active run must be handled explicitly: applying parameters starts a new run from time zero using the same current seed and the new parameter values. This avoids exporting a misleading single configuration for a run whose parameters changed mid-flight.

### 3. Timestep history

- Record every actual `dt` passed to the native `ms_step` call, in order.
- Do not record timer intervals while paused or completed.
- Export the ordered timestep sequence exactly as passed to the engine.
- The export must state that exact replay is only claimed within a compatible application/native build and runtime; cross-toolchain bitwise identity is not guaranteed.
- The sequence may grow for long runs. Keep it in memory for this phase and document that limitation; a bounded or streaming recorder is deferred.

### 4. JSON export

Provide an **Export run JSON** action that writes a versioned JSON document containing:
- metadata/configuration snapshot;
- ordered timestep sequence;
- final simulation time, nucleus count, and coverage at export time;
- an explicit reproducibility note and schema version.

Exporting must not pause, reset, or otherwise mutate the simulation. The user should be able to export a partial run as well as a completed run.

### 5. Validation and failure behaviour

- Reject empty, malformed, negative, or greater-than-`UInt32.MaxValue` seed values.
- Reject invalid simulation parameters using the existing parameter constraints.
- Do not change the active run if parsing, validation, or export destination selection fails.
- JSON export should use invariant numeric serialization and valid JSON escaping.
- Export errors should be surfaced in the existing status area, not silently swallowed.

## Acceptance tests / manual verification

1. Enter a known seed and create a run.
2. Reset without changing inputs; verify the seed remains unchanged and the run restarts from zero.
3. Run again with the same seed and same parameter values; compare output after replaying the same timestep sequence within the same build/runtime.
4. Use **New seed**; verify the displayed seed changes and reset starts a new sequence.
5. Change resolution; verify the new run uses the currently displayed seed and dimensions.
6. Apply new growth parameters; verify the run restarts at time zero and the exported configuration reflects the new parameters.
7. Export a partial run and a completed run; validate both files with a JSON parser.
8. Verify the exported timestep list contains exactly one entry per native step, in order, and no entries while paused.
9. Confirm export does not alter simulation time, coverage, nucleus count, or running/paused state.

## Explicitly out of scope

- Cross-platform or cross-standard-library bitwise reproducibility.
- Persisting random engine internal state for mid-run continuation.
- Importing/replaying a run from JSON in the UI.
- Changing the native RNG, distribution algorithms, or stochastic nucleation law.
- Parallel execution or UI-thread separation.
- Long-term streaming/storage of timestep history.
