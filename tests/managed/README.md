# Managed Application Tests

This directory contains the executable test harness for the managed application in [`managed/`](../../managed/README.md). It verifies managed contracts and integration points. It does not replace the native numerical test suite.

## Files

| Path | Purpose |
|---|---|
| [Program.cs](Program.cs) | Runs validation cases and each test group; returns the aggregate process exit code. |
| [MicrostructureStudio.ManagedTests.csproj](MicrostructureStudio.ManagedTests.csproj) | .NET 11 executable project referencing the application project. |
| [Fixtures/phase-1b-schema-v1.json](Fixtures/phase-1b-schema-v1.json) | Historical schema-v1 compatibility fixture. |
| [GrainStatisticsTests.cs](GrainStatisticsTests.cs) | Native area-query boundary and managed statistics/histogram checks. |
| [ManagedWorkloadObservationTests.cs](ManagedWorkloadObservationTests.cs) | Workload-observation CSV structure and derived values. |
| [ScientificDataExporterTests.cs](ScientificDataExporterTests.cs) | Analysis snapshot and JSON/CSV serialization. |
| [SimulationReplayTests.cs](SimulationReplayTests.cs) | Replay result and failure/mismatch reporting. |
| [SimulationSnapshotMailboxTests.cs](SimulationSnapshotMailboxTests.cs) | Snapshot replacement, generation filtering and frame validation. |
| [SimulationWorkerTests.cs](SimulationWorkerTests.cs) | Worker command/lifecycle and fault-path contracts. |
| [UiResponsivenessMonitorTests.cs](UiResponsivenessMonitorTests.cs) | UI timing diagnostic calculations. |

The test assembly accesses internal application types through the existing `InternalsVisibleTo` declaration in [`managed/AssemblyInfo.cs`](../../managed/AssemblyInfo.cs).

## Harness model

This is a console-style executable harness, not an xUnit, NUnit or MSTest project. It does not support `dotnet test` discovery.

`Program.cs` performs the schema-v1 validator cases, loads the historical fixture, invokes each test group's `Run()` method, and aggregates failures. Checks print `PASS:` or `FAIL:`; the process exits with code 0 only when all checks pass.

## Coverage

### Run-record validation

The entry point checks a valid in-memory schema-v1 record and rejects representative invalid inputs:

- Unsupported schema version and duplicate JSON property.
- Invalid dimensions and non-UTC timestamp.
- Zero or over-limit timestep.
- Timestep sum that differs from recorded simulation time.
- Out-of-range coverage and missing reproducibility note.
- Malformed JSON.

The historical fixture is checked separately to guard compatibility with an earlier schema-v1 record.

### Worker and snapshot coordination

- **SimulationWorkerTests:** fake session/factory tests cover owner-thread session creation and disposal, serialized commands, pause behaviour, snapshot capture, reset/configure behaviour, and creation/step/render fault handling.
- **SimulationSnapshotMailboxTests:** verifies capacity-one replacement, generation acceptance/rejection, and frame validation for dimensions, stride and buffer shape.

These tests focus on managed coordination contracts. The real native ABI is exercised separately by the grain-statistics integration check.

### Replay

**SimulationReplayTests** exercises validated-record replay through the service's isolated session abstraction. It checks successful replay and mismatch/failure reporting. The verification contract is metric-based, not a bitwise comparison of complete pixel-owner and arrival-time arrays.

### Grain statistics

**GrainStatisticsTests** covers:

- Native two-call array sizing/fill behaviour and count changes between calls.
- A real C ABI/P/Invoke smoke check against `MicrostructureCore.dll`.
- Grain area, domain fraction, currently-owned share and historical transformed coverage.
- Mean, median, population standard deviation and area-equivalent radius.
- Empty populations and zero-area grains.
- Invalid dimensions/coverage, overflow and area totals exceeding the domain.
- Fixed-width/fixed-count histograms, bin edges, normalization, units and invalid configurations.

The native DLL must be built and discoverable for the real ABI smoke check.

### Export and workload observations

- **ScientificDataExporterTests:** checks analysis snapshot content and JSON/CSV serialization, including grain-level fields, run metadata and histogram information.
- **ManagedWorkloadObservationTests:** checks counter deltas/rates, source revision metadata and the four-column CSV row shape: `record_type,metric,value,unit`.

### UI responsiveness diagnostics

**UiResponsivenessMonitorTests** checks heartbeat lateness, snapshot application duration and snapshot age calculations. It tests the monitor's measurement logic, not Avalonia dispatcher scheduling.

## Fixture compatibility

[`Fixtures/phase-1b-schema-v1.json`](Fixtures/phase-1b-schema-v1.json) is a historical schema-v1 run record copied to the executable output directory by the project file. Keep it stable when possible. If the supported schema changes, make an explicit compatibility decision and update the fixture and validator tests accordingly.

## Prerequisites and execution

The complete current harness requires Windows, .NET SDK 11, and a built native DLL for its P/Invoke integration check. CMake and a supported C/C++ compiler are needed to build that DLL.

From the repository root in PowerShell, build the native library first (the example uses `build_msvc`):

```powershell
cmake -S . -B build_msvc -DBUILD_TESTING=ON
cmake --build build_msvc --config Release --target MicrostructureCore
```

Then run the managed harness:

```powershell
$env:PATH = "$(Resolve-Path .\build_msvc\native_bin);$env:PATH"
dotnet run --project .\tests\managed\MicrostructureStudio.ManagedTests.csproj --configuration Release
```

The harness returns a non-zero exit code if any check fails. A missing native DLL or missing grain-area export fails the integration check.

The standard repository-wide correctness runner also invokes this harness. See the [top-level test guide](../README.md) for the central command and the other test areas.

## Related documentation

- [Managed application architecture and implementation](../../managed/README.md)
- [Native numerical tests](../native/README.md)
- [Independent reference solver](../reference/README.md)
- [All test areas and runners](../README.md)

## Maintenance

When adding a test group, call its `Run()` method from [`Program.cs`](Program.cs). Update this guide when the test inventory, coverage, fixture, prerequisites or execution command changes. Keep production implementation explanations in [`managed/README.md`](../../managed/README.md); this guide should describe what the tests verify.
