# Standalone Kernel Contracts and Benchmarks

This directory contains isolated C++ kernels used to investigate the performance of selected operations related to microstructure growth and pixel ownership.

These are **standalone benchmark kernels**, not a second implementation of the complete simulation engine. They isolate small computational stages so that their arithmetic, memory access patterns, candidate density, and update behaviour can be tested and measured independently.

The code in this directory does not compile or link `native/MicrostructureCore.cpp`. It therefore measures the selected kernel implementations in isolation, not the end-to-end production solver. A faster isolated kernel does not automatically imply a faster complete simulation. These kernel contracts are separate from the [spatial test support](../spatial/README.md), which verifies discrete tile lower bounds and lazy arrival summaries without benchmarking production growth kernels.

## Files

| File | Purpose |
|---|---|
| [KernelBenchmarkKernels.h](KernelBenchmarkKernels.h) | Data structures and function contracts for the isolated kernels and deterministic workload builders. |
| [KernelBenchmarkKernels.cpp](KernelBenchmarkKernels.cpp) | Scalar implementations of geometry, arrival-time, candidate-evaluation, ownership, and deterministic index/workload preparation functions. |
| [KernelBenchmarkTests.cpp](KernelBenchmarkTests.cpp) | Contract tests for arithmetic, ownership semantics, deterministic workload generators, boundaries, invalid inputs, and no-op calls. |
| [KernelBenchmarkMain.cpp](KernelBenchmarkMain.cpp) | Interleaved Release benchmark executable. Captures raw timings and workload metadata, verifies output states, and writes raw CSV observations. |
| [ValidateKernelBenchmarkCsv.py](ValidateKernelBenchmarkCsv.py) | Strict raw CSV validator and summary generator. Recomputes timing summaries and paired comparisons from captured observations. |

The CMake targets are declared in [../../native/CMakeLists.txt](../../native/CMakeLists.txt). The Windows entry point is [../run-native-kernel-benchmarks.cmd](../run-native-kernel-benchmarks.cmd), backed by [../run-native-kernel-benchmarks.ps1](../run-native-kernel-benchmarks.ps1).

## Why these kernels are isolated

The production growth path contains several different kinds of work:

- Coordinate differences and squared-distance arithmetic.
- Square-root and arrival-time calculations.
- Candidate eligibility checks against the observation time.
- Comparison of a candidate arrival against the currently stored pixel arrival.
- Conditional updates to pixel owner and arrival arrays.

Measuring the entire solver does not show how much time is attributable to one of these operations. The isolated kernels provide controlled inputs for investigating those building blocks.

The separation is intentional: these functions have explicit input/output contracts and are compiled from the files in this directory alone. They are not called by the production application unless a future implementation deliberately integrates a corresponding optimization.

## Kernel API and contracts

The declarations are in `KernelBenchmarkKernels.h`, in the `kernel_benchmarks` namespace.

### Geometry and arithmetic input records

- `GeometryInput`: pixel and grain coordinates.
- `ArrivalInput`: squared distance, grain birth time, velocity, and observation time.
- `GrowthInput`: coordinates and growth parameters needed to evaluate a candidate.
- `OwnershipCandidate`: pixel index, candidate arrival time, and candidate owner ID.

The header documents that inputs remain immutable during kernel execution. For a non-zero count, input and output pointers must reference enough valid elements. A zero count is a no-op and permits null pointers.

### 1. Squared distances

`compute_squared_distances`

Computes the squared Euclidean distance from each pixel coordinate to its grain coordinate:

`dx = pixel_x - grain_x`

`dy = pixel_y - grain_y`

`distance_squared = dx * dx + dy * dy`

The subtraction and multiplication order is explicitly chosen to match the production growth expression.

### 2. Square roots

`compute_square_roots`

Computes `sqrt(distance_squared)` for each input element. This isolates the square-root operation from coordinate traversal and ownership updates.

### 3. Arrival times

`compute_arrival_times`

Computes the growth arrival time:

`birth + sqrt(distance_squared) / velocity`

The operation is evaluated element by element using the supplied values. Input validity, such as a usable positive velocity, is part of the caller's workload contract rather than a runtime validation step inside this `noexcept` kernel.

### 4. Combined growth candidate evaluation

`evaluate_growth_candidates`

Combines coordinate differences, squared distance, square root, arrival-time calculation, and the observation-time eligibility decision.

For each candidate it writes:

- The computed arrival time.
- A `reached` byte equal to exactly `0` or `1`.

A candidate is reached when its computed arrival time is less than or equal to the supplied observation time. This includes the exact observation-time boundary.

### 5. Ownership comparison control

`count_ownership_matches`

Counts candidates whose arrival time would strictly improve the supplied arrival array:

`candidate.arrival_time < arrival[pixel_index]`

It is a compare-only operation. It does not modify owner or arrival arrays.

An important benchmark distinction is documented in the header: duplicate pixel indices are each compared against the original unchanged arrival value. Earlier candidates in the same list do not affect later comparisons.

### 6. Sequential ownership updates

`apply_ownership_updates`

Applies candidates in sequence using the strict production-style ownership rule:

`candidate.arrival_time < arrival[pixel_index]`

For a successful update, both the stored arrival time and owner ID are changed. Equal arrivals do not replace the existing owner, and later arrivals do not replace earlier ones.

The caller must provide in-range pixel indices and non-negative owner IDs.

## Deterministic workload builders

The same header/source pair includes helpers that prepare reproducible input patterns for the benchmark. Workload preparation is intended to happen outside the timed kernel region.

### Contiguous indices

`make_contiguous_indices(width, height, candidate_count)`

Builds increasing row-major pixel indices beginning at zero.

It rejects zero dimensions, domain-area overflow, and a candidate count larger than the domain.

### Row-span indices

`make_row_span_indices(width, height, candidate_count, span_width, gap_width)`

Builds increasing, unique row-major indices arranged as horizontal spans separated by gaps.

It validates dimensions, candidate capacity, positive span width, stride overflow, and whether the requested number of indices can be represented by the selected span/gap pattern.

This allows the benchmark to compare dense contiguous candidates with candidates distributed across separated row spans.

### Deterministic permutation

`make_permuted_indices(indices, seed)`

Returns a permutation that preserves the input values and multiplicities.

The implementation uses `std::mt19937_64` with an explicit Fisher-Yates shuffle and bounded-integer mapping. Rejection sampling avoids modulo bias. The seed is supplied by the caller and recorded by the benchmark.

The explicit mapping avoids relying on implementation-specific behaviour of standard-library shuffle/distribution helpers.

### Ownership workload preparation

`make_ownership_workload(pixel_count, indices, update_fraction_percent, seed)`

Creates initial owner/arrival arrays and an ordered candidate list before timed execution.

The contract requires:

- Positive pixel count.
- Non-empty candidate indices.
- Candidate count divisible by four.
- Candidate indices unique and within the pixel domain.
- Update fraction exactly 0, 25, 50, or 100 percent.

The generated initial arrays use owner `-1` and arrival `1.0`. Candidates selected to update use arrival `0.5`; candidates that should not update use `1.5`. The returned `expected_updates` records the expected number of successful updates.

## Contract tests

`KernelBenchmarkTests.cpp` verifies the isolated operations against simple scalar expectations and checks their boundary/invalid-input behaviour.

The current test coverage includes:

- Squared-distance arithmetic, including pixel-centre offsets and near-zero displacement.
- Square-root results.
- Arrival-time arithmetic.
- Combined growth arrival and the observation-time reached condition.
- Exact observation-time boundary inclusion.
- Zero-count no-op calls with null pointers.
- Compare-only ownership semantics, including strict ties and non-mutation.
- Sequential ownership updates and update counts.
- Dense and row-span index patterns.
- Index uniqueness, ordering, and deterministic permutation behaviour.
- Reproducibility of workload preparation from a fixed seed.
- Expected update fractions and owner/arrival initialisation.
- Invalid dimensions, overflow, impossible candidate counts, duplicate/out-of-range indices, and invalid update fractions.

The executable reports individual PASS/FAIL checks and returns a non-zero process exit code if any contract fails. CMake registers it with CTest as:

`MicrostructureCore.KernelBenchmarkContracts`

The test target is built independently from the production solver.

## Benchmark executable

`KernelBenchmarkMain.cpp` implements the measurement harness. It uses prepared data and multiple kernel variants to compare candidate approaches under repeatable workloads.

The benchmark is designed around interleaved execution, rather than measuring all repetitions of one variant and then all repetitions of another. This helps reduce systematic bias from run ordering, thermal drift, and changing machine conditions.

The harness records the workload/variant identity, timing observations, and correctness-related results. It checks the expected kernel behaviour/state as part of the benchmark process so that performance numbers are not accepted independently of the corresponding contract.

The exact workload matrix, sample schedule, variant set, and CSV schema are defined in `KernelBenchmarkMain.cpp` and enforced by `ValidateKernelBenchmarkCsv.py`. Treat those source files as the executable schema contract when modifying benchmark cases.

## Raw CSV validation and summary generation

`ValidateKernelBenchmarkCsv.py` is run automatically by the PowerShell benchmark runner after the benchmark executable completes.

The validator checks the raw capture against the expected schema and workload/variant matrix. It also checks consistency of raw observations and correctness metadata before deriving summaries.

The validator writes a separate summary CSV through the `--summary-output` argument. Keeping the raw capture and derived summary separate preserves the underlying observations for independent inspection.

The runner writes both files under:

`<BuildDirectory>/kernel-benchmark-output/`

- `kernel-benchmark-raw.csv`: raw benchmark observations.
- `kernel-benchmark-summary.csv`: validated and derived summary values.

The validator is intentionally strict. When a workload, variant, metric, sample count, or schema field changes, update the C++ writer, Python validator, and this README together.

## Running the contract tests and benchmark

The recommended Windows entry point is:

```bat
tests\run-native-kernel-benchmarks.cmd
```

The CMD wrapper delegates to the PowerShell runner. The runner:

1. Requires the selected configuration to be `Release`.
2. Configures CMake with `BUILD_TESTING=ON`.
3. Builds only `MicrostructureCoreKernelBenchmarkTests` and `MicrostructureCoreKernelBenchmarks`.
4. Runs the CTest contract test `MicrostructureCore.KernelBenchmarkContracts`.
5. Locates and executes the kernel benchmark binary.
6. Writes the raw CSV under `kernel-benchmark-output/`.
7. Runs `ValidateKernelBenchmarkCsv.py` to validate the raw capture and derive the summary CSV.

The default build directory is `build_msvc`. Override it or the configuration like this:

```bat
tests\run-native-kernel-benchmarks.cmd -BuildDirectory build_msvc -Configuration Release
```

The script explicitly rejects Debug and other configurations because these measurements are intended to use Release builds.

### Output location

With the default build directory, expect:

```text
build_msvc/
  kernel-benchmark-output/
    kernel-benchmark-raw.csv
    kernel-benchmark-summary.csv
```

The runner creates the output directory if needed. These are generated measurement artifacts and should remain in the build directory rather than being committed as source files unless a specific benchmark result is intentionally being archived.

## Build and production boundaries

CMake defines both kernel targets with `EXCLUDE_FROM_ALL`, so they are not included in an ordinary all-target build:

- `MicrostructureCoreKernelBenchmarkTests` compiles `KernelBenchmarkKernels.cpp` with `KernelBenchmarkTests.cpp`.
- `MicrostructureCoreKernelBenchmarks` compiles `KernelBenchmarkKernels.cpp` with `KernelBenchmarkMain.cpp`.

Neither target compiles or links `native/MicrostructureCore.cpp`. They are isolated kernel experiments.

This distinction matters when interpreting results: these measurements can help decide whether a specific low-level operation or data layout is promising, but they do not measure integration overhead, complete growth traversal, simulation event handling, or UI behaviour.

## Interpreting benchmark results

- Use Release captures for comparisons. The runner enforces this.
- Compare runs made with the same compiler/toolchain, machine, power mode, and source revision.
- Inspect raw observations as well as summaries. A median alone can hide multimodal or unstable timings.
- Treat the benchmark's interleaved ordering and paired comparisons as part of its methodology; do not casually reorder or filter observations before validation.
- A faster isolated kernel is only evidence about that kernel workload. It is not proof of end-to-end simulation speedup.
- Keep correctness/contract results separate from performance claims.
- For complete solver behaviour, use [native deterministic tests](../native/README.md). For the broader testing architecture, see the [top-level tests guide](../README.md).

## Maintenance guidance

When modifying these experiments:

1. Preserve the documented arithmetic order where matching production expressions is intentional.
2. Keep the compare-only ownership control separate from sequential ownership updates.
3. Keep workload preparation outside timed regions.
4. Preserve deterministic input generation and record its seeds.
5. Update contract tests when changing input validation, boundary behaviour, or ownership semantics.
6. Update the CSV validator and this README whenever the workload matrix, variant list, sample structure, or output schema changes.
7. Do not describe the isolated kernels as production solver optimizations until an implementation is actually integrated and separately verified.

This README describes the current isolated kernel source, contract-test target, benchmark target, and runner. It does not claim that the benchmark has been executed on every compiler or machine.
