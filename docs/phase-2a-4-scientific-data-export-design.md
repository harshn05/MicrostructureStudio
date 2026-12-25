# Phase 2A-4: Scientific data export

## Status
CSV and analysis JSON exporters, UI controls, and managed tests are restored on `phase-2b-1/available-area-nucleation` alongside Phase 2B-1. Local build, test, and application verification are pending.

## Goal
Export a reproducible, self-describing analysis of the current simulation state without changing simulation physics, native state, or the existing Phase 1B run-record format.

## Scope
Provide two user-invoked exports from the active simulation:
1. **Per-grain CSV**: one row per grain ID, including zero-area phantom grains.
2. **Analysis JSON**: complete structured snapshot containing run identity, global metrics, per-grain metrics, population summaries, and explicitly configured area and equivalent-radius histograms.

This is a snapshot at invocation time. It must not pause, reset, step, or mutate the simulation. Existing run-record JSON export/import remains separate and schema-v1 compatible.

## Authoritative data and consistency
- Read current grain areas from `GrainStatisticsService.ReadPixelAreas`.
- Read time, nucleus count, and historical transformed coverage from the same active native handle.
- Derive metrics with `GrainStatisticsCalculator` and distributions with `GrainSizeHistogramCalculator`.
- The current app steps synchronously on the UI dispatcher. Capture all native values and grain areas synchronously before awaiting a picker or file I/O. Never access the native handle from a background task.
- Validate area-array length equals native nucleus count; calculator validates total area against domain pixels.
- Preserve native grain order and zero-based grain IDs.
- Keep current owned-area fraction distinct from historical transformed coverage.

## CSV contract
UTF-8 CSV, invariant-culture numeric formatting, RFC 4180 field escaping, CRLF records. One row per grain, including phantoms. Columns in order:
1. `GrainId` (zero-based)
2. `AreaPixels` (exact unsigned integer, pixel²)
3. `DomainAreaFraction` (dimensionless)
4. `OwnedAreaShare` (dimensionless; empty only if no pixels are currently owned)
5. `EquivalentRadiusPixels` (pixels)
6. `IsPhantom`
7. `SimulationTimeSeconds`
8. `NucleusCount`
9. `HistoricalTransformedCoverageFraction`
10. `CurrentOwnedDomainFraction`
11. `DomainWidthPixels`
12. `DomainHeightPixels`
13. `Seed`
14. `NucleationRateNucleiPerPixelSquaredSecond`
15. `MinimumVelocityPixelsPerSecond`
16. `MaximumVelocityPixelsPerSecond`

Repeat run-level values on each grain row so each row is attributable. For zero grains, emit the header only; JSON remains the complete record. Use round-trip ("R") floating-point formatting, never localized separators or display-rounded values.

## Analysis JSON contract
A new independent format, not a revision of replayable run-record schema:
- `Format`: `MicrostructureStudio.AnalysisExport`
- `SchemaVersion`: 1
- `ExportedUtc`: UTC timestamp
- `Run.Configuration`: schema version, seed, dimensions, nucleation rate, min/max velocity, original run creation timestamp
- `Run.Metrics`: simulation time, nucleus count, historical transformed coverage, current owned-domain fraction
- `Run.TimeStepCount`: current run's timestep count; do not duplicate the potentially large timestep sequence
- `Grains`: ordered per-grain area, domain fraction, owned-area share, equivalent radius, phantom flag
- `Population`: count and available mean, median, population standard deviation for area and equivalent radius
- `Distributions.Area` and `Distributions.EquivalentRadius`: histogram metadata and bins, units, strategy, configured parameter, positive-size count, phantom count, edges, integer counts, normalized frequency, probability density
- `MetricDefinitions`: definitions and units for all exported metrics

Histogram binning must be explicit in the UI. Initial UI can expose independent fixed-count inputs for area and radius. The selected counts must be recorded in JSON. Do not silently select calculator defaults. Keep the calculator's 1,000,000-bin hard limit and impose a practical UI limit.

Serialize indented UTF-8 JSON. Preserve exact unsigned integer areas/counts. Empty/all-phantom histograms remain valid with empty bins and explicit phantom counts.

## User interface
- Add separate `Export grain CSV` and `Export analysis JSON` actions.
- Add visible positive fixed-bin-count inputs for area and radius.
- Use appropriate save-file pickers and filenames.
- Capture an immutable managed snapshot before asynchronous picker/file operations. If simulation advances while the picker is open, the output still represents invocation-time state.
- Keep existing run-record Export JSON and Import & replay unchanged and distinguish analysis JSON from replayable run-record JSON.

## Error handling
- Do not write partial output after validation/calculation failure.
- Picker cancellation is not an error.
- Display export errors through status text.
- No native calls after snapshot capture.
- Never silently omit grains, bins, metadata, or units.

## Tests
Pure managed tests:
- CSV header/order and one row per grain.
- Phantom row retained with zero area/radius.
- Invariant formatting under non-English current culture.
- RFC 4180 escaping and header-only zero-grain output.
- Analysis JSON format/schema version and complete fields.
- Configuration, metrics, grains, summaries, histogram settings/bins, units and definitions parse correctly.
- Empty/all-phantom distributions serialize validly.
- Exact ulong areas survive serialization.
- Snapshot remains immutable after source collections change.

Integration:
- Managed Release build and test harness.
- Exercise CSV/JSON exports with partially transformed and initial/all-zero states.
- Verify grain count equals native nucleus count; area sum equals current owned pixels; historical coverage remains separate.

## Out of scope
- Existing run-record schema-v1 changes.
- Time-series export.
- Perimeter/neighbour estimators.
- Automatic bin selection (Freedman-Diaconis, Scott, etc.).
- Native API, simulation physics, or background-threading changes.
