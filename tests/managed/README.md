# Managed Application Tests

This directory contains the focused test harness for the .NET managed application layer in `managed/`.

The tests exercise the C# application infrastructure that sits around the native simulation engine: run-record validation and replay, simulation-worker ownership and lifecycle, snapshot delivery, UI responsiveness diagnostics, managed workload observations, grain statistics, histogram calculations, and scientific data export.

These tests are not the native solver's complete numerical test suite. Native numerical correctness is covered separately under [../native/](../native/), using the independent reference implementation in [../reference/](../reference/).

## What is in this directory

| Path | Responsibility |
|---|---|
| [Program.cs](Program.cs) | Executable test-harness entry point. Runs validation checks and each test group, reports PASS/FAIL, and returns the process exit code. |
| [MicrostructureStudio.ManagedTests.csproj](MicrostructureStudio.ManagedTests.csproj) | .NET 11 executable project. References the production managed application project and copies the JSON fixture to the output directory. |
| [Fixtures/](Fixtures/) | Versioned sample data used to verify compatibility with previously defined run-record formats. |
| [GrainStatisticsTests.cs](GrainStatisticsTests.cs) | Tests grain-area retrieval, derived grain metrics, population statistics, and grain-size histograms. |
| [ManagedWorkloadObservationTests.cs](ManagedWorkloadObservationTests.cs) | Tests managed workload CSV observations, counter deltas, rates, metadata, and CSV shape. |
| [ScientificDataExporterTests.cs](ScientificDataExporterTests.cs) | Tests creation and serialization of scientific analysis exports in JSON and CSV. |
| [SimulationReplayTests.cs](SimulationReplayTests.cs) | Tests replay of validated run records in an isolated simulation session and checks replay outcomes. |
| [SimulationSnapshotMailboxTests.cs](SimulationSnapshotMailboxTests.cs) | Tests capacity-one snapshot hand-off, generation filtering, and frame validation. |
| [SimulationWorkerTests.cs](SimulationWorkerTests.cs) | Tests worker-thread ownership, command serialization, lifecycle, snapshots, diagnostics, and failure handling. |
| [UiResponsivenessMonitorTests.cs](UiResponsivenessMonitorTests.cs) | Tests UI heartbeat lateness and snapshot presentation timing diagnostics. |

The test assembly has access to internal application types through the `InternalsVisibleTo("MicrostructureStudio.ManagedTests")` declaration in [../../managed/AssemblyInfo.cs](../../managed/AssemblyInfo.cs). This keeps implementation details internal to the application while allowing the test harness to exercise them directly.

## Test execution model

This project is intentionally a small executable test harness rather than an xUnit, NUnit, or MSTest project.

The `Main` flow in [Program.cs](Program.cs):

1. Builds a valid schema-v1 run-record JSON document.
2. Checks valid and invalid run-record cases through `SimulationRunRecordValidator.TryParse`.
3. Loads the historical Phase 1B schema-v1 fixture from the copied `Fixtures` directory and checks that it remains accepted.
4. Calls each focused test group's `Run()` method.
5. Collects the number of failed checks.
6. Returns exit code `0` when all checks pass, or `1` when one or more checks fail.

Individual checks write `PASS:` or `FAIL:` messages to the console. A failed check is therefore visible in terminal output and is also reflected in the process exit code, which makes the harness suitable for scripts and CI.

There is no test-framework adapter or `dotnet test` discovery layer in this project. Run it as an executable with `dotnet run`, as shown below.

## Test coverage

### Run-record validation in Program.cs

The entry point directly exercises `SimulationRunRecordValidator` with a valid in-memory record and mutated invalid versions.

The checked cases include:

- A valid schema version 1 record.
- The historical Phase 1B schema-v1 fixture.
- Unsupported schema version.
- Duplicate required JSON property.
- Invalid simulation dimension.
- Timestamp with a non-UTC offset.
- Zero timestep.
- Timestep above the supported native cap.
- Mismatch between the ordered timestep sum and recorded simulation time.
- Coverage outside the accepted range.
- Missing reproducibility note.
- Malformed JSON.

These checks protect the import boundary before data is passed to replay. In particular, they ensure malformed or unsupported records are rejected with a meaningful validation error instead of silently becoming a simulation configuration.

### SimulationWorkerTests.cs

Tests the managed owner of the live native simulation session.

The suite uses fake session/factory implementations so that worker coordination can be tested deterministically without requiring every lifecycle test to load the real native DLL.

It verifies behaviour such as:

- Session creation occurs on the worker's owner thread.
- Start and pause commands are serialized.
- A pause acknowledgement prevents subsequent simulation steps.
- Captured snapshots contain the expected frame dimensions, stride, configuration, generation, and diagnostics.
- Rendering and grain-area capture are performed through the owner thread.
- Reset/configure operations replace run identity and clear the previous timestep history.
- Native-session disposal occurs on the owner thread.
- Step, render, and session-creation failures move the worker into its fault path and release owned resources.

The purpose is to protect the thread-affinity and lifetime rules around the native session. The UI must submit work to the worker rather than concurrently calling the live native object.

### SimulationSnapshotMailboxTests.cs

Tests the bounded hand-off between the worker and UI.

The production mailbox is deliberately capacity one: a newer pending snapshot can replace an older pending snapshot, preventing the UI from accumulating an unbounded queue of stale frames.

The checks cover the mailbox's publication/consumption behaviour and generation handling. The related frame validator checks that snapshots are appropriate for the currently active simulation, including expected dimensions and RGBA buffer layout.

This test group protects presentation correctness and responsiveness. Replacing an obsolete pending frame does not mean the native simulation skipped its time steps.

### SimulationReplayTests.cs

Tests replay of a previously recorded run through a separate temporary simulation session.

The replay path consumes a validated run record, applies its recorded configuration, advances the session using the recorded timestep sequence, and checks the resulting simulation time, nucleus count, and coverage against the recorded metrics.

The current replay verification is metric-based. It should not be described as a full bitwise comparison of the complete pixel-owner and arrival-time fields.

The tests cover successful replay behaviour and the reported mismatch/failure outcomes provided by the replay service.

### GrainStatisticsTests.cs

Tests the managed grain-analysis path from native pixel-area retrieval through derived grain distributions.

Coverage includes:

- The two-call native array sizing/fill convention.
- Detection of a grain-count change between the sizing and fill calls.
- A real C ABI / P/Invoke smoke check against `MicrostructureCore.dll`.
- Grain area in pixels squared.
- Grain fraction of the full domain versus share of currently owned pixels.
- Current owned-domain fraction versus historical transformed coverage.
- Mean, median, and population standard deviation.
- Area-equivalent radius.
- Empty populations and zero-area phantom grains.
- Invalid dimensions, invalid coverage, domain-area overflow, and area totals exceeding the domain.
- Fixed-width and fixed-count histogram bins.
- Exact bin-edge and maximum-value inclusion.
- Normalized frequency and probability-density normalization.
- Independent area and radius units.
- Empty/all-phantom histogram behaviour and invalid histogram configurations.

One part of this suite calls the actual native API using P/Invoke. The native DLL must therefore be built and discoverable by the test process. See [Running the tests](#running-the-tests).

### ScientificDataExporterTests.cs

Tests the analysis-export snapshot and its JSON/CSV serialization.

The exporter builds a stable analysis snapshot from run configuration, run metrics, per-grain areas, and histogram choices. Tests cover the exported metadata and scientific quantities, including grain-level fields, run metrics, histogram information, metric definitions, and serialization formatting.

The purpose is to ensure that exported data has a predictable schema and retains the distinctions between current pixel ownership and historical transformed coverage.

### ManagedWorkloadObservationTests.cs

Tests the CSV representation of a managed workload observation.

The observation combines start/end diagnostics from the worker, snapshot mailbox, and UI responsiveness monitor. The test checks that deltas and rates remain distinct, including examples such as worker steps per second, UI snapshots applied, and mailbox-replaced pending snapshots.

It also checks that the source revision is represented and that every serialized CSV row follows the expected four-column structure:

```text
record_type,metric,value,unit
```

These are application-pipeline observations. They are not isolated native solver timings.

### UiResponsivenessMonitorTests.cs

Tests the UI-thread diagnostic accumulator.

It checks the monitor's timing behaviour for dispatcher heartbeats and applied snapshots, including heartbeat delay, snapshot application duration, and snapshot age.

The monitor records measurements; it does not create a dispatcher timer, schedule UI work, or run the simulation worker. Those responsibilities remain with the application window and worker.

## Fixture

### Fixtures/phase-1b-schema-v1.json

This JSON file is a historical Phase 1B schema-v1 run-record fixture. The project file copies it to the test executable's output directory, and `Program.cs` reads it from there.

Its purpose is to protect backward compatibility for the supported run-record schema. It is separate from the valid JSON record constructed in memory by the test entry point, so both a fixed historical sample and the current inline validation cases are exercised.

When changing the run-record schema, do not casually rewrite or remove this fixture. Decide explicitly whether the old format must remain supported, and update the validation tests and compatibility documentation accordingly.

## Prerequisites

- Windows is required for the complete current test path because the integration check loads the Windows native engine DLL.
- .NET SDK 11 is required by the `net11.0` test project and referenced application project.
- CMake and a supported C/C++ compiler toolchain are required to build `MicrostructureCore.dll`.
- The native DLL must be discoverable through the process DLL search path. The commands below add the CMake output directory to `PATH`.

The managed test project references [../../managed/MicrostructureStudio.csproj](../../managed/MicrostructureStudio.csproj). It does not independently build the native C++ engine as part of the project reference. Build the native target first.

## Running the tests

Run from the repository root in PowerShell. The example assumes the native CMake build directory is `build_msvc`, where the root CMake configuration emits the native DLL under `native_bin`.

First configure and build the native library if it has not already been built:

```powershell
cmake -S . -B build_msvc -DBUILD_TESTING=ON
cmake --build build_msvc --config Release --target MicrostructureCore
```

Then add the native DLL directory to the current PowerShell process and run the managed harness:

```powershell
$env:PATH = "$(Resolve-Path .\build_msvc\native_bin);$env:PATH"
dotnet run --project .\tests\managed\MicrostructureStudio.ManagedTests.csproj --configuration Release
```

A successful run ends with:

```text
All managed validation, replay and worker tests passed.
```

The harness returns a non-zero exit code when any check fails. A missing native DLL or missing native grain-area export is reported as a failed integration check.

The native DLL directory is added only to the current PowerShell process and its child processes. Opening a new terminal starts with its normal environment.

## Relationship to the other test directories

- [Native tests](../native/) focus on the C++ solver, deterministic reference behaviour, and public C ABI compatibility.
- [Reference solver](../reference/) supplies the independent implementation used by native numerical tests.
- [Rendering tests](../rendering/) focus on output equivalence and rendering performance.
- [Spatial tests](../spatial/) cover isolated spatial-acceleration support invariants.
- [Top-level test guide](../README.md) documents all test, benchmark, profiling, and experimental runner areas.

## Maintenance guidance

When adding or changing a managed test:

1. Keep the test close to the managed behaviour it protects.
2. Add a call to the test group's `Run()` method in [Program.cs](Program.cs) so the executable harness actually runs it.
3. Print clear PASS/FAIL messages and return a non-zero aggregate result for failed checks.
4. Prefer fake session implementations for isolated worker/lifecycle tests; reserve native DLL loading for tests that intentionally exercise the real ABI.
5. Keep fixtures stable when they represent compatibility contracts.
6. Update this README when the harness, test groups, prerequisites, fixture set, or run commands change.

This guide describes the test code currently present in this directory. It does not claim that the harness has been executed on every machine or compiler configuration.
