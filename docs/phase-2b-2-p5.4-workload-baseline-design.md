# Phase 2B-2 P5.4 — Reproducible workload baseline

**Status:** Implementation and local verification complete in draft PR #25; awaiting review and merge  
**Branch:** `phase-2b-2/p5-reproducible-workload-baseline`  
**Parent:** P5.1–P5.3 merged on `main`  
**Scope:** Extend the existing opt-in native benchmark and add a controlled managed-worker/UI measurement path. No changes to simulation physics, production worker scheduling, UI frame cadence, or native algorithms.

## 1. Objective

Produce a repeatable baseline that separates:

1. native simulation-step throughput;
2. native RGBA render cost;
3. managed worker iteration and publication overhead;
4. UI dispatcher scheduling delay and snapshot presentation cost.

A replaced mailbox snapshot is not a lost simulation step. UI refresh rate must never be used as a proxy for simulation throughput.

## 2. Existing infrastructure to retain

The repository already has an opt-in `MicrostructureCoreBenchmarks` target in `native/CMakeLists.txt`, implemented by `tests/benchmarks/NativeBenchmarks.cpp`. It currently covers:

- 256², 512² and 1024² square domains;
- injected-grain cases with 16, 64 and 256 grains;
- fixed-seed stochastic cases with expected counts 4, 16 and 64;
- seed 12345, two warmups and seven measured fresh-simulation runs;
- separate step and render timings, with median/minimum/maximum output.

P5.4 should extend this harness instead of creating a competing native benchmark framework. Preserve the existing cases and CSV compatibility where practical; if the CSV schema changes, version/document the header and keep output machine-readable.

## 3. Native benchmark protocol

### Workloads

Retain the full existing 18-case matrix. Every run must record exact dimensions, workload type, injected count or expected stochastic count, seed, nucleation rate, velocity range, timestep, step count, final simulation time, warmup count and measured-run count.

For stochastic cases, the expected nucleus count is a Poisson expectation, not a forced final count. Record the actual nucleus count and coverage for every measured run; do not average away or imply identical stochastic outcomes unless the seed and compatible build produce them.

### Measurement

- Use `std::chrono::steady_clock` for all durations.
- Measure each native step independently and report total step time and steps/second for the measured step sequence.
- Measure RGBA rendering separately after a fixed render warmup.
- Keep setup, grain injection, simulation stepping, and rendering boundaries explicit. Do not include construction/setup in step throughput.
- Use fresh simulation instances for each independent measured repetition.
- Report median, minimum, maximum, and median absolute deviation (MAD) for run-level metrics. Keep per-step samples only if the output remains unambiguous.
- Do not claim a universal speedup from one host.

The chosen fixed step sequence must be long enough to avoid timing a handful of very short calls. Benchmark implementation should use a documented step count and fixed `dt`; it must not stop based on UI frame delivery or wall-clock completion.

## 4. Managed worker and UI protocol

Use the production `SimulationWorker`, `LatestSimulationSnapshotMailbox`, and P5.3 `UiResponsivenessMonitor` instrumentation. Do not alter the worker's production scheduling loop or the UI's 100 ms heartbeat. The opt-in UI control starts a 5-second observation only while the live simulation is running. It captures worker/mailbox/UI counter snapshots at the beginning and end, then writes a CSV through the normal save-file picker. The capture is cancelled if the session or run configuration changes, or if the worker is paused/stopped before the window ends. Natural simulation completion is accepted so short finite runs can still produce a valid observation.

For each representative domain, start the application normally, configure the intended domain/seed/parameters, start the simulation, allow it to settle, then select **Capture 5-second baseline**. Click capture shortly after starting the simulation. Keep the same session/configuration and do not pause/reset/change parameters. Natural completion during the five-second window is accepted. Record:

- worker step count delta and worker iteration count delta;
- worker cumulative step, render, and iteration durations;
- snapshot publication count delta;
- mailbox accepted, replaced, consumed and stale-rejected counter deltas;
- UI heartbeat count and scheduling-delay summary;
- UI-applied snapshot count, application duration and snapshot age summaries.

Keep two rates distinct:
- **worker step throughput:** completed worker steps divided by observation-window wall time;
- **UI presentation rate:** successfully applied snapshots divided by observation-window wall time.

A capacity-one mailbox replacement changes presentation counts only. It must not be described as a dropped simulation step.

The managed/UI measurement runs through the actual production worker and Avalonia dispatcher. A standalone managed fake session is suitable for deterministic tests, but not for the performance claim. The benchmark mode is opt-in and does not run automatically on application startup. The exported CSV reports interval deltas and averages; lifetime maximum counters are intentionally not presented as interval maxima. Heartbeat scheduling must be anchored immediately before starting the Avalonia dispatcher timer, not in the monitor constructor, so initial application setup is excluded from measured delay. Each subsequent expected due time advances from the preceding callback timestamp, matching `DispatcherTimer`'s callback-relative interval cadence. Advancing on a fixed wall-clock grid would turn a one-time first-tick phase offset into a persistent apparent delay. The monitor exposes an explicit schedule-start method and deterministic tests verify zero delay at the due timestamp and the expected delay after a late callback.

## 5. Environment metadata

Each report must include, where available:

- OS name/version and architecture;
- CPU model and logical processor count;
- native compiler identity/version and C++ standard;
- native build configuration and relevant CMake options;
- .NET runtime version, target framework and managed build configuration;
- application/native commit SHA;
- benchmark protocol/schema version;
- domain, seed, parameters, workload definition, warmups, measured repetitions and timing window.

If a field cannot be obtained reliably, report it as unavailable rather than guessing. Machine-specific metadata belongs in the generated report, not in source-controlled constants.

## 6. Statistics and output

- Use independent fresh runs as the statistical unit for native workload summaries.
- Report median, minimum, maximum and MAD. For even sample counts, median is the arithmetic mean of the two central sorted values.
- Report raw per-run observations in CSV so results can be independently re-aggregated.
- Emit a metadata section and a stable, documented CSV header, or a versioned JSON report plus raw CSV. Do not silently change units or column meanings.
- Never commit machine-specific measured timings as if they were universal project performance guarantees.

## 7. Acceptance criteria

- [x] Existing 18 native workload cases remain represented.
- [x] Native step throughput and render cost are reported separately.
- [x] Each measured run records seed/configuration and outcome metrics.
- [x] Warmup and repetition counts are explicit and identical across comparable cases.
- [x] Median, min, max and MAD can be independently recomputed from raw samples.
- [x] Native benchmark is compiled and executed locally; output CSV schema and runtime are verified.
- [x] Managed worker throughput is measured independently from UI presentation rate.
- [x] Mailbox replacement is reported as presentation hand-off, never as dropped simulation steps.
- [x] UI heartbeat delay, snapshot age and application duration are captured using P5.3 instrumentation.
- [x] Metadata identifies machine, compiler, build/runtime and source revision where available.
- [x] Benchmark is opt-in and has no effect on normal application startup or production simulation behaviour.
- [x] User-confirmed full managed correctness suite and Release application build pass after the heartbeat callback-relative cadence correction.
- [x] Fresh 800×600 production capture collected from source revision `00ddfaf4104146c786652dd70225faf60c003505` after the correction.

## 8. Managed verification evidence

The final 800×600 production-worker/Avalonia capture ran for 5.016 s on Windows 10.0.26300 (x64), .NET 11 Release, with 16 logical processors. It recorded 101 worker steps and iterations (20.13/s), 101 snapshot publications/accepted/consumed/UI-applied snapshots (20.13 UI snapshots/s), zero mailbox replacements and zero stale rejections. Average heartbeat scheduling delay was 4.81 ms across 47 callbacks; average UI snapshot application duration was 0.481 ms and average snapshot age was 0.149 ms. The capture was generated from source revision `00ddfaf4104146c786652dd70225faf60c003505`. These values describe one machine and one 800×600 workload; they are verification observations, not general performance guarantees.

The user confirmed that the full managed validation suite and Release application build pass after the heartbeat correction. The deterministic heartbeat tests cover an on-time callback, a late callback, and a subsequent callback on the callback-relative cadence without carrying forward the earlier phase offset.

## 9. Native benchmark implementation notes

The existing opt-in `MicrostructureCoreBenchmarks` target now runs 32 fixed steps per fresh simulation (32 × 1/32 s, preserving the 1.0 s observation horizon), after two warmup runs and across seven measured runs for each of the existing 18 cases. It emits schema-v2 CSV records: one raw row per metric per measured run and summary rows containing median, minimum, maximum and median absolute deviation (MAD). The data header has 14 columns: `record_type,workload,size,grains_or_expected_nuclei,seed,run_index,nucleation_rate,minimum_velocity,maximum_velocity,metric,value,minimum,maximum,mad`. Metadata records use the separate three-column form `metadata,key,value`. CPU model and machine name are read from Windows environment variables when available and otherwise reported as `unavailable`. Step throughput is computed from the complete fixed-step sequence; RGBA rendering remains measured separately after five warmup and thirty measured render iterations. Compiler, C++ standard, OS family, architecture, logical processor count, build configuration and source revision are emitted as metadata. CPU model and machine name are read from Windows environment variables when available; otherwise they are reported as unavailable.

The benchmark remains excluded from normal builds. Example MSVC build/run commands (from the repository root, using the existing configured build directory):

```cmd
cmake --build build_msvc --config Release --target MicrostructureCoreBenchmarks
build_msvc\\native\\Release\\MicrostructureCoreBenchmarks.exe > p5-native-baseline.csv
```

If the executable is emitted elsewhere by the active generator, use the target path reported by CMake. Validate the generated file before treating it as evidence:

```cmd
python tests\\benchmarks\\ValidateNativeBenchmarkCsv.py p5-native-baseline.csv
```

The validator checks the 14-column data schema, all 18 workloads, seven raw samples per metric, and independently recomputes median/minimum/maximum/MAD. Keep the resulting machine-specific CSV out of source control unless intentionally attached as verification evidence.

## 10. Explicit non-goals

No physics/model changes, algorithm optimization, OpenMP, spatial acceleration, frame cadence changes, buffer pooling, rendering-policy changes, or production worker scheduling changes. P5.4 collects evidence only.
