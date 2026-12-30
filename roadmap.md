# Microstructure Studio Roadmap

This document tracks **work that is not yet complete**. Implemented capabilities are listed briefly for context; their design, implementation details, test methodology and historical measurements belong in the linked project documentation.

## Current project state

The current production application is a Windows x64 Avalonia/.NET 11 desktop application backed by a native C++17 simulation engine. The shipped solver is serial.

The scientific reference model is continuous stochastic nucleation over currently available area, isotropic constant-velocity radial growth, and earliest-arrival pixel ownership sampled at pixel centres. Its assumptions and numerical semantics are defined in the [Scientific Model Contract](SCIENTIFIC-MODEL-CONTRACT.md).

**Planning rule:** Preserve the verified reference model and numerical behaviour. New physics and performance experiments must remain explicit alternatives until independently justified and validated.

## Implemented features

The following capabilities are implemented in the current codebase. This is a feature inventory, not a list of outstanding tasks.

### Simulation and native engine

- Continuous stochastic nucleation with available-area Poisson thinning.
- Isotropic radial grain growth and earliest-arrival pixel ownership.
- Deterministic seeded event generation and timestep-partition-independent simulation within a compatible build/runtime.
- Optimized row-wise growth traversal with the existing ownership semantics preserved.
- RGBA framebuffer rendering and rendering-equivalence verification.
- A C-compatible native API with defensive error boundaries and a C11 header check.
- Native deterministic-reference, rendering-equivalence, spatial-support and standalone-kernel contract tests.

### Managed application

- Avalonia desktop UI with a dedicated worker owning each live native simulation session.
- Serialized lifecycle operations, safe native-handle ownership, resize transitions and orderly shutdown.
- Capacity-one latest-frame delivery with generation checks and frame validation.
- Worker fault propagation and reset-based recovery.
- Versioned run-record validation, import and replay.
- Grain areas, derived statistics, histograms, and scientific CSV/JSON exports.
- Worker and UI responsiveness observations.

### Measurement and experimental infrastructure

- Reproducible native solver and rendering benchmarks.
- Instrumented profiling with an uninstrumented comparison workload.
- Standalone arithmetic and ownership-kernel contracts and benchmarks.
- An opt-in Phase 2D serial/OpenMP correctness and benchmark experiment.

Implementation and verification details are maintained in the [managed guide](managed/README.md), [native guide](native/README.md), and [test documentation](tests/README.md).

## Completed engineering decisions

These experiments are complete. Their outcomes are recorded here so future work does not repeat rejected approaches without new evidence.

| Area | Outcome | Consequence |
|---|---|---|
| Phase 2C tile pruning | Exactness checks passed, but the tested tile sizes were slower than the production row/chord traversal. | Do not integrate the tested tile-pruning approach into the production solver without a new profile-backed design. |
| Phase 2C.1 profiling | Production row/chord growth traversal was profiled; instrumentation overhead and measurement limitations were documented. | Use the profiling evidence to guide experiments, not as a reason by itself to change production code. |
| Phase 2C.2 isolated kernels | Standalone arithmetic, ownership and memory-order workloads were benchmarked. Results do not establish whole-solver speedups. | Treat kernel measurements as diagnostic evidence only. |
| Phase 2D row-parallel candidate | Exact state equivalence passed for captured workloads, but broad performance regressions were observed. | Keep the shipped solver serial. Do not enable the experimental OpenMP path in production based on the current evidence. |

Detailed methods, raw-data schemas, validators and limitations remain in [spatial tests](tests/spatial/README.md), [profiling](tests/profiling/README.md), [kernel benchmarks](tests/kernels/README.md), and the [Phase 2D experiment guide](tests/phase2d/README.md).

## Future work

Only items below are outstanding. Completed work is intentionally not repeated as phase-by-phase checklists.

### 1. Run-record metadata evolution

**Goal:** Improve provenance for future run-record schema versions without breaking existing schema-v1 records.

- [ ] Define a versioned schema revision that can include application version, native engine version/commit, compiler and runtime identity, and relevant configuration metadata.
- [ ] Specify migration and compatibility behaviour before changing the format.
- [ ] Add fixtures and validation/replay tests for old and new schema versions.
- [ ] Consider optional periodic checkpoints only after the revised replay contract is stable.

**Constraint:** Keep schema-v1 compatibility. Do not silently reinterpret or rewrite existing records.

### 2. Phase 2D resource and concurrency evidence

**Goal:** Complete the outstanding evaluation of the experimental row-parallel candidate. This work does not imply production integration.

- [ ] Measure peak process memory for the serial and experimental parallel benchmark variants under the same workload matrix.
- [ ] Run a suitable race detector or concurrency sanitizer where supported.
- [ ] If the available Windows/toolchain combination cannot provide meaningful race-detection evidence, document the limitation and identify a supported alternative environment.
- [ ] Record toolchain, commands, workload, capture output and limitations so the result is reproducible.

**Production boundary:** The shipped `MicrostructureCore` target remains serial. Reconsider integration only if new evidence demonstrates a meaningful workload-level benefit, acceptable memory use, race-free behaviour, and exact reference equivalence.

### 3. Phase 3A: Alternative growth physics

**Goal:** Add scientifically distinct growth models as selectable alternatives without changing the existing isotropic reference model.

Candidate research areas:

- [ ] Orientation-dependent anisotropic growth.
- [ ] Shape-harmonic growth fronts.
- [ ] Alternative impingement or nucleation rules, if supported by a separately justified scientific model.
- [ ] Curvature-driven or phase-field approaches as independent models, not as optimizations of the current solver.

Before implementation:

- [ ] Write a mathematical model contract defining equations, state variables, units, boundary conditions and assumptions.
- [ ] Define analytical limits and independent reference tests.
- [ ] Specify model-specific nucleation, impingement and ownership semantics.
- [ ] Define explicit model selection in run configuration and exported records.

Acceptance criteria:

- [ ] Each model has its own documented equations, assumptions and tests.
- [ ] Existing isotropic-model results remain unchanged.
- [ ] Run records identify the selected model and its parameters.
- [ ] Model-specific limitations are visible to users.

### 4. Phase 3B: 3D feasibility

**Goal:** Establish whether a 3D engine and visualization path are feasible before committing to a full application implementation.

- [ ] Prepare a 3D scientific and data-model proposal.
- [ ] Estimate memory requirements for voxel ownership, arrival-time storage and visualization.
- [ ] Prototype a small-domain 3D native solver independently.
- [ ] Evaluate VTK for volume, slice and grain-boundary visualization.
- [ ] Benchmark storage and compute requirements and report practical limits.
- [ ] Keep 3D APIs and data formats separate from the stable 2D C ABI unless a shared abstraction is deliberately justified.

Acceptance criteria:

- [ ] A feasibility report exists before full implementation.
- [ ] Small-domain tests validate 3D geometry and ownership.
- [ ] Memory and performance budgets are explicit.
- [ ] Existing 2D builds and tests remain unaffected.

## Engineering completion criteria

A future work item is complete when:

1. Its scope, assumptions and design are documented before implementation.
2. The implementation is isolated in a reviewable change.
3. Focused automated tests are added or updated.
4. Relevant existing correctness suites pass.
5. Scientific behaviour, compatibility and production boundaries are reviewed.
6. Performance claims are backed by reproducible measurements.
7. Documentation and run-record metadata are updated where applicable.

## Suggested order

1. Complete Phase 2D memory and concurrency evidence, while keeping production serial.
2. Design run-record metadata evolution and its compatibility tests.
3. Develop alternative growth physics as a separately selectable model (Phase 3A).
4. Conduct 3D feasibility research and a small independent prototype (Phase 3B).

This order is provisional. Scientific requirements or new measurements may justify changing it, but existing model semantics and correctness contracts must remain explicit.
