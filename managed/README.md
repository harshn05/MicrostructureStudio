# Managed Application Layer

This directory contains the managed application layer of Microstructure Studio. It is the .NET 11 / Avalonia desktop application that provides the user interface, owns the live simulation session, communicates with the native C++ engine, and turns native simulation state into presentation, statistics, replay records, and exports.

The native numerical solver is not implemented here. The managed layer calls the C ABI exported by `MicrostructureCore.dll` through P/Invoke. The two layers have deliberately separate responsibilities:

- **Managed layer (`managed/`)**: application startup, UI, worker-thread lifecycle, native interop, snapshot delivery, run-record validation and replay, grain statistics, analysis export, and responsiveness diagnostics.
- **Native layer**: stochastic nucleation, radial growth, pixel ownership, coverage, RGBA rendering, and native grain-area queries.

## Architecture at a glance

```text
Program.cs
  |
  v
App.cs
  |
  v
MainWindow.axaml + MainWindow.axaml.cs
  |
  +---- UI commands (start, pause, reset, parameters, dimensions)
  |          |
  |          v
  |      SimulationWorker (dedicated owner thread)
  |          |
  |          v
  |      NativeLiveSimulationSession
  |          |
  |          v
  |      NativeMethods (P/Invoke)
  |          |
  |          v
  |      MicrostructureCore.dll
  |
  +<--- SimulationWorkerSnapshot
             |
             v
      LatestSimulationSnapshotMailbox
             |
             v
      UI dispatcher / WriteableBitmap

Run record JSON ---> SimulationRunRecordValidator ---> SimulationReplayService
                                                       |
                                                       v
                                                isolated native session

Native grain areas ---> GrainStatisticsService
                           |
                           +--> GrainStatisticsCalculator
                           |
                           +--> GrainSizeHistogramCalculator
                                      |
                                      v
                              ScientificDataExporter
                                      |
                                      +--> CSV
                                      +--> JSON
```

The worker owns the live native simulation handle and serializes access to it. The UI does not call the native solver directly while a simulation is running. Instead, the worker publishes snapshots, and the UI consumes the newest pending snapshot through a capacity-one mailbox. Replay creates a separate temporary native session rather than disturbing the live session.

## File-by-file guide

### Application startup and project configuration

#### `Program.cs`

The executable entry point.

- Marks `Main` with `[STAThread]`, as required by the desktop UI platform integration.
- Builds the Avalonia application using `AppBuilder.Configure<App>()`.
- Selects the platform implementation through `UsePlatformDetect()`.
- Enables Avalonia trace logging.
- Starts the classic desktop application lifetime and passes through command-line arguments.

This file is intentionally small. It bootstraps Avalonia and delegates application/window setup to `App`.

#### `App.cs`

The Avalonia `Application` implementation.

- Installs the Fluent theme in `Initialize()`.
- Creates `MainWindow` when Avalonia reports a classic desktop application lifetime.
- Calls the base framework-initialization completion method after application setup.

It is the application-level composition point; it does not own simulation state or numerical work.

#### `AssemblyInfo.cs`

Contains the `InternalsVisibleTo("MicrostructureStudio.ManagedTests")` assembly attribute.

This grants the managed test assembly access to internal implementation types without making those types public application API. It allows focused tests of worker coordination, validation, calculators, and other managed internals.

#### `MicrostructureStudio.csproj`

Defines the managed application build and publish configuration.

Key settings:

- `OutputType=WinExe`: build a Windows GUI executable.
- `TargetFramework=net11.0`: target .NET 11.
- `RuntimeIdentifier=win-x64`: publish for 64-bit Windows.
- `SelfContained=true`: include the .NET runtime in the deployment.
- `PublishSingleFile=true`: bundle the managed application into a single-file executable.
- `IncludeNativeLibrariesForSelfExtract` and `IncludeAllContentForSelfExtract`: include native libraries and required content in the single-file publish model.
- `EnableCompressionInSingleFile=true`: enable single-file bundle compression.
- Nullable reference types and implicit usings are enabled.
- Avalonia, Avalonia.Desktop, and Avalonia.Themes.Fluent are package references, all pinned to 12.2.0.

The native `MicrostructureCore.dll` remains a separately deployed application component beside the published executable; the project settings do not turn the C++ engine into managed code.

### Main window and UI

#### `MainWindow.axaml`

The declarative Avalonia XAML for the main window.

It defines:

- The window class, title, initial size, minimum size, background, and foreground.
- Shared styles for section labels, text boxes, and buttons, including the primary-button style.
- The visual layout and named controls consumed by `MainWindow.axaml.cs`.

This file describes the UI tree and appearance. Event handling, validation, simulation commands, file dialogs, image updates, and other behaviour live in the code-behind.

#### `MainWindow.axaml.cs`

The main UI controller and integration point for the managed application.

Its responsibilities include:

- Establishing default simulation dimensions, seed, nucleation rate, and velocity limits.
- Wiring up controls for applying parameters, changing dimensions, starting/pausing, resetting, creating a new seed, importing/replaying run records, and exporting run or analysis data.
- Managing the simulation viewport, including zoom, pointer-wheel zoom, panning, cursor state, and control-panel visibility.
- Creating and replacing the `SimulationWorker` when a simulation session or domain changes.
- Subscribing to worker snapshots and transferring them to the UI thread.
- Validating incoming frames before copying RGBA rows into an Avalonia `WriteableBitmap`.
- Updating the status text with simulation time, nucleus count, coverage, completion, or fault information.
- Reading and validating UI parameter values before issuing worker commands.
- Coordinating graceful shutdown so the worker stops and releases the native session before the window fully closes.
- Capturing the managed worker/UI baseline observation and exporting its CSV diagnostics.
- Coordinating run-record import, validation, replay, and export, along with grain CSV and analysis JSON/CSV exports.

The window is UI-thread-owned. It does not run the native time-stepping loop itself. It communicates with the worker through asynchronous commands and consumes immutable worker snapshots.

### Live simulation ownership and native interop

#### `SimulationWorker.cs`

Implements the dedicated owner thread for the live simulation.

Important types declared in this file:

- `SimulationMetrics`: compact simulation time, nucleus count, and coverage values.
- `SimulationWorkerDiagnostics`: counters and timing accumulators for worker stepping, metrics reads, rendering, iterations, and snapshot publication.
- `SimulationWorkerSnapshot`: the generation-tagged state sent from the worker to the UI, including configuration, state, metrics, timestep history, RGBA frame, optional grain areas, diagnostics, timestamp, and error information.
- `SimulationWorkerState`: the worker lifecycle states.
- `ILiveSimulationSession` and `ILiveSimulationSessionFactory`: abstractions around the live native session, allowing the worker to be tested without hard-wiring every test to the native DLL.
- `SimulationWorker`: command queue, dedicated thread, simulation loop, snapshot production, diagnostics, and shutdown.
- `NativeLiveSimulationSessionFactory` and `NativeLiveSimulationSession`: production adapters to the native engine.
- `SimulationResizePolicy`: determines whether a simulation that was running before a resize should resume afterward.

The worker accepts commands such as start, pause, reset, configure-and-reset, parameter changes, and snapshot capture. Commands are executed on the owner thread so that operations against the native session are serialized.

While running, the worker advances the engine using measured elapsed time, reads metrics, records the timestep sequence, and publishes a snapshot. It stops advancing when paused or completed. Exceptions fault the worker, are included in a diagnostic snapshot, and cause pending commands to fail. Native-session disposal takes place in the worker's cleanup path.

The production factory creates a `SimulationSafeHandle`, and the live-session adapter uses `NativeMethods` for parameter changes, reset, stepping, metric reads, RGBA rendering, and grain-area queries.

#### `NativeMethods.cs`

The P/Invoke boundary between C# and `MicrostructureCore.dll`.

It declares the C ABI entry points using `DllImport` and the C calling convention:

| Managed method | Native entry point | Purpose |
|---|---|---|
| `Create` | `ms_create` | Create a native simulation and wrap its pointer in a safe handle. |
| `DestroyNative` | `ms_destroy` | Destroy the native simulation. |
| `Reset` | `ms_reset` | Reset the engine with a seed. |
| `SetParameters` | `ms_set_parameters` | Set nucleation rate and velocity limits. |
| `Step` | `ms_step` | Advance the simulation by a time increment. |
| `RenderRgba` | `ms_render_rgba` | Render the current owner field into a caller-provided RGBA buffer. |
| `GetNucleusCount` | `ms_get_nucleus_count` | Read the number of grains/nuclei. |
| `GetSimulationTime` | `ms_get_simulation_time` | Read accumulated simulation time. |
| `GetCoverage` | `ms_get_coverage` | Read historical transformed coverage. |
| `GetGrainAreaPixels` | `ms_get_grain_area_pixels` | Query per-grain pixel areas into a caller-provided array. |

This file is deliberately a thin ABI declaration layer. It does not implement simulation algorithms or interpret the scientific results.

#### `SimulationSafeHandle.cs`

Owns one native simulation pointer using .NET's `SafeHandleZeroOrMinusOneIsInvalid`.

- Takes ownership of a valid native pointer.
- Releases the native object through `NativeMethods.DestroyNative`.
- Lets the runtime guarantee release through the safe-handle lifecycle, including managed exception paths.

The live and replay session adapters hold this safe handle rather than managing raw native pointers independently.

#### `LatestSimulationSnapshotMailbox.cs`

Provides the thread-safe, capacity-one hand-off between the simulation worker and UI dispatcher.

- `Reset` selects the active session generation and clears any pending snapshot.
- `Publish` accepts snapshots only from the active generation.
- If a snapshot is already pending, a newer one replaces it instead of building an unbounded queue of stale frames.
- `TryTake` removes the newest pending snapshot for UI consumption.
- `Diagnostics` exposes accepted publications, replaced pending snapshots, consumed snapshots, and rejected stale-generation snapshots.

The same file contains `SimulationFrameValidator`, which rejects snapshots with the wrong generation or dimensions, non-positive expected dimensions, an inadequate RGBA stride, or a buffer length inconsistent with stride × height. This protects the UI bitmap-copy path from stale or malformed frames.

### Grain statistics and distributions

#### `GrainStatisticsService.cs`

Bridges the native per-grain area query and managed arrays.

The native API uses a two-call sizing pattern:

1. Query the required grain count with a null destination and zero capacity.
2. Allocate a managed `ulong[]` of that size.
3. Query again to fill the array.
4. Verify that the returned count matches the original requirement.

It rejects counts above the managed array limit and detects a count change between the sizing and fill calls. A delegate-based overload keeps this boundary testable without loading the native DLL.

#### `GrainStatisticsCalculator.cs`

Computes descriptive statistics from the per-grain pixel-area array.

For each grain it produces:

- Grain ID.
- Area in pixels.
- Fraction of the complete simulation domain.
- Share of currently owned pixels, when at least one pixel is currently owned.
- Area-equivalent radius, calculated as `sqrt(area / π)` pixels.

It also calculates population summaries (mean, median, and population standard deviation) for area and equivalent radius, together with current owned-domain fraction and historical transformed coverage.

The calculator validates positive dimensions, coverage range, checked domain-area arithmetic, checked summation of grain areas, and that total grain area cannot exceed the domain pixel count. Zero-area grains remain represented in the grain list; their equivalent radius is zero.

#### `GrainSizeHistogramCalculator.cs`

Builds area and equivalent-radius distributions from a per-grain area array.

Supported choices:

- Metric: grain area or area-equivalent radius.
- Binning: fixed bin width or fixed bin count.

The result records bin edges, grain count per bin, normalized frequency, and probability density. Zero-area grains are counted separately as zero-area phantoms and excluded from positive-size histogram bins. Configuration and computed ranges are validated, including finite positive bin widths, allowed bin counts, bin-edge validity, and count conservation. A one-million-bin ceiling prevents pathological allocation requests.

The output is a pair of distributions, one for area (pixel²) and one for equivalent radius (pixels).

### Run records, validation, and replay

#### `SimulationRunRecord.cs`

Defines the versioned run-record data model:

- `RunConfiguration`: schema version, seed, dimensions, nucleation rate, minimum/maximum velocity, and creation timestamp.
- `RunMetrics`: final simulation time, nucleus count, and coverage.
- `SimulationRunRecord`: configuration, ordered timestep sequence, final metrics, and a reproducibility note.

This is the serialized description of a run. It stores the inputs and timestep schedule needed to attempt a replay; it does not store the complete pixel-owner or arrival-time fields.

#### `SimulationRunRecordValidator.cs`

Parses and validates imported run-record JSON before replay.

It checks:

- The document is a JSON object with required configuration and metrics objects.
- Duplicate JSON property names are rejected recursively.
- Schema version is supported (currently version 1).
- Seed, dimensions, parameter values, and UTC creation timestamp have valid types and values.
- Dimensions and model parameters stay within supported bounds.
- The timestep list exists, is within the maximum step count, and every step is finite, positive, and no greater than the supported per-step maximum.
- The accumulated binary64 sum of the ordered timestep list exactly matches the recorded simulation time.
- Metrics are finite and in their valid ranges.
- The reproducibility note is present and is a string.
- JSON input size and parser depth stay within configured limits.

On success it returns a `ValidatedSimulationRunRecord`, with the timestep list exposed as a read-only collection. On failure it returns an explanatory validation error rather than passing untrusted values to the simulation engine.

#### `SimulationReplayService.cs`

Replays a validated run in a separate, temporary native simulation session.

- Creates a new replay session using the recorded dimensions and seed.
- Applies the recorded model parameters.
- Replays the recorded timestep sequence in order.
- Reads actual simulation time, nucleus count, and coverage.
- Compares those values with the recorded metrics and reports success, mismatch, or failure, with diagnostic messages.

The temporary session is disposed after the operation. This isolates replay from the live UI simulation. The current replay verification is metric-based; it does not compare full pixel-owner or arrival-time arrays.

### Export and performance observation

#### `ScientificDataExporter.cs`

Builds analysis export snapshots and serializes grain-level statistics and histogram data.

It provides:

- A JSON representation of the analysis snapshot, formatted for readability.
- A CSV representation with one row per grain and columns for grain identity, area, domain fraction, owned-area share, equivalent radius, phantom flag, run metrics, domain dimensions, seed, nucleation rate, and velocity limits.
- Invariant-culture numeric formatting and CSV escaping for fields containing commas, quotes, or line breaks.

The exporter consumes already calculated managed snapshots. It does not query the native engine or calculate the simulation itself.

#### `ManagedWorkloadObservation.cs`

Represents a timed observation window for the managed worker, snapshot mailbox, and UI.

It stores the start/end timestamps and UTC times, domain and simulation configuration, source revision, machine/runtime metadata, and start/end diagnostic counters. Its CSV output includes deltas and rates for worker steps and iterations, snapshot publications and consumption, mailbox replacements/stale rejections, UI heartbeats, and applied snapshots, along with accumulated/average timing measurements.

The class is intended for managed responsiveness and workload-baseline measurements. It is not a native solver microbenchmark and should not be interpreted as an isolated measurement of the C++ algorithm.

#### `UiResponsivenessMonitor.cs`

Collects UI-thread-owned timing diagnostics using a monotonic `Stopwatch` clock.

It records:

- Heartbeat count and heartbeat lateness relative to the expected dispatcher timer schedule.
- Number of snapshots applied to the UI.
- Snapshot application duration.
- Age of a snapshot when UI application begins.

It only records measurements. It does not create timers, schedule dispatcher work, or communicate with the simulation worker. The timer itself is created and driven by `MainWindow.axaml.cs`.

## Typical responsibilities by workflow

### Starting and running a simulation

1. `MainWindow.axaml.cs` reads the current controls and creates or configures a `SimulationWorker`.
2. The worker creates a live native session through `NativeLiveSimulationSessionFactory`.
3. The session owns a `SimulationSafeHandle` and reaches the C++ engine through `NativeMethods`.
4. Start/pause/reset/parameter commands are queued to the worker and executed by its owner thread.
5. While running, the worker steps the engine, reads metrics, renders an RGBA frame, and publishes a `SimulationWorkerSnapshot`.
6. `LatestSimulationSnapshotMailbox` retains only the newest pending snapshot for the active generation.
7. The UI dispatcher validates the snapshot, copies the frame into the `WriteableBitmap`, and refreshes status text.
8. On reset, resize, or close, the old worker is stopped and joined before its native session is released or replaced.

### Exporting grain analysis

1. The UI asks the worker for a snapshot that includes grain areas.
2. `GrainStatisticsService` reads the native grain-area array.
3. `GrainStatisticsCalculator` calculates per-grain metrics and population summaries.
4. `GrainSizeHistogramCalculator` creates area and equivalent-radius histograms using the selected binning settings.
5. `ScientificDataExporter` serializes the resulting immutable analysis snapshot to CSV or JSON.

### Importing and replaying a run

1. The UI reads the selected JSON file.
2. `SimulationRunRecordValidator` checks its structure, schema, numeric ranges, duplicate properties, and timestep consistency.
3. `SimulationReplayService` creates an isolated temporary session.
4. The recorded timesteps are replayed in order and final metrics are compared.
5. The UI presents the replay result and diagnostics. The live simulation session is not used as the replay target.

## Design boundaries and important distinctions

- **The worker thread owns the live native session.** UI event handlers should submit commands rather than call native stepping or rendering directly.
- **Snapshots are presentation hand-offs, not the authoritative simulation state.** The native engine remains authoritative; snapshots contain copies/values for display and diagnostics.
- **The mailbox is deliberately lossy with respect to intermediate UI frames.** Replacing an older pending frame keeps the interface current and prevents backlog; it does not discard simulation timesteps because those are executed and recorded on the worker.
- **Session generations prevent stale UI updates.** A late snapshot from a previous worker must not overwrite the image from a newly created simulation.
- **Replay is isolated.** The replay session is separate and temporary, and current validation compares final reported metrics rather than full spatial state.
- **Statistics are derived from the current native grain-area ownership data.** Historical transformed coverage is a separate metric and must not be confused with the current owned-domain fraction.
- **Managed workload observations measure the application pipeline.** Worker, mailbox, dispatcher, and frame-application timings are not interchangeable with native solver-only timings.

## Related documentation

- [Repository overview](../README.md)
- [Architecture](../README.md#architecture)
- [Mathematical model](../SCIENTIFIC-MODEL-CONTRACT.md)
- [Scientific model contract](../SCIENTIFIC-MODEL-CONTRACT.md)
- [Managed and native tests, benchmarks, and profiling](../tests/README.md)

## Notes for maintainers

When adding or changing a file in this directory, update this README if its responsibility, ownership boundary, or place in the data flow changes. Keep explanations aligned with the implementation and tests. Do not describe experimental or planned behaviour as part of the shipped managed application unless it is actually wired into this directory.
