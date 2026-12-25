# Phase 2A-3: Grain-size distributions and histograms

## Status
Definitions approved. Initial pure managed histogram calculator and deterministic tests implemented on `phase-2a-3/grain-size-histograms`; local verification is pending.

## Goal
Provide reproducible, interpretable grain-size distributions from the current per-grain pixel ownership counts and Phase 2A-2 derived metrics. This phase adds numerical histogram data only; visualization and export remain separate follow-on work unless explicitly added to scope.

## Authoritative input and population

Input is the ordered per-grain current owned pixel area from `GrainStatisticsService.ReadPixelAreas`. Derive equivalent-circle radius using the approved Phase 2A-2 definition.

For each histogram independently:
- **Positive-size population:** grains with area > 0 (equivalently radius > 0).
- **Zero-area phantom grains:** retained in population metadata as a separate count, but excluded from positive-size histogram bins and from histogram normalization denominators.
- **Total grain count:** positive-size grain count plus zero-area phantom count.

This avoids placing a large point mass at zero into the first positive-size bin, while making the excluded population explicit. A future empirical-CDF or zero-inflated distribution view may include the point mass at zero, but that is not part of this phase.

If there are no positive-size grains, return a valid empty histogram: zero bins, positive-size count 0, phantom count N, and no normalized frequency or density values. Do not fabricate bins or divide by zero.

## Histogram quantities

Produce two independent distributions:
1. **Grain area distribution**, with bin coordinate in pixel².
2. **Equivalent-circle radius distribution**, with bin coordinate in pixels.

Each bin reports:
- lower edge;
- upper edge;
- integer grain count;
- normalized frequency (dimensionless);
- probability density (inverse of the bin coordinate unit).

For a bin with count c_j, positive-size population M, and bin width Δx:
- normalized frequency: f_j = c_j / M;
- probability density: p_j = c_j / (M Δx).

Required identities (within floating-point tolerance):
- Sum of bin counts = M.
- Sum of normalized frequencies = 1 when M > 0.
- Sum of (probability density × bin width) = 1 when M > 0.
- Every positive-size grain is assigned to exactly one bin.

Do not label normalized frequency as probability density. Their units and interpretation differ.

## Bin configuration

Support exactly one of two explicit, deterministic strategies per histogram:

### A. Fixed bin width
- User supplies a finite positive bin width Δx.
- Bins begin at zero.
- Number of bins is ceil(maximum positive value / Δx).
- The final bin may extend beyond the observed maximum so all observations are included.
- The final bin's actual width is the configured Δx, not a shortened width.

### B. Fixed bin count
- User supplies a positive bin count K.
- For a non-constant positive-size population, bins span [0, maximum observed value] with equal width maximum/K.
- For a constant positive-size population with maximum value x > 0, use [0, x] split into K equal-width bins. The value x is included in the final bin.
- The zero lower bound gives a stable, interpretable origin for nonnegative size metrics.
- Reject configurations where the computed width is zero, non-finite, or otherwise unusable.
- To bound memory use, the implementation caps the number of bins at 1,000,000 and rejects configurations that exceed this limit.

Do not silently choose a bin strategy or defaults in the calculator. Require a valid explicit configuration. UI presets and automatic rules such as Freedman-Diaconis or Scott are out of scope; they can be proposed separately with documented behaviour.

### Edge assignment

Use half-open bins [lower, upper), except the final bin, which includes its upper edge. Values exactly on an interior edge go into the bin beginning at that edge. Values equal to the maximum are assigned to the final bin. This prevents double counting and makes edge behaviour testable.

## Numerical and data contract

- Keep raw bin counts as integers.
- Use double precision for edges, frequencies and densities.
- Reject non-finite or non-positive bin widths, non-positive bin counts, and invalid/overflowing derived edges.
- Preserve input grain IDs and areas in the upstream per-grain metrics; histogram bins need not store per-grain lists.
- Area counts remain exact `ulong` in source records. Histogram counts should use a wide unsigned integer type, with checked increments.
- No silent clamping or dropping of positive-size grains.
- The area and radius histograms are computed independently because their bin widths and edges have different units.

## Proposed managed API

Pure managed calculator, no new native API:
- `GrainHistogramConfiguration`: explicit fixed-width or fixed-count strategy and its parameter.
- `GrainHistogramBin`: lower edge, upper edge, count, normalized frequency, probability density.
- `GrainSizeHistogram`: metric kind (area or equivalent radius), unit, positive-size grain count, zero-area phantom count, bins, configured strategy.
- `GrainSizeDistributions`: area histogram and equivalent-radius histogram.

The calculation accepts the Phase 2A-1 ordered area counts and explicit configurations for both distributions. It derives radii using Phase 2A-2 semantics. It must not mutate native state.

## Tests

Implemented deterministic managed cases using small arrays with hand-calculated expected results:
- empty grain population;
- all-phantom population;
- one positive grain;
- constant positive-size population;
- mixed phantom and positive grains;
- fixed-width binning including exact interior-edge values and exact maximum;
- fixed-count binning including exact interior-edge values and exact maximum;
- values requiring a final fixed-width bin beyond the observed maximum;
- count conservation;
- normalized frequencies sum to one;
- density integrates to one;
- area and radius histograms use their own units and bin widths;
- invalid zero/negative/non-finite width;
- invalid zero/negative bin count;
- invalid or non-finite derived bin width/edges;
- checked histogram count overflow where practically testable.

## Verification status

Local managed test harness and Release build are pending. Do not treat this branch as verified until the user runs both successfully.

## Out of scope
- UI charts or plotting.
- Automatic bin-width estimators (Freedman-Diaconis, Scott, Sturges).
- Empirical cumulative distribution functions and zero-inflated probability models.
- Weighted histograms.
- CSV/JSON export.
- Time-series histogram sampling.
- Physical length calibration (micrometres, etc.); radius remains in pixels and area in pixel².
- Any change to nucleation, growth, ownership, or simulation physics.
