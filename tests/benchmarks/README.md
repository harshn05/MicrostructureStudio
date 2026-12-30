# Native Solver Benchmarks

This directory contains the native simulation workload benchmark and the Python validator for its CSV output.

The benchmark measures two parts of the native engine using repeatable workloads:

- **Simulation stepping**: time taken to advance a simulation through a fixed sequence of time steps, plus derived step throughput.
- **RGBA rendering**: average time to render the final simulation state into an RGBA buffer.

It is a performance measurement tool, not a correctness test. Use the native deterministic reference tests in [native deterministic tests](../native/README.md) when checking numerical correctness. This benchmark records simulation metrics as context, but it does not compare the solver against the independent reference implementation.

## Files

| File | Responsibility |
|---|---|
| [NativeBenchmarks.cpp](NativeBenchmarks.cpp) | Creates the benchmark workloads, performs warm-up and measured runs, measures stepping/rendering, and writes metadata, raw observations, and statistical summaries to CSV. |
| [ValidateNativeBenchmarkCsv.py](ValidateNativeBenchmarkCsv.py) | Validates the CSV schema and workload coverage, checks raw sample indices, and independently recomputes summary statistics from the raw measurements. |

The executable target is defined in [../../native/CMakeLists.txt](../../native/CMakeLists.txt) as `MicrostructureCoreBenchmarks`. The Windows runner is [../run-native-benchmarks.cmd](../run-native-benchmarks.cmd), which delegates to [../run-native-benchmarks.ps1](../run-native-benchmarks.ps1).

## Workload design

The benchmark uses a fixed seed and fixed model parameters to make workload construction repeatable.

### Injected-grain workloads

For these workloads, nucleation is disabled and a known number of grains is inserted on a regular grid using the test-only `ms_test_add_grain` function.

The benchmark runs each combination of:

- Domain sizes: 256 × 256, 512 × 512, and 1024 × 1024 pixels.
- Injected grain counts: 16, 64, and 256.

This produces 9 injected-grain workloads. These cases focus on growth and ownership work from a controlled initial grain population.

### Stochastic nucleation workloads

For these workloads, the benchmark enables stochastic nucleation and derives the nucleation rate from the requested expected nucleus count, domain area, and fixed final simulation time.

It runs each combination of:

- Domain sizes: 256 × 256, 512 × 512, and 1024 × 1024 pixels.
- Expected nuclei: 4, 16, and 64.

This produces 9 stochastic workloads. The expected nucleus count is used to set the rate; it is not a guarantee that every individual stochastic run will finish with exactly that many nuclei.

Across both workload families, the benchmark currently captures **18 workload configurations**.

## Measurement procedure

For each workload configuration:

1. Create a fresh simulation using the fixed seed.
2. Apply the workload's nucleation rate and velocity limits.
3. For injected cases, add the grid of deterministic grains.
4. Advance the simulation for 32 steps, each with `delta_time = 1/32` seconds.
5. Measure the total time spent in those 32 calls to `ms_step`.
6. Calculate step throughput from the measured stepping duration.
7. Perform 5 rendering warm-up iterations.
8. Measure 30 RGBA rendering iterations and report the average time per render.
9. Record coverage and final nucleus count.
10. Destroy the simulation.

The harness performs 2 complete warm-up runs per workload configuration, then 7 measured runs. Each measured run is a fresh simulation.

The benchmark uses `std::chrono::steady_clock` for elapsed-time measurement. It reports median, minimum, maximum, and median absolute deviation (MAD) across the 7 measured runs.

MAD is calculated as the median of the absolute deviations from the sample median. It gives a robust indication of run-to-run spread without relying on the minimum/maximum alone.

## CSV output

The benchmark writes CSV text to standard output. The PowerShell runner registers the executable with CTest in verbose mode, so the CSV appears in the test output.

The file begins with metadata records, followed by one header row:

```csv
record_type,workload,size,grains_or_expected_nuclei,seed,run_index,nucleation_rate,minimum_velocity,maximum_velocity,metric,value,minimum,maximum,mad
```

### Metadata records

Metadata rows have three columns:

```csv
metadata,<key>,<value>
```

The current metadata includes:

- Schema version (currently 2).
- Compiler and C++ standard.
- Hardware thread count.
- Operating system and architecture.
- CPU model and machine name when available from the environment.
- Build configuration and source revision.
- Fixed random seed.
- Number of warm-up runs and measured runs.
- Steps per run and time increment.
- Rendering warm-up and measured iteration counts.

Some platform-specific metadata may be reported as unavailable when the corresponding environment variable is not set.

### Raw measurement records

A `run` record contains one measured value. Each workload has 7 samples for each of these metrics:

| Metric | Meaning |
|---|---|
| `step_total_ms` | Total elapsed time for the 32 simulation steps, in milliseconds. |
| `steps_per_second` | Throughput calculated from 32 steps divided by the measured stepping duration. |
| `render_ms` | Average milliseconds per RGBA render over the 30 measured render iterations. |
| `coverage` | Historical transformed coverage reported by the simulation at the end of the run. |
| `nucleus_count` | Final number of nuclei/grains reported by the simulation. |

### Summary records

A `summary` record stores four values derived from the seven raw samples for the same workload and metric:

- `value`: median.
- `minimum`: minimum raw sample.
- `maximum`: maximum raw sample.
- `mad`: median absolute deviation.

The summary values are not trusted blindly. The Python validator recomputes them from the raw records and compares them with the emitted summary.

## CSV validation

`ValidateNativeBenchmarkCsv.py` is a separate validation step for a saved benchmark CSV file.

It checks:

- The expected 14-column header appears exactly once.
- Metadata rows have the expected three-column shape.
- Required metadata fields are present.
- The schema version is supported (currently version 2).
- Data rows have the expected number of columns.
- Record types and metric names are recognized.
- Raw sample rows do not contain summary-only fields.
- Every workload/metric group has exactly run indices 0 through 6.
- Every raw metric group has a matching summary row.
- Median, minimum, maximum, and MAD match independently recomputed values within the validator's numeric tolerance.
- No unexpected summary rows remain without raw observations.
- Exactly 18 workloads and all 5 expected metric groups per workload are present.

On success, it prints the number of workloads, raw metric groups, raw rows, verified summaries, source revision, and available host identity. On failure, it exits with a non-zero status and reports the violated condition.

The validator is intentionally strict about the current schema and workload matrix. If the benchmark output schema, workload count, metric set, or sample count changes, update the validator and this README together.

## Building and running

### Recommended Windows runner

From the repository root, run:

```bat
tests\run-native-benchmarks.cmd
```

The CMD wrapper invokes the PowerShell runner. By default, the script:

1. Collects CPU model and installed physical memory information for the host log.
2. Configures CMake in `build-native-benchmarks` with `BUILD_TESTING=ON` and `MICROSTRUCTURECORE_REGISTER_BENCHMARK_TEST=ON`.
3. Builds the `MicrostructureCoreBenchmarks` target.
4. Runs the CTest test named `MicrostructureCore.PerformanceBaseline` with verbose output.

The benchmark target is excluded from ordinary all-target builds and is requested explicitly by the runner.

You can override the build directory and configuration:

```bat
tests\run-native-benchmarks.cmd -BuildDirectory build-native-benchmarks -Configuration Release
```

### Manual CMake build

The equivalent build and execution steps are:

```powershell
cmake -S . -B build-native-benchmarks -DBUILD_TESTING=ON -DMICROSTRUCTURECORE_REGISTER_BENCHMARK_TEST=ON
cmake --build build-native-benchmarks --config Release --target MicrostructureCoreBenchmarks
ctest --test-dir build-native-benchmarks -C Release -R MicrostructureCore.PerformanceBaseline --output-on-failure --verbose
```

### Save the CSV and validate it separately

The benchmark writes CSV to standard output rather than accepting an output-file argument. To preserve the CSV for later analysis, run the benchmark executable directly and redirect standard output to a file.

For a Visual Studio multi-configuration build, the executable is normally under `native/Release`:

```powershell
.\build-native-benchmarks\native\Release\MicrostructureCoreBenchmarks.exe > .\build-native-benchmarks\native-benchmark.csv
```

Then validate the saved file:

```powershell
python .\tests\benchmarks\ValidateNativeBenchmarkCsv.py .\build-native-benchmarks\native-benchmark.csv
```

For a single-configuration generator, the executable may be under `native/` without the `Release` subdirectory. Use the actual path produced by that generator.

The normal `run-native-benchmarks.cmd` workflow runs the benchmark through CTest; it does not itself invoke `ValidateNativeBenchmarkCsv.py` or save a CSV file. The standalone validator command above is for a CSV file captured separately.

## Prerequisites

- CMake 3.21 or newer.
- A supported C++17 compiler toolchain.
- CTest, normally included with CMake.
- Python 3 for standalone CSV validation.
- On Windows, the supplied CMD/PowerShell runner also uses PowerShell and Windows CIM to report CPU and memory details.

The benchmark compiles the production `MicrostructureCore.cpp` implementation with the test-only definition `MICROSTRUCTURECORE_TESTING`, because deterministic grain injection uses a test seam. It does not benchmark the managed Avalonia UI or the P/Invoke layer.

## Interpreting results

Use the measurements to compare builds or investigate performance changes under a controlled workload. Keep the following in mind:

- Compare results from the same machine, power mode, compiler/toolchain, build configuration, and source revision whenever possible.
- Prefer median and MAD over a single fastest run. The minimum is especially sensitive to favourable scheduling and cache conditions.
- Step throughput and total step time describe the same stepping interval from different perspectives; they are not independent measurements.
- Rendering time is measured after the simulation steps and has its own warm-up and measured iterations.
- Coverage and nucleus count are useful workload/result context, but this benchmark does not assert a reference-correctness result for them.
- Do not compare Debug and Release results as though they were equivalent performance configurations.
- A benchmark result alone does not prove a speedup is caused by a particular code change. Use profiling and repeatable before/after captures to investigate attribution.

For solver correctness, run [the native deterministic reference tests](../native/README.md). The separate [native profiling guide](../profiling/README.md) describes paired instrumented/uninstrumented captures and internal work counters; it uses the same 18 workload configurations but a different four-step timing window. These profiling captures are not interchangeable with the 32-step benchmark measurements documented here. For the full test workflow index, see the [top-level test guide](../README.md).

## Maintenance guidance

When changing the benchmark:

1. Update workload dimensions/counts, seeds, model parameters, or iteration counts in this document if they change in the source.
2. Keep warm-up and measured samples separate.
3. Preserve raw samples so the validator can independently recompute summaries.
4. Update the CSV validator whenever the header, metadata contract, metric set, workload matrix, or sample count changes.
5. Keep generated build directories and benchmark captures outside the source tree.
6. Do not describe this executable as a correctness test or claim that the runner validates the CSV unless the workflow actually invokes the validator.

This README documents the current benchmark source, validator, and runner wiring. It does not claim that a benchmark has been executed on every machine or toolchain.
