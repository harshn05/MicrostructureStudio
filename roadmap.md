# Microstructure Studio Roadmap

**Status:** Phase 1D completed and merged.  
**Planning principle:** Preserve the scientific model and verified numerical behaviour before adding performance optimizations or new physics.

This roadmap describes the intended evolution of Microstructure Studio. It is a planning document, not a claim that future capabilities are already implemented. Each phase should be delivered as a small, independently reviewable change with tests and recorded evidence.

## Current baseline

Completed foundations:

- **Phase 0A:** Scientific model contract and test architecture.
- **Phase 0B:** Reference solver and native correctness tests.
- **Phase 0C:** Native performance benchmark infrastructure.
- **Phase 0D:** Native profiling infrastructure.
- **Phase 0E:** Rendering optimization and equivalence tests.
- **Phase 1A:** Managed/native interop lifetime reliability using SafeHandle.
- **Phase 1B:** Reproducible run records, seed control, timestep history and JSON export.
- **Phase 1C:** Seeded global Poisson event stream, timestep-partition-independent nucleation, and deterministic growth/ownership comparisons.

Phase 1C establishes this reproducibility target within a compatible build/runtime: identical seed, configuration and final accumulated simulation time produce the same event stream and microstructure, independent of timestep partitioning. Cross-compiler and cross-standard-library bitwise identity is not promised.

## Guiding scientific and engineering rules

1. **The current model remains the reference model.** It is homogeneous stochastic nucleation followed by isotropic constant-velocity radial growth and earliest-arrival pixel ownership.
2. **Do not silently change the physics to improve a metric.** In particular, accept all generated nucleation events, including phantom nuclei that own no pixel centres. A phantom-free nucleation model, if ever needed, must be a separately specified and selectable physical model.
3. **Correctness before speed.** Every optimization must be compared against a trusted reference using complete owner/arrival state and rendered output, not screenshots alone.
4. **Reproducibility is a contract.** Record seed, dimensions, parameters, timestep sequence, final time, build/runtime identity where available, and relevant algorithm/schema versions.
5. **Measure before optimizing.** Keep simulation-step time and rendering time separate. Record machine, compiler, build mode and workload.
6. **Keep the native engine independent.** The C++ core must remain usable without Avalonia or .NET.
7. **Keep changes isolated.** One phase should have a clear scope, acceptance criteria and local verification commands.

---

## Phase 1D — Performance reassessment after event-based growth

**Status:** Complete and merged in PR #10.  
**Goal:** Quantify the performance cost of Phase 1C and recover performance without weakening deterministic results.

### Completed work

- [x] Added representative seeded stochastic workloads alongside the injected-grain benchmark workloads (three resolutions and three expected nucleus counts).
- [x] Captured benchmark and profiler CSV output with machine/compiler/build metadata and repeated-run statistics.
- [x] Added conservative row-wise circle/chord bounds to avoid scanning square bounding-box corners.
- [x] Preserved the exact pixel-centre distance test and earliest-arrival ownership comparison.
- [x] Added a row-scan candidate counter to the profiler.
- [x] Added deterministic reference-equivalence coverage for subpixel centres, domain edges, narrow radii, row tangencies and overlapping events.
- [x] User-reported local MSVC build and CTest suites pass.

### Observed performance evidence

On the user's local MSVC 1952 / C++17 environment (16 hardware threads; 2 warmups; 7 measured runs), the row-wise scan reduced candidate pixels compared with the original rectangular bounding-box scan by approximately:

| Workload | Bounding-box candidates | Row-scan candidates | Reduction |
|---|---:|---:|---:|
| 256², 64 injected grains | 122,274 | 100,490 | 17.8% |
| 512², 256 injected grains | 491,884 | 403,548 | 18.0% |
| 1024², 256 injected grains | 493,176 | 404,032 | 18.1% |
| 1024², stochastic, expected 64 nuclei | 266,149 | 212,660 | 20.1% |

For the 1024² stochastic expected-64 workload, the recorded growth-stage median changed from 1.019 ms in the earlier profile to 0.919 ms in the optimized profile (about 9.8%). Treat this timing as a local observation, not a universal speedup; the candidate-count reduction is the more direct algorithmic measure. Stochastic counts are Poisson outcomes, not forced counts (the fixed-seed expected-64 workload produced 54 nuclei).

### Acceptance criteria

- [x] Benchmark protocol and machine/compiler metadata are recorded.
- [x] Performance results include medians and spread across repeated runs.
- [x] Reference-equivalence tests cover the row-scan bounds and preserve exact ownership decisions.
- [x] Existing timestep-partition reproducibility tests continue to pass (per local CTest run).
- [x] No phantom nuclei are rejected or silently discarded.
- [x] Performance trade-offs and the limits of the timing comparison are documented.

**Constraints retained:** No OpenMP, no physics changes, and no spatial/tile indexing in this phase. Further acceleration should be considered only after a separate profile-driven design.

**Next:** Continue Phase 1E exception-safety review, render/API contract tests and final verification on branch `phase-1e/native-c-abi-hardening`. See [Phase 1E design](docs/phase-1e-native-c-abi-design.md).
## Phase 1E — Native C ABI hardening

**Status:** Audit/design complete; header, render-stride validation, initial API regression tests and production C ABI exception containment implemented on the feature branch. Initial local MSVC build and both registered CTest tests pass; final verification pending.

**Goal:** Make the native library safer to call from C, C#, and other future front ends.

### Work

- [ ] Review every exported function for null handles, invalid dimensions, invalid buffers and numeric edge cases.
- [x] Add defensive exception containment to production `extern "C"` entry points.
- [x] Make the public header valid C11 as well as C++17, if this can be done without breaking the existing ABI.
- [ ] Document ownership and lifetime rules for simulation handles and output buffers.
- [x] Review integer widths and overflow behaviour for dimensions, pixel counts and nucleus counts.
- [x] Strengthen the existing C compilation smoke test to reference every production declaration.
- [x] Add initial API tests for NaN/infinity, zero/negative/oversized timestep, null pointers, invalid dimensions, render stride and reset behaviour.

### Acceptance criteria

- [ ] C and C++ consumers compile against the public header.
- [ ] Invalid inputs fail safely and predictably.
- [ ] No exception escapes the C ABI.
- [ ] Existing managed integration and native numerical tests pass.
- [ ] No ABI change is made without a documented compatibility decision.

## Phase 1F — Run-record schema and replay workflow

**Goal:** Turn exported JSON records into useful, durable scientific experiment records.

### Work

- [ ] Review the current JSON schema and define explicit schema-version migration rules.
- [ ] Include application version, native engine version/commit, compiler/runtime identity where available, and configuration metadata.
- [ ] Add a record validation utility with clear error messages.
- [ ] Add import and replay of a run record using its recorded seed, configuration and timestep sequence.
- [ ] Verify replayed metrics and state against the source record.
- [ ] Distinguish exact replay within a compatible build from cross-build reproducibility.
- [ ] Consider optional periodic checkpoints only after a stable replay format exists.

### Acceptance criteria

- [ ] Valid records can be imported and replayed.
- [ ] Invalid or unsupported schema versions are rejected clearly.
- [ ] Replay checks nucleus count, final time, coverage and deterministic state where available.
- [ ] Export/import does not mutate an active simulation unexpectedly.
- [ ] Existing Phase 1B records have a documented compatibility path.

---

## Phase 2A — Grain statistics and scientific data export

**Goal:** Expose useful quantitative outputs without confusing coverage with current grain area.

### Work

- [ ] Compute current pixel area per grain from the owner array.
- [ ] Report grain count, area fractions, equivalent-circle radii and grain-size distributions.
- [ ] Report transformed coverage separately from current per-grain area.
- [ ] Add summary statistics such as mean, median, standard deviation and selected quantiles.
- [ ] Define perimeter and neighbour-count estimators, including their pixel-grid limitations.
- [ ] Export per-grain and aggregate statistics to CSV/JSON.
- [ ] Add time-series sampling for selected global metrics.

### Acceptance criteria

- [ ] Sum of per-grain pixel areas equals the number of currently owned pixels.
- [ ] Area fractions and coverage are separately named and correctly defined.
- [ ] Statistics are tested against small hand-constructed ownership maps.
- [ ] Exported data includes units, definitions and run identity.

## Phase 2B — Responsive managed application

**Goal:** Keep the Avalonia interface responsive during expensive simulations.

### Work

- [ ] Define a single-owner threading contract for each native simulation handle.
- [ ] Move stepping to a background worker without concurrent access to the same simulation state.
- [ ] Define safe pause, resume, reset, resize, parameter-change and shutdown semantics.
- [ ] Transfer completed frames to the UI through a bounded, explicit hand-off mechanism.
- [ ] Avoid unbounded frame queues and stale-frame accumulation.
- [ ] Add cancellation and exception propagation.
- [ ] Measure UI responsiveness and simulation throughput separately.

### Acceptance criteria

- [ ] No concurrent unsynchronized access to one native simulation.
- [ ] UI remains responsive during large workloads.
- [ ] Pause, reset, resize and close are safe during active computation.
- [ ] Managed/native lifecycle tests pass under repeated start/stop operations.

## Phase 2C — Conservative spatial acceleration

**Goal:** Reduce the number of grain/pixel candidate evaluations while preserving exact earliest-arrival ownership.

### Candidate approaches

- [ ] Tile or spatial-bin indexing for grains that can reach a tile.
- [ ] Conservative bounds for excluding grains that cannot improve a pixel's current arrival time.
- [ ] Reusable row/chord bounds and other measured scan optimizations.
- [ ] Incremental data structures only where their invalidation rules are provably correct.

### Acceptance criteria

- [ ] No grain capable of producing an earlier arrival is pruned.
- [ ] Exact owner and arrival comparisons pass against the reference path.
- [ ] Partition-independence tests continue to pass.
- [ ] Memory overhead and update costs are benchmarked.
- [ ] Approximate acceleration, if ever introduced, is explicitly separate and labelled.

## Phase 2D — Deterministic parallel execution

**Goal:** Explore multicore acceleration after the serial algorithm and ownership semantics are stable.

### Work

- [ ] Profile whether nucleation, growth, ownership reduction or rendering is the limiting stage.
- [ ] Design a race-free ownership update/reduction strategy.
- [ ] Define deterministic tie handling and grain ordering.
- [ ] Evaluate OpenMP or another portable parallel approach.
- [ ] Compare one-thread and multi-thread outputs over fixed seeds and workloads.

### Acceptance criteria

- [ ] No data races or undefined behaviour.
- [ ] Deterministic output within the documented build/runtime boundary.
- [ ] One-thread output matches the serial reference exactly.
- [ ] Scaling, memory use and overhead are reported across thread counts.

---

## Phase 3A — Alternative growth physics

**Goal:** Add scientifically distinct models as selectable alternatives without changing the current reference model.

### Candidate models

- [ ] Orientation-dependent anisotropic growth.
- [ ] Shape-harmonic growth fronts.
- [ ] Explicitly specified phantom-free or impingement-aware nucleation, if scientifically justified.
- [ ] Future curvature-driven or phase-field approaches only as separately designed models, not as modifications disguised as optimizations.

### Required design work

- [ ] Write a mathematical model contract before implementation.
- [ ] Define state variables, units, boundary conditions and assumptions.
- [ ] Define expected limiting cases and analytical/reference tests.
- [ ] Define how each model handles impingement, nucleation and grain ownership.
- [ ] Keep model selection explicit in the run configuration and exported records.

### Acceptance criteria

- [ ] Each model has its own documented equations and tests.
- [ ] Existing isotropic model results remain unchanged.
- [ ] Run records identify the selected model and its parameters.
- [ ] Model-specific limitations are visible to users.

## Phase 3B — 3D engine and visualization research

**Goal:** Evaluate a 3D extension without destabilizing the 2D application.

### Work

- [ ] Write a 3D scientific and data-model proposal.
- [ ] Estimate memory requirements for voxel ownership, arrival times and rendering.
- [ ] Prototype a small-domain 3D native solver independently.
- [ ] Evaluate VTK for volume, slice and grain-boundary visualization.
- [ ] Benchmark storage and compute requirements before committing to a full UI.
- [ ] Keep 3D APIs and data formats separate from the stable 2D C ABI unless a deliberate shared abstraction is justified.

### Acceptance criteria

- [ ] A documented feasibility report exists before full implementation.
- [ ] Small-domain numerical tests validate 3D geometry and ownership.
- [ ] Memory and performance budgets are explicit.
- [ ] 2D builds and tests remain unaffected.

---

## Suggested execution order

| Order | Phase | Main outcome |
|---:|---|---|
| 1 | **1D** | Measure and optimize Phase 1C performance |
| 2 | **1E** | Harden native API and C ABI |
| 3 | **1F** | Import, validate and replay run records |
| 4 | **2A** | Grain statistics and scientific exports |
| 5 | **2B** | Responsive background simulation |
| 6 | **2C** | Exact spatial acceleration |
| 7 | **2D** | Deterministic parallel execution |
| 8 | **3A** | Alternative selectable growth physics |
| 9 | **3B** | 3D feasibility and prototype |

The order may change if profiling or scientific requirements justify it, but dependencies and acceptance criteria should remain explicit.

## Definition of done for every phase

A phase is complete only when:

- [ ] Scope and design are documented before implementation.
- [ ] The implementation is isolated in a reviewable branch/PR.
- [ ] Focused automated tests are added or updated.
- [ ] Relevant existing test suites pass locally.
- [ ] Scientific behaviour and compatibility implications are reviewed.
- [ ] Performance claims include reproducible measurements.
- [ ] Documentation and run-record metadata are updated.
- [ ] The user reviews and explicitly merges the PR.

## Immediate next milestone

**Complete Phase 1E: Native C ABI hardening.**

Start with the API audit and compatibility contract in [the Phase 1E design](docs/phase-1e-native-c-abi-design.md). Preserve all existing exported signatures and scientific behaviour. Implement the header, exception-safety and input-validation changes in small, independently testable steps.
