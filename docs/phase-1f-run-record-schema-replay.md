# Phase 1F: Run-record schema and replay workflow

**Status:** Phase 1F-1 through 1F-4 implemented; final local regression verification pending  
**Base:** `1a1705065d72198d40eb353a5af7531028cef383`  
**Branch:** `phase-1f/run-record-schema-replay`

## Objective

Turn the existing Phase 1B JSON export into a durable, validated experiment record that can be imported and replayed without mutating the user's active simulation.

The current scientific model, native C ABI, RNG, event ordering, and growth/ownership rules remain unchanged.

## Existing format audit

The current managed record consists of three records:

- `RunConfiguration`: `SchemaVersion`, `Seed`, `Width`, `Height`, `NucleationRate`, `MinimumVelocity`, `MaximumVelocity`, `CreatedUtc`.
- `RunMetrics`: `SimulationTime`, `NucleusCount`, `Coverage`.
- `SimulationRunRecord`: `Configuration`, `TimeSteps`, `Metrics`, `ReproducibilityNote`.

The JSON serializer currently uses the default `System.Text.Json` property naming, so the exported property names are PascalCase. The schema version currently lives inside `Configuration` and is set to 1. Time steps are the actual positive `dt` values passed to `ms_step`, in order.

There is no import, validation, migration, or replay implementation today.

## Compatibility and versioning decisions

1. Treat the existing schema-version-1 JSON shape and PascalCase property names as the compatibility baseline. Existing records must remain importable.
2. Do not rename existing properties, change their types, or reinterpret their meanings.
3. Schema version 1 remains the only accepted version in the first implementation slice. Missing, zero, negative, or unknown versions are rejected with a specific validation error. Do not guess a version from partial fields.
4. Keep versioning inside `Configuration.SchemaVersion` for version 1. A future schema that needs a different envelope must define an explicit version-specific parser and migration to the current in-memory model. Do not silently deserialize future versions as version 1.
5. Additive metadata such as application/native build identity may be introduced only through a separately specified schema version. It must not be fabricated when unavailable.
6. Preserve UTC creation time as provenance only. It is not a simulation input.

## Validation contract

Validation must happen completely before any native simulation is created or modified.

Reject records with:
- null/missing configuration, metrics, timestep array, or required reproducibility note;
- schema version other than 1;
- dimensions outside the native supported range `[1, 8192]`;
- non-finite or out-of-domain parameter values, or `MinimumVelocity > MaximumVelocity`;
- invalid UTC timestamp representation;
- null, negative, zero, NaN, or infinite timestep values;
- a timestep whose value exceeds the native API's documented per-call cap of 0.25 seconds;
- non-finite/negative final simulation time, negative nucleus count, or coverage outside `[0, 1]`;
- a timestep sequence whose accumulated binary64 time does not equal the recorded final simulation time.

The sum check must use the same ordered binary64 additions as replay. Do not reorder, parallelize, round, or use a decimal sum. Empty timestep sequences are valid only when the recorded final simulation time is exactly zero.

The parser must reject malformed JSON and duplicate/ambiguous properties rather than accepting a partially populated object. Report actionable validation errors. The initial validator applies explicit limits of 64 MiB per JSON input and 2,000,000 timestep entries. Oversized records are rejected in full; they are never silently truncated. These limits are part of the schema-v1 import implementation and are covered by the managed test harness.

## Replay contract

1. Parse and validate the entire file first.
2. Create a separate temporary native simulation from the record's dimensions and seed.
3. Apply the recorded parameters.
4. Execute every recorded timestep in original order.
5. Compare replay results with the source record:
   - simulation time: exact binary64 equality after ordered replay;
   - nucleus count: exact equality;
   - coverage: finite and within a documented small floating-point tolerance (initial target: absolute error no greater than `1e-12`).
6. A replay mismatch is a failed replay, not a corrected or rewritten record.
7. Dispose the temporary simulation on success, validation failure after allocation, cancellation, or native failure.
8. Never reset, step, resize, pause, or otherwise mutate the active interactive simulation during import/replay.
9. Report the compatibility boundary clearly: deterministic replay is expected only within a compatible native build/runtime. Cross-compiler and cross-standard-library bitwise identity is not promised.

The current native API does not expose per-pixel owner/arrival arrays through the public ABI. Phase 1F therefore validates the strongest persisted observables available in a run record: final time, nucleus count, and coverage. Adding a state hash or full microstructure snapshot is not part of this phase unless a separate design demonstrates a stable, testable representation.

## Implementation slices

### 1F-1 — Schema model and validation

- [x] Define a dedicated validated in-memory representation, separate from raw deserialization.
- [x] Implement strict JSON parsing and schema-v1 validation with clear errors.
- [x] Add a lightweight managed test harness covering valid and invalid record categories.
- [x] Keep this slice independent of UI and native replay changes.

The implementation is committed on the feature branch. Local managed validation and native CTest verification passed (11 managed validation checks and 2 native tests).

### 1F-2 — Replay service

- [x] Implement replay using a temporary `SimulationSafeHandle`.
- [x] Keep the active UI simulation isolated behind a replay-only session factory.
- [x] Return structured replay results and mismatch diagnostics.
- [x] Test timestep order, metric mismatch, zero-step records, and cleanup/error paths with a fake session.

The service and fake-session tests are committed. The user's managed validation and replay harness passed; native DLL integration will be exercised through the UI workflow.

### 1F-3 — Import workflow

- [x] Add an import/replay UI action and JSON file picker.
- [x] Enforce the documented byte limit while reading, then validate before native allocation.
- [x] Run replay on a separate temporary simulation in a background task.
- [x] Display validation, mismatch, and replay failure diagnostics without replacing the active run.
- [x] Build and manually verify import/replay against an exported Phase 1B record while an active run is paused.

Manual end-to-end verification passed: the user exported a paused run, imported and replayed it through the UI, received `REPLAY VERIFIED` (2.148000 s, 10 nuclei, 12.2823% coverage), observed no viewport replacement, then resumed the original simulation and confirmed it completed successfully. This confirms active simulation state remained usable after replay.

### 1F-4 — Documentation and compatibility

- [x] Document the schema-v1 JSON shape, validation rules, replay boundary, and limitations in [the compatibility guide](phase-1f-compatibility.md).
- [x] Add a synthetic Phase 1B schema-v1 regression fixture and run it through the managed parser harness.
- [x] Update the roadmap to reflect verified implementation and remaining closeout.

## Acceptance criteria

- Existing schema-v1 Phase 1B records validate and import.
- Malformed, incomplete, unsupported, and numerically invalid records fail with actionable errors.
- A valid record replays in the same compatible build/runtime and matches final time and nucleus count exactly, with coverage within the stated tolerance.
- Replay never mutates the active simulation.
- Temporary native handles are released on all paths.
- Export format and existing Phase 1B behaviour remain unchanged.
- Existing native deterministic, rendering, and managed build/test suites continue to pass.

## Out of scope

- Mid-run RNG-state restoration or continuation.
- Cross-toolchain bitwise reproducibility.
- Full owner/arrival-field persistence or state hashing.
- New native C ABI functions.
- Physics, RNG, event-stream, or growth algorithm changes.
- Checkpoints, streaming timestep storage, and arbitrary schema migration chains.
