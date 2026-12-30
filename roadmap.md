# Microstructure Studio Roadmap

**Current release baseline:** The repository is preparing the Windows x64 v0.1.0 pre-alpha line. The shipped solver remains serial. Phase 2D is an experimental parallel candidate only; exact state equivalence has been demonstrated for the captured workloads, but broad speedups were not observed and process-memory/race-detector evidence remains incomplete.

**Status:** Phases 0A–0E, 1A–1F, Phase 2A-1 through 2A-4, Phase 2B-1, and Phase 2B-2 P1–P5.4 are implemented and merged. P5.4 reproducible workload baselines were merged in [PR #25](https://github.com/harshn05/MicrostructureStudio/pull/25) on 2026-12-25. Phase 2C tile-pruning experiment was completed and rejected for production use. Phase 2C.1 production row/chord profiling was completed and merged in [PR #30](https://github.com/harshn05/MicrostructureStudio/pull/30); the production solver remains unchanged. Phase 2C.2 isolated kernel benchmarking was completed and merged in [PR #34](https://github.com/harshn05/MicrostructureStudio/pull/34). The 957-observation Release capture was independently validated and documented in [the Phase 2C.2 results report](docs/phase-2c-2-kernel-benchmark-results.md); no production solver changes were made.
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
- **Phase 1D:** Profile-driven row-wise growth scan optimization, preserving exact pixel-centre ownership decisions.
- **Phase 1E:** Native C ABI hardening, C11 header smoke test, defensive exception boundaries and render arithmetic guards.
- **Phase 1F:** Run-record schema-v1 validation, isolated replay service, import/replay workflow and compatibility checks.
- **Phase 2A-1:** Bulk per-grain pixel ownership areas from the native owner array, retaining zero-area phantom grains.
- **Phase 2A-2:** Derived grain metrics, including domain area fraction, owned-area share, equivalent-circle radius and population summaries.
- **Phase 2A-3:** Area and equivalent-radius histograms with explicit binning, normalized frequency, probability density and separate phantom-grain accounting.
- **Phase 2A-4:** Scientific per-grain CSV and analysis JSON exports, separate from the replayable run-record JSON format.
- **Phase 2B-1:** Nucleation intensity based on currently available area, implemented through Poisson thinning and verified with native statistical tests and a live post-completion check.
- **Phase 2B-2 P1–P4:** Background worker ownership, bounded frame publication, lifecycle/resize transitions, export consistency and fault recovery.
- **Phase 2B-2 P5.1:** Repeated worker lifecycle stress coverage (25 cycles).
- **Phase 2B-2 P5.2:** Worker timing/counters and capacity-one snapshot mailbox diagnostics. Merged in [PR #23](https://github.com/harshn05/MicrostructureStudio/pull/23), merge commit `7eb0b75d731b8d0c7c566ceb73860ba114e6801a`; user-confirmed managed suite and Release build pass.

Phase 1C establishes this reproducibility target within a compatible build/runtime: identical seed, configuration and final accumulated simulation time produce the same event stream and microstructure, independent of timestep partitioning. Cross-compiler and cross-standard-library bitwise identity is not promised.

## Guiding scientific and engineering rules

1. **The current model remains the reference model.** It is homogeneous stochastic nucleation followed by isotropic constant-velocity radial growth and earliest-arrival pixel ownership.
2. **Do not silently change the physics to improve a metric.** Preserve zero-area phantom grains in the existing model. The available-area nucleation rule prevents new accepted events once no area remains available; it does not retroactively remove phantom grains accepted before completion.
3. **Correctness before speed.** Every optimization must be compared against a trusted reference using complete owner/arrival state and rendered output, not screenshots alone.
4. **Reproducibility is a contract.** Record seed, dimensions, parameters, timestep sequence, final time, build/runtime identity where available, and relevant algorithm/schema versions.
5. **Measure before optimizing.** Keep simulation-step time and rendering time separate. Record machine, compiler, build mode and workload.
6. **Keep the native engine independent.** The C++ core must remain usable without Avalonia or .NET.
7. **Keep changes isolated.** One phase should have a clear scope, acceptance criteria and local verification commands.
8. **Keep scientific exports distinct from replay records.** Analysis CSV/JSON reports statistics; run-record JSON captures the information required by the replay workflow.

---

## Phase 1D — Performance reassessment after event-based growth

**Status:** Complete and merged in PR #10.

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

## Phase 1E — Native C ABI hardening

**Status:** Complete and merged in PR #11 (merge commit `1a1705065d72198d40eb353a5af7531028cef383`).

### Completed

- [x] Audited production C ABI entry points and added defensive exception containment.
- [x] Made the public header C11-compatible while preserving exported signatures and Cdecl.
- [x] Extended the C11 smoke test to reference every production API declaration.
- [x] Added render-stride arithmetic guards and documented the legacy buffer-capacity limitation.
- [x] Added regression coverage for invalid dimensions, non-finite values, timestep limits, null pointers, render stride and reset behaviour.
- [x] Reviewed managed Cdecl imports and SafeHandle ownership.
- [x] User-reported local MSVC build and both registered CTest tests pass (2/2).

## Phase 1F — Run-record schema and replay workflow

**Status:** Implemented and locally verified; merged in PR #12.

### Completed work

- [x] Review the current JSON schema and define explicit schema-version acceptance and future migration rules.
- [x] Add a record validation utility with clear error messages.
- [x] Add managed validation tests for schema-v1 compatibility and invalid input categories.
- [x] Enforce documented 64 MiB input and 2,000,000 timestep limits without truncation.
- [x] Add isolated replay service using a temporary native simulation handle.
- [x] Add managed fake-session tests for replay order, mismatch reporting, zero-step records, and disposal on failure.
- [x] Add import and replay of a run record using its recorded seed, configuration and timestep sequence.
- [x] Verify replayed metrics against the source record using the actual native DLL.
- [x] Distinguish exact replay within a compatible build from cross-build reproducibility.
- [x] Preserve the existing Phase 1B schema-v1 PascalCase compatibility path.

### Deferred / future considerations

- [ ] Include application version, native engine version/commit, compiler/runtime identity where available, and configuration metadata in a future schema revision.
- [ ] Consider optional periodic checkpoints only after a stable replay format exists.

### Acceptance criteria

- [x] Valid records can be imported and replayed.
- [x] Invalid or unsupported schema versions are rejected clearly.
- [x] Replay checks nucleus count, final time and coverage; full deterministic pixel-state verification is unavailable through the current public ABI.
- [x] Export/import does not mutate an active simulation unexpectedly.
- [x] Existing Phase 1B schema-v1 records retain their PascalCase compatibility path.

---

## Phase 2A — Grain statistics and scientific data export

**Status:** Phase 2A-1 through 2A-4 complete and merged. Phase 2A-4 was included in the Phase 2B-1 integration PR #17; the earlier standalone PR #16 was closed as superseded.

**Goal:** Expose quantitative outputs without confusing historical transformed coverage with current grain ownership.

### Completed work

- [x] **Phase 2A-1:** Expose current pixel area per grain from the owner array through a bulk C ABI API; preserve zero-area phantom grains and distinguish current ownership from historical transformed coverage. See [Phase 2A-1 design](docs/phase-2a-1-grain-statistics-design.md).
- [x] **Phase 2A-2:** Define metric semantics and units; implement domain area fractions, owned-area shares, equivalent-circle radii and population summaries. See [Phase 2A-2 design](docs/phase-2a-2-derived-grain-metrics-design.md).
- [x] Report historical transformed coverage separately from current owned-domain fraction.
- [x] Add mean, median and population standard deviation for area and equivalent radius.
- [x] **Phase 2A-3:** Implement area and equivalent-radius histograms with explicit binning, normalized frequency, probability density and separate phantom-grain accounting. See [Phase 2A-3 design](docs/phase-2a-3-grain-size-histograms-design.md).
- [x] **Phase 2A-4:** Export per-grain CSV and self-describing analysis JSON with run metadata, aggregate statistics, distributions and metric definitions. See [Phase 2A-4 design](docs/phase-2a-4-scientific-data-export-design.md).
- [x] Preserve the existing replayable run-record JSON path as a separate schema and workflow.
- [x] User locally verified native CTest, managed tests and Release build.
- [x] User inspected application CSV and JSON exports: grain records, total owned area, area fractions, owned-area shares, phantom counts and histogram normalization were internally consistent.

### Deferred work

- [ ] Add selected distribution quantiles with documented definitions.
- [ ] Define perimeter and neighbour-count estimators, including their pixel-grid limitations.
- [ ] Add time-series sampling for selected global metrics.

### Acceptance criteria

- [x] Sum of per-grain pixel areas equals the number of currently owned pixels.
- [x] Area fractions and coverage are separately named and correctly defined.
- [x] Statistics are tested against small hand-constructed ownership maps.
- [x] Exported data includes units, definitions and run identity.

## Phase 2B — Responsive managed application

**Goal:** Keep the Avalonia interface responsive during expensive simulations.

### Phase 2B-1 — Available-area nucleation

**Status:** Complete and merged in PR #17.

- [x] Define nucleation intensity per unit currently available area.
- [x] Implement candidate events using a homogeneous upper-bound Poisson process and accept candidates only at pixels still available at the candidate birth time.
- [x] Preserve chronological event processing and the existing pixel-centre availability convention.
- [x] Stop accepting new nuclei when no pixels remain available.
- [x] Add native statistical verification against integrated available-pixel-time.
- [x] Verify locally with native CTest, managed tests and Release build.
- [x] Verify in the live application that nucleus count remains unchanged after the domain reaches 100% coverage and simulation continues.
- [x] Preserve and integrate the Phase 2A-4 scientific CSV/JSON export feature in the same `main` integration.

### Phase 2B-2 — Background simulation and UI responsiveness

**Status:** P1–P5.4 complete and merged. P5.4 was merged in [PR #25](https://github.com/harshn05/MicrostructureStudio/pull/25).

**Goal:** Keep the Avalonia interface responsive during expensive simulations while maintaining strict native-session ownership, bounded frame delivery, and safe lifecycle transitions.

#### P1 — Worker ownership foundation

**Status:** Complete and merged in [PR #18](https://github.com/harshn05/MicrostructureStudio/pull/18).

- [x] Introduce a dedicated simulation worker and injectable live-session abstraction.
- [x] Move active native handle creation, stepping, parameter changes, reset, rendering, metrics/statistics reads, and destruction onto the worker owner thread.
- [x] Serialize commands and acknowledge state-changing operations.
- [x] Migrate MainWindow to worker-produced snapshots; retain replay in an isolated temporary session.
- [x] Add managed worker tests for owner-thread access, pause behaviour, snapshot capture, fault propagation, and owner-thread disposal.

#### P2 — Bounded frame publication

**Status:** Complete and merged in [PR #19](https://github.com/harshn05/MicrostructureStudio/pull/19).

- [x] Add a thread-safe capacity-one latest-snapshot mailbox.
- [x] Replace an unconsumed UI snapshot with the newest snapshot without dropping simulation steps.
- [x] Tag snapshots with session generation, dimensions, and RGBA stride.
- [x] Reject stale-generation frames and validate dimensions, stride, and exact byte length before bitmap copy.
- [x] Add managed tests for latest-frame replacement, mailbox reset, generation rejection, and malformed frame layouts.
- [x] Verify UI responsiveness and repeated resolution changes locally.

#### P3 — Worker lifecycle and resize transitions

**Status:** Complete and merged in [PR #20](https://github.com/harshn05/MicrostructureStudio/pull/20).

- [x] Add awaitable worker shutdown while retaining synchronous disposal for non-UI callers.
- [x] Close command admission atomically during stopping/faulted transitions so commands cannot be stranded without a consumer.
- [x] Await owner-thread native cleanup before window closure and before creating a replacement resized session.
- [x] Test reset and parameter barriers queued behind an in-progress native step.
- [x] Test stop during an in-progress native step and verify disposal on the owner thread.
- [x] Stress repeated start/pause/resume/reset/stop/dispose cycles and verify exactly-once session disposal.
- [x] Preserve pre-resize run state: a running simulation resumes automatically on the new resolution; a paused simulation remains paused. A completed or faulted prior session is replaced with a fresh paused run.
- [x] Verify managed tests, Release application build, resize behaviour, viewport rendering, responsiveness, and shutdown locally.

#### P4 — Export consistency and fault recovery

**Status:** Complete in this PR.

- [x] Audit run-record and scientific export capture as atomic worker-owned snapshots, including configuration, metrics, timestep history, and grain-area data.
- [x] Keep asynchronous file pickers and disk writes outside the worker command loop.
- [x] Serialize export capture with reset and parameter changes; add a regression test proving a queued export receives one consistent post-reset snapshot.
- [x] Propagate worker failures from initialization, stepping, frame rendering/snapshot capture, and disposal.
- [x] Define UI recovery semantics: surface the fault and allow Reset to create a fresh paused session.
- [x] Add regression tests for initialization, stepping, rendering, disposal, and export/reset ordering.
- [x] Preserve replay and scientific export schemas and semantics.

#### P5 — Responsiveness and throughput evidence

**Status:** P5.1–P5.3 complete and merged. P5.3 merged in [PR #24](https://github.com/harshn05/MicrostructureStudio/pull/24), merge commit `248c0db76ee9d3a33fe155582569f38c20b89011`; user-confirmed full managed test suite and Release application build pass.

##### P5.1 — Lifecycle stress coverage

- [x] Expand worker lifecycle coverage to 25 repeated stress cycles.
- [x] Exercise four rounds of start, pause, reset, and parameter-change barriers per worker.
- [x] Verify command completion, exactly-once session disposal on the owner thread, and replacement only after prior-worker disposal.
- [x] User-confirmed full managed test suite pass, including the native grain-area test after adding `build_msvc\\native_bin` to the current CMD session's `PATH`.

##### P5.2 — Worker and mailbox instrumentation

**Status:** Complete and merged in [PR #23](https://github.com/harshn05/MicrostructureStudio/pull/23) (merge commit `7eb0b75d731b8d0c7c566ceb73860ba114e6801a`). User-confirmed managed test suite and Release build pass.

- [x] Add monotonic cumulative and maximum timing for native step, metrics reads, RGBA rendering, and complete worker iterations.
- [x] Add worker counts for steps, metrics reads, renders, iterations, and snapshot publications.
- [x] Timestamp snapshots using the monotonic Stopwatch clock for later frame-age measurement.
- [x] Count accepted mailbox publications, pending replacements, consumed snapshots, and stale-generation rejections.
- [x] Add managed assertions for worker timing fields and mailbox counter semantics.
- [x] User verifies the full managed suite and Release application build on the development machine.

##### P5.3 — UI responsiveness instrumentation

**Status:** Complete and merged in [PR #24](https://github.com/harshn05/MicrostructureStudio/pull/24) (merge commit `248c0db76ee9d3a33fe155582569f38c20b89011`). User-confirmed managed suite and Release build pass.

- [x] Add a 100 ms UI dispatcher heartbeat and measure scheduling delay against monotonic expected due times.
- [x] Measure valid snapshot application duration and publication-to-application-start age.
- [x] Count UI-applied snapshots independently from mailbox consumption and replacement.
- [x] Add focused managed tests for heartbeat delay, snapshot age, application timing and separate counters.
- [x] User verifies the full managed suite and Release application build.

##### P5.4 — Reproducible workload baseline

**Status:** Complete and merged in [PR #25](https://github.com/harshn05/MicrostructureStudio/pull/25). See [P5.4 workload baseline design](docs/phase-2b-2-p5.4-workload-baseline-design.md).

- [x] Extend the existing opt-in native benchmark while retaining its 18 seeded workload cases.
- [x] Report native step throughput and RGBA render cost separately, with raw repeated-run observations and median/min/max/MAD.
- [x] Add an opt-in 5-second production-worker/Avalonia observation capture; report worker throughput separately from UI presentation rate and mailbox replacement.
- [x] Capture P5.3 snapshot age and application duration for actual Avalonia UI runs.
- [x] Anchor heartbeat delay measurement to the actual dispatcher timer start; deterministic tests cover on-time, late, and callback-relative scheduling. User-confirmed managed suite passes.
- [x] Record native machine/compiler/build metadata and managed OS/architecture/runtime/build/source-revision metadata where available.

#### Phase 2B-2 acceptance criteria

- [x] One worker owns each live native simulation handle; all calls and destruction occur on its owner thread.
- [x] UI frame delivery is capacity-one and stale frames from retired generations are rejected.
- [x] Pause, reset, parameter changes, resize replacement, and shutdown use serialized/awaited lifecycle operations.
- [x] A running session resumes after resize; a paused session stays paused.
- [x] Export capture is demonstrably consistent across queued reset and parameter transitions; resize/shutdown command rejection is governed by worker lifecycle admission.
- [x] Fault recovery is tested for initialization, stepping, rendering/snapshot capture, and disposal.
- [x] Repeated lifecycle stress coverage completes 25 cycles with command completion, exactly-once owner-thread disposal, and safe worker replacement; all managed tests pass locally.
- [x] Fresh 800×600 production capture after the heartbeat correction: 5.016 s, 101 worker steps (20.13 steps/s), 101 UI snapshots (20.13 snapshots/s), zero mailbox replacements, zero stale rejections, 4.81 ms average heartbeat delay, 0.481 ms average snapshot application, and 0.149 ms average snapshot age. These are machine-specific observations, not performance guarantees.

**Constraints retained:** No OpenMP, no spatial/tile acceleration, no change to nucleation/growth/ownership physics, and no speculative frame-buffer pooling before measurement.

## Phase 2C — Conservative spatial acceleration

**Status:** Tile-pruning experiment completed and rejected for production use. The isolated prototype passed exact owner/arrival equivalence across 27 workload configurations, but every tested tile size was slower than the existing production row/chord solver. No tile-pruning code was integrated into the production solver. The design and benchmark evidence are retained in [the Phase 2C experiment record](docs/phase-2c-conservative-tile-pruning-design.md); see closed [PR #28](https://github.com/harshn05/MicrostructureStudio/pull/28).

**Decision:** Do not integrate the tested tile-summary/pruning approach. Revisit spatial acceleration only if new profiling identifies a concrete opportunity and a new design demonstrates benefit against the production row/chord implementation.

## Phase 2C.1 — Production row/chord growth profiling

**Status:** Complete and merged in [PR #30](https://github.com/harshn05/MicrostructureStudio/pull/30). Opt-in per-grain timing and batched counter accumulation were implemented without production solver changes.

### Delivered

- Added profile-only grain-setup and combined growth-traversal timing, plus row, candidate, arrival and ownership counters.
- Removed per-row/per-span timers and batched detailed counters per grain to reduce instrumentation perturbation.
- Added profile-enabled deterministic-reference coverage and a matched uninstrumented benchmark executable.
- Added versioned raw CSV output and automatic validation for 18 workloads × 7 measured observations.
- Added a reverse-order capture option to check execution-order confounding.
- Reverse-order Release capture validated 126 observations per variant and reported +3.5% aggregate pooled-median ratio delta. The earlier stochastic 1024²/64 +105.7% outlier did not reproduce (new median difference -0.1%).

### Measurement limitations

- The combined growth-traversal timer does not separate row/chord arithmetic from candidate processing.
- Whole-suite baseline and instrumented captures are sequential, not interleaved. Small per-workload differences remain noisy; the aggregate +3.5% is indicative, not a fully calibrated overhead estimate.
- No production optimization was justified or integrated. The profiling evidence motivates isolated kernel measurements in Phase 2C.2.

## Phase 2C.2 — Isolated arithmetic and ownership kernel benchmarking

**Status:** Complete and merged in [PR #34](https://github.com/harshn05/MicrostructureStudio/pull/34). The standalone kernels and deterministic workload foundation were merged in PRs #32 and #33, each with user-confirmed 1/1 focused CTest pass. The interleaved harness, raw CSV schema, independent validator and opt-in runner were merged in PR #34. The Release capture was independently reviewed; findings and measurement limitations are recorded in [the results report](docs/phase-2c-2-kernel-benchmark-results.md).

**Goal:** Separate the relative costs of growth arithmetic, strict ownership updates and memory locality without profiling or modifying the production simulation core.

### Benchmark families

- Geometry and arrival arithmetic: squared-distance calculation, square root, the production arrival-time expression, and the combined eligibility check.
- Ownership comparison/update: compare-only control and the production strict `candidate_arrival < arrival[pixel_index]` update rule, with deterministic 0%, 25%, 50% and 100% successful-update fractions.
- Memory locality: identical ownership work over contiguous row-major indices, deterministic 2D row-span indices, and a permuted version of the same row-span index set.
- Domain sizes: 256², 512² and 1024², with deterministic, pre-generated inputs.

### Measurement and implementation plan

- [x] Implement standalone squared-distance, square-root, arrival, combined eligibility, compare-only and strict ownership-update kernels under `tests/kernels/`, independent of `native/MicrostructureCore.cpp`.
- [x] Add deterministic contiguous, row-span and seeded-permutation index helpers, plus scalar-reference tests for arithmetic results, exact owner/arrival updates, strict ties, index validity and permutation reproducibility.
- [x] Add deterministic ownership workload generation for exact 0%, 25%, 50% and 100% update fractions, with unique/in-domain targets, full-domain initial arrays, seeded winner selection and exact state/count tests.
- [x] Add 3 warm-up and 11 measured blocks per comparison group, with deterministic per-block variant shuffling, recorded order seeds/positions, batch-level `steady_clock` timing and one pass per sample.
- [x] Export raw schema `2C2-kernel-v1` with compiler, build, host, source-revision, workload, update-count and timing metadata; the independent validator checks case/block/order coverage and derives median/min/max/MAD summaries without modifying raw observations.
- [x] Add an opt-in, `EXCLUDE_FROM_ALL` benchmark executable that compiles independently of the production core, plus CMD and PowerShell runners that build only the benchmark/test targets, run CTest, capture Release observations and validate the CSV.
- [x] Use 25% of domain pixels as unique candidates for each 256², 512² and 1024² case; contiguous, row-span and permuted row-span patterns share the same candidate count. Ownership rows report touched indices and the full separate owner/arrival array working set (12 bytes per pixel).
- [x] Run the opt-in correctness/benchmark workflow and capture the complete Release matrix; independently validate all 957 raw observations and 87 summary groups, then document findings and measurement limitations in [the results report](docs/phase-2c-2-kernel-benchmark-results.md).

### Observed results

The supplied capture contains 957 raw observations across 87 variants, with 11 measured samples per variant. Raw-to-summary recomputation matched all 87 rows exactly. On the 1024² compare-and-update workload at 100% updates, the permuted row-span median was 9.02 ns/candidate versus 2.24 for ordered row-span (about 4.0×). The result demonstrates access-order sensitivity in this isolated kernel only. Intermediate update fractions were often slower than 100%; branch predictability is a possible explanation but was not measured directly. The 512² arithmetic results were noisy.

See [Phase 2C.2 kernel benchmark results](docs/phase-2c-2-kernel-benchmark-results.md) for the capture environment, detailed medians, validation, and limitations.

### Constraints and acceptance criteria

- Production solver arithmetic, loop order, ownership/tie semantics, C ABI and physics remain unchanged.
- Benchmark targets are excluded from normal builds and do not link or compile the production simulation core.
- All input generation, allocation, state restoration and CSV output stay outside timed regions.
- Compared variants are interleaved in deterministic randomized blocks, and raw observations retain block/order positions.
- Correctness tests contain no machine-dependent timing thresholds.
- Results are treated as isolated-kernel evidence, not predicted whole-solver speedups. Any production experiment requires a separate design and exact correctness/equivalence plan.

## Phase 2D — Deterministic parallel execution

**Status:** Design merged in PR #36. Stage 1 correctness prototype was merged in [PR #37](https://github.com/harshn05/MicrostructureStudio/pull/37). Stage 2 benchmark implementation and owner-run Windows Release capture are complete in [PR #38](https://github.com/harshn05/MicrostructureStudio/pull/38); the 1,188-row capture and 108-row derived summary were independently validated, and results are documented in [the Phase 2D benchmark results report](docs/phase-2d-parallel-growth-benchmark-results.md). Exact state equivalence passed for all 198 measured blocks. The measured row-parallel candidate did not provide broad speedups, so production remains serial. Memory-use and race-detector evidence remain open.

**Evidence-based focus:** Phase 2C.1 indicates that row/chord plus candidate traversal dominates the measured growth stage in representative 1024² workloads. The first experiment will evaluate parallelizing rows within one grain while retaining serial grain order. This avoids concurrent updates to the same pixel across different grains and preserves the per-pixel candidate order, provided shared counters are reduced correctly.

### Work

- [x] Implement an opt-in, test-only row-parallel growth candidate; keep the shipped library serial.
- [x] Reduce transformed-pixel and diagnostic counters safely after each grain's row work.
- [x] Verify exact owner/arrival state, tie handling, coverage, rendering and fixed-seed reproducibility against the serial reference.
- [x] Evaluate OpenMP only for the experimental target; normal builds must not require it.
- [x] Build the separate uninstrumented serial and OpenMP benchmark libraries and pass the dynamic-loading/state-equivalence contract test (1/1).
- [x] Capture serial and 1/2/4/8/16-thread Release timings with randomized interleaved measurement blocks: 18 workloads, 11 measured blocks per workload, 1,188 raw observations.
- [x] Independently validate all raw observations and derive 108 summary rows with paired speedup, efficiency, spread and small-workload regression summaries.
- [x] Document workload-level scaling, observed regressions, measurement limitations and the decision to retain the production serial solver in [the results report](docs/phase-2d-parallel-growth-benchmark-results.md).
- [ ] Measure benchmark process memory use; installed host RAM is not a substitute for process memory measurements.
- [ ] Run a suitable race-detector/sanitizer check where supported, or document the available toolchain limitation.

### Acceptance criteria

- [ ] No data races or undefined behaviour (no dedicated race-detector/sanitizer result is available yet).
- [x] Deterministic output and exact serial-reference equivalence for all tested thread counts and all 198 measured blocks.
- [x] Default production library, C ABI, UI and physics remain unchanged.
- [x] Scaling, paired measurement spread and workload regressions are reported; [process memory measurement](docs/phase-2d-parallel-growth-benchmark-results.md#6-memory-and-safety-evidence-limitations) remains open.
- [x] Production integration was evaluated against the measured results and rejected for this candidate; production remains serial.

## Phase 3A — Alternative growth physics

**Goal:** Add scientifically distinct models as selectable alternatives without changing the current reference model.

### Candidate models

- [ ] Orientation-dependent anisotropic growth.
- [ ] Shape-harmonic growth fronts.
- [ ] Any alternative impingement/nucleation model must be explicitly specified and scientifically justified.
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

| Order | Phase | Main outcome | Status |
|---:|---|---|---|
| 1 | **1D** | Measure and optimize Phase 1C performance | Complete |
| 2 | **1E** | Harden native API and C ABI | Complete |
| 3 | **1F** | Import, validate and replay run records | Complete |
| 4 | **2A** | Grain statistics, histograms and scientific exports | Complete |
| 5 | **2B-1** | Available-area nucleation | Complete |
| 6 | **2B-2 P1–P3** | Worker ownership, bounded frames, lifecycle and resize transitions | Complete |
| 7 | **2B-2 P4** | Export consistency and fault recovery | Complete |
| 8 | **2B-2 P5.1** | Repeated worker lifecycle stress coverage | Complete |
| 9 | **2B-2 P5.2** | Worker and mailbox instrumentation | Complete |
| 10 | **2B-2 P5.3** | UI responsiveness instrumentation | Complete |
| 11 | **2B-2 P5.4** | Reproducible workload baseline | Complete and merged in PR #25 |
| 12 | **2C** | Tile-pruning experiment | Rejected for production use; evidence retained |
| 13 | **2C.1** | Profile production row/chord growth path | Complete and merged in PR #30 |
| 14 | **2C.2** | Isolated arithmetic and ownership kernel benchmarking | Complete and merged in PR #34; findings documented |
| 15 | **2D** | Deterministic parallel execution | Stage 1 merged; Stage 2 capture and results documented in PR #38; memory/race evidence pending |
| 16 | **3A** | Alternative selectable growth physics | Planned |
| 17 | **3B** | 3D feasibility and prototype | Planned |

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

**Complete the remaining Phase 2D resource and safety evidence; keep production serial.**

The Stage 2 Release capture and independent CSV validation are complete in [PR #38](https://github.com/harshn05/MicrostructureStudio/pull/38), with findings in [the Phase 2D results report](docs/phase-2d-parallel-growth-benchmark-results.md). The experiment passed exact state equivalence but showed broad performance regressions, so no production integration is justified. The remaining Phase 2D work is process-memory measurement and suitable race-detector/sanitizer evidence. Do not enable the experimental OpenMP path in the shipped solver.
