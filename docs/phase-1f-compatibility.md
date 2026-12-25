# Phase 1F compatibility and verification

## Schema-v1 compatibility

Phase 1F deliberately preserves the Phase 1B JSON contract. Property names are case-sensitive PascalCase and the schema version remains at `Configuration.SchemaVersion`.

| JSON path | Type | Meaning |
|---|---|---|
| `Configuration.SchemaVersion` | integer | Must equal 1 |
| `Configuration.Seed` | unsigned 32-bit integer | Native RNG seed |
| `Configuration.Width`, `Height` | integer | Domain dimensions, each 1–8192 |
| `Configuration.NucleationRate` | finite number | Nucleation rate in nuclei/pixel/s, 0–0.001 |
| `Configuration.MinimumVelocity`, `MaximumVelocity` | finite number | Growth velocities in px/s, each 0.1–10000 and minimum no greater than maximum |
| `Configuration.CreatedUtc` | timestamp string | Provenance timestamp with UTC/zero offset |
| `TimeSteps` | array of finite numbers | Actual ordered native `dt` values, each greater than 0 and at most 0.25 s |
| `Metrics.SimulationTime` | finite number | Exact ordered binary64 sum of `TimeSteps` |
| `Metrics.NucleusCount` | non-negative integer | Final nucleus count |
| `Metrics.Coverage` | finite number | Final coverage fraction in [0, 1] |
| `ReproducibilityNote` | string | Exported compatibility note |

Unknown schema versions, missing required properties, duplicate properties, malformed JSON, and values outside these constraints are rejected. The import implementation limits a JSON document to 64 MiB and 2,000,000 timestep entries. The entire file is rejected when a limit is exceeded; records are never truncated.

## Compatibility boundary

A record is expected to replay deterministically only in a compatible application/native build and runtime. Cross-compiler, cross-standard-library, and cross-platform bitwise identity is not promised. UTC creation time is provenance and does not affect simulation.

Replay verifies the persisted observables available in schema v1: final simulation time (exact), nucleus count (exact), and coverage (absolute tolerance 1e-12). The current public native ABI does not expose a stable full owner/arrival-state snapshot, so Phase 1F does not claim pixel-for-pixel state-hash verification.

Import/replay creates and disposes a separate temporary native simulation. It does not load the imported state into the viewport or replace the active run. A successful replay therefore leaves the current display unchanged by design.

## Regression fixture

`tests/managed/Fixtures/phase-1b-schema-v1.json` is a synthetic schema-v1 compatibility fixture with one timestep and zero nuclei. It exists to protect the original PascalCase shape and parser compatibility. It is not a captured scientific experiment and must not be used as experimental data.

## Verification

Run managed schema and replay tests:

```powershell
dotnet run --project tests/managed/MicrostructureStudio.ManagedTests.csproj -c Release
```

Run the native regression suite from the configured native build directory:

```powershell
ctest --test-dir <native-build-directory> -C Release --output-on-failure
```

Build and launch the application, export a schema-v1 run, pause the active run, import the exported JSON, and confirm `REPLAY VERIFIED`. Resume the original run and confirm it continues normally. The replay result is diagnostic; the imported microstructure is not loaded into the viewport.
