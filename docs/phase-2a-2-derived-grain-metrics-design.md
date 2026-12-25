# Phase 2A-2: Derived grain metrics

## Status
Definitions approved. Initial managed calculator and deterministic tests implemented on `phase-2a-2/derived-grain-metrics`; local verification is pending.

## Goal
Derive scientifically explicit per-grain and population metrics from the current per-grain pixel counts introduced in Phase 2A-1. This phase does not alter nucleation, growth, arrival-time comparison, ownership, or historical coverage accounting.

## Authoritative inputs
- Domain width: W pixels.
- Domain height: H pixels.
- Per-grain current owned pixel counts: A_i, returned in grain-ID order by `ms_get_grain_area_pixels`.
- Number of grains/nuclei: N, including phantom grains.
- Total domain pixel count: P = W H.
- Total currently owned pixels: A_owned = sum_i A_i.

The current owner map remains authoritative. Historical transformed coverage is a separate metric and must never be substituted for A_owned or for any A_i.

## Per-grain metrics

For every grain ID i, including phantom grains:

1. **Current area**
   - `area_pixels = A_i`
   - Unit: pixel count (pixel² on the model's square pixel grid).
   - This is the exact discrete ownership count, not a continuous geometric estimate.

2. **Domain area fraction**
   - `domain_area_fraction = A_i / (W H)`
   - Dimensionless, range [0, 1].
   - This answers what fraction of the entire simulation domain is currently owned by this grain.
   - The sum over grains is `A_owned / (W H)`, i.e. current owned-domain fraction. It can be less than 1.

3. **Share of currently owned area**
   - `owned_area_share = A_i / A_owned`, when `A_owned > 0`.
   - Dimensionless, range [0, 1].
   - Undefined when `A_owned == 0`; represent as null/optional, not zero.
   - When defined, shares sum to 1 (within floating-point rounding).
   - This is deliberately distinct from domain area fraction.

4. **Equivalent-circle radius**
   - `equivalent_radius_pixels = sqrt(A_i / pi)`.
   - Unit: pixels.
   - This is the radius of a circle with the same discrete pixel-count area. It is a size descriptor, not the physical growth-front radius.
   - A phantom grain has area 0 and equivalent radius 0.

## Population summary statistics

Compute summaries over the grain population of N entries, retaining zero-area phantom grains:

- Mean area: arithmetic mean of A_i, unit pixel².
- Median area: median of A_i, unit pixel²; for even N, average the two central sorted values.
- Population standard deviation of area: `sqrt(sum((A_i - mean)^2) / N)`, unit pixel².
- Mean, median and population standard deviation of equivalent-circle radius, unit pixels, using the same N grains and the same median convention.

Rules:
- If N == 0, all population summaries are undefined and represented as null/optional.
- If N > 0 and all grains are phantom, area and radius summaries are exactly zero.
- These are population statistics, not sample estimates; denominator is N, not N-1.
- No histogram bins or quantiles are introduced in this phase.

## Coverage and conservation identities

Keep these values separately named:
- `historical_transformed_coverage`: existing `ms_get_coverage` result; historical transformed-pixel measure.
- `current_owned_domain_fraction`: `A_owned / (W H)).
- `sum_grain_domain_area_fractions`: `sum(A_i)/(W H)), equal to current_owned_domain_fraction.

Required invariants:
- `sum(A_i) == A_owned`.
- `0 <= current_owned_domain_fraction <= 1`.
- Each domain area fraction lies in [0, 1].
- If A_owned > 0, owned-area shares sum to 1 within a documented floating-point tolerance.
- Historical coverage is not required to equal current owned-domain fraction.

## Managed API proposal

Build on the Phase 2A-1 managed service; do not add another native API for derived values.

Proposed immutable managed result types:
- `GrainMetric`: grain ID, area in pixels, domain area fraction, nullable owned-area share, equivalent-circle radius in pixels.
- `GrainPopulationSummary`: grain count and nullable mean/median/population-standard-deviation for area and equivalent radius.
- `GrainStatisticsSnapshot`: per-grain metrics, population summary, current owned-domain fraction, and historical transformed coverage.

A pure managed calculator accepts W, H, the ordered `ulong[]` areas, and historical coverage. It validates positive dimensions, checked domain-size arithmetic, area count consistency at the caller boundary, and `sum(A_i) <= W H`. It computes derived quantities without mutating native state. The native read remains serialized with stepping, following the existing single-owner contract.

## Numerical policy
- Use double precision for fractions, square roots, means, medians and standard deviations.
- Convert integer pixel counts to double only for derived calculations.
- Use a two-pass population-variance calculation: compute the incremental mean, then sum squared deviations from that mean and divide by N before taking the square root.
- Do not silently clamp invalid inputs. Reject impossible sums or invalid dimensions with a clear managed exception.
- Keep exact integer area counts as `ulong` in the per-grain result.

## Tests

Implemented deterministic managed cases using small hand-constructed area arrays and known dimensions for:
- empty grain population;
- one grain occupying the full domain;
- partial domain occupancy;
- multiple grains with unequal areas;
- phantom grains retained as zero entries;
- all-phantom population;
- even and odd population medians;
- population (N denominator) standard deviation;
- owned-area shares summing to one when defined;
- owned-area shares undefined when no pixels are owned;
- sum of domain fractions equals current owned-domain fraction;
- rejection of zero/negative dimensions, overflow, and total area greater than domain pixels;
- separation of historical coverage from current owned-domain fraction.

## Verification status

Local MSVC/managed build and test execution are pending. Do not treat this design branch as verified until the user runs the managed test harness and Release build.

## Out of scope
- UI presentation and plotting.
- Histograms and quantiles.
- Perimeter, neighbour count, topology and boundary estimators.
- Physical units (e.g. micrometres); the current model has no pixel-spacing calibration.
- CSV/JSON export and time-series sampling.
- Native algorithm or physics changes.
