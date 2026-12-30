# Native Profiling

This directory contains the native profiling harness used to inspect where the microstructure solver spends time and how much profiling instrumentation changes externally observed runtime.

The profiling setup builds two executables from the same native engine and workload harness:

- **Instrumented profiler**: enables `MICROSTRUCTURECORE_PROFILE` and collects internal stage timers and operation counters.

- **Uninstrumented baseline**: compiles the same code without the profiling definition, providing external timing measurements for the same workloads without profile-only counters and timers.

The two captures are validated together. The purpose is both to understand solver work and to estimate the measurement perturbation introduced by instrumentation.

## Files

| File | Responsibility |
|---|---|
| [NativeProfiler.cpp](NativeProfiler.cpp) | Runs the workload matrix, records external timings and profile metrics when enabled, writes raw CSV observations, and prints median/minimum/maximum summaries. |
| [ValidateNativeProfilingCsv.py](ValidateNativeProfilingCsv.py) | Validates the baseline and instrumented CSV files as a matched pair and reports external step-time overhead. |
| [../run-native-profiling.ps1](../run-native-profiling.ps1) | Configures/builds both executables, runs both captures, and invokes the validator. |
| [../run-native-profiling.cmd](../run-native-profiling.cmd) | CMD entry point for the PowerShell runner. |
| [../../native/MicrostructureCore.cpp](../../native/MicrostructureCore.cpp) | Native solver implementation containing the optional profiling instrumentation. |
| [../../native/MicrostructureCore.h](../../native/MicrostructureCore.h) | Defines `MS_ProfileMetrics` and the profile-only C ABI declarations when the profiling macro is enabled. |

The CMake targets are declared in [../../native/CMakeLists.txt](../../native/CMakeLists.txt).

## What is measured

The harness measures the solver's nucleation, growth and rendering work, alongside external wall-clock timings.

### External timings

- **`external_step_ms`**: wall-clock duration of the four `ms_step` calls in one sample.

- **`external_render_ms`**: average wall-clock duration per render over 30 measured render iterations, after five render warm-ups.

These measurements are made by the harness using `std::chrono::steady_clock`.

### Instrumented stage timings

When `MICROSTRUCTURECORE_PROFILE` is enabled, the engine reports:

- Nucleation stage time.

- Total growth stage time.

- Growth traversal time.

- Grain setup time.

- Render time.

The stage timers are accumulated inside the engine. The profiler explicitly notes that stage timers include timer-call overhead.

### Work counters

The profile metrics expose counts that help explain the work performed by the solver:

| Metric | Meaning |
|---|---|
| `bounding_box_pixels` | Pixels in the coarse grain bounding-box ranges considered by growth traversal. |
| `row_scan_pixels` | Pixels visited in the per-row candidate scan. |
| `annulus_pixels` | Pixels that pass the squared-distance/radius test and proceed to arrival-time calculation. |
| `ownership_updates` | Pixels whose stored arrival time is improved and whose owner is updated. |
| `grains_visited` | Grain records visited by growth processing. |
| `grains_skipped_before_birth` | Grains skipped because their birth time is later than the current step time. |
| `nonempty_bounding_boxes` | Grain bounding boxes that contain a non-empty region to process. |
| `rows_visited` | Rows considered by the growth traversal. |
| `rows_rejected_vertical` | Rows rejected by the vertical-distance bound. |
| `rows_with_candidate_spans` | Rows with a non-empty candidate x-span. |
| `arrival_evaluations` | Candidate pixels for which arrival time is evaluated. |
| `ownership_comparisons` | Candidate arrivals compared with the stored pixel arrival. |
| `render_edge_pixels` | Edge pixels identified during rendering. |
| `render_pixels` | Pixels processed during rendering. |

The harness reports `render_edge_pixels_per_frame`, derived by dividing the profile edge-pixel count by the number of measured render iterations.

Counters are workload-dependent. They describe work for the measured simulation, not an independent theoretical complexity estimate.

## Workload matrix

The harness runs 18 workloads.

### Injected-grain cases

Nine deterministic cases inject grains on a regular grid:

| Domain | Grain counts |
|---|---|
| 256 × 256 | 16, 64, 256 |
| 512 × 512 | 16, 64, 256 |
| 1024 × 1024 | 16, 64, 256 |

The grain positions are derived from the grid dimensions. Grain velocities vary deterministically with the grain index.

### Stochastic cases

Nine cases exercise stochastic nucleation:

| Domain | Target nuclei used to derive the rate |
|---|---|
| 256 × 256 | 4, 16, 64 |
| 512 × 512 | 4, 16, 64 |
| 1024 × 1024 | 4, 16, 64 |

The target-nuclei value is used to calculate the nucleation rate for the fixed one-second simulation interval. It is not a guaranteed final nucleus count.

Both workload families use seed `12345`.

## Sampling methodology

Each workload is run with:

- Two warm-up runs.

- Seven measured runs.

- Four simulation steps per run.

- A timestep of `0.25` per step.

- Five render warm-up iterations.

- Thirty measured render iterations.

The step timer encloses only the four `ms_step` calls. Grain setup happens before this external step timer. Rendering is measured separately.

For each workload, the harness prints the median, minimum and maximum of the seven measured values for each reported metric. Raw samples are also written to CSV.

This runner executes the full uninstrumented baseline capture and the full instrumented capture sequentially. By default, the baseline runs first. Use `-InstrumentedFirst` to reverse the order. This makes the order explicit, but does not remove all possible effects from temperature, power state, background load or frequency scaling. For sensitive comparisons, repeat captures and keep the machine conditions comparable.

## Why the uninstrumented baseline matters

Profiling changes the code being measured: profile-only counters add increments, and stage timers add clock reads and duration accounting.

The baseline executable uses the same `NativeProfiler.cpp` harness and workload definitions but is compiled without `MICROSTRUCTURECORE_PROFILE`. It still measures external step and render timings, but its profile-only metric fields remain at their default values.

The validator compares the external `external_step_ms` measurements from the two captures. For each workload, it calculates:

`(instrumented median / baseline median - 1) × 100`

This is an estimate of the runtime perturbation associated with enabling the instrumentation for this harness and workload. It is not a universal correction factor, nor does it prove that every individual counter or stage timer has zero impact.

The stage timings and operation counters are available only in the instrumented capture. Use the uninstrumented external timing as the reference when considering the overhead.

## Raw CSV

Each executable receives exactly one argument: the path to its raw output CSV.

The raw schema is `2C1-raw-v2`. It records:

- Instrumentation enabled/disabled state.

- Build configuration and source revision.

- Compiler identifier and hardware thread count.

- Fixed seed, warm-up count, measured run count, step count and render iteration count.

- Workload type, domain size, target grain/nuclei count and run index.

- External step/render timings.

- Internal stage timings and operation counters.

- Coverage and final nucleus count.

Each capture contains:

`18 workloads × 7 measured runs = 126 raw rows`

The executable also prints metadata and a human-readable CSV-style summary to standard output. The raw file is the per-run observation record consumed by the validator.

## Validation and overhead report

The validator expects two files, in this order:

1. Uninstrumented baseline raw CSV.

2. Instrumented raw CSV.

It checks both captures for:

- Exact expected CSV fields.

- Schema version `2C1-raw-v2`.

- Correct instrumentation mode.

- Release build configuration.

- Consistent metadata within each capture.

- Matching build configuration, source revision, compiler, host thread count and workload setup between the two captures.

- Fixed seed, warm-up count, measured run count and steps per sample.

- All 18 expected workload combinations.

- Seven measured samples per workload with run indices 1 through 7.

- Finite numeric values.

After validation, it prints a workload-by-workload table of baseline median step time, instrumented median step time and estimated overhead percentage. It also prints an aggregate observation-median comparison and the source revision/compiler metadata.

The aggregate value is a summary of the captured external step observations. It should not replace the per-workload overhead values when workload sizes and types differ.

## Running the profiler

The recommended Windows entry point is:

```bat
tests\run-native-profiling.cmd
```

The default build directory is `build-native-profiling`, and the default configuration is `Release`.

The runner:

1. Reads CPU model and installed physical memory metadata.

2. Configures CMake with `BUILD_TESTING=ON`.

3. Builds `MicrostructureCoreProfiler` and `MicrostructureCoreProfilerBaseline`.

4. Locates both executables under the generated native output directory.

5. Runs the two captures in the selected order.

6. Validates both raw CSV files together.

Default execution order is baseline first, then instrumented.

To run the instrumented capture first:

```bat
tests\run-native-profiling.cmd -InstrumentedFirst
```

To use another build directory:

```bat
tests\run-native-profiling.cmd -BuildDirectory build-native-profiling
```

To select another CMake configuration:

```bat
tests\run-native-profiling.cmd -Configuration Release
```

The validator requires both captures to identify the build configuration as Release. A non-Release capture will be rejected.

## Output files

With the default build directory, the runner writes:

```text
build-native-profiling/
  native/
    Release/
      MicrostructureCoreProfiler.exe
      MicrostructureCoreProfilerBaseline.exe
  profiling-output/
    baseline-raw.csv
    instrumented-raw.csv
```

The generated executable subdirectory can vary with the CMake generator. The PowerShell runner checks both the configuration-specific and non-configuration-specific locations.

The profiler emits its summary to standard output. The validator emits the paired overhead report to standard output; the runner does not create a separate summary CSV.

## CMake and production boundary

Both profiler executables are opt-in targets created when `BUILD_TESTING=ON`:

- `MicrostructureCoreProfiler` compiles the native engine with `MICROSTRUCTURECORE_PROFILE` and `MICROSTRUCTURECORE_TESTING`.

- `MicrostructureCoreProfilerBaseline` compiles the same engine and harness with `MICROSTRUCTURECORE_TESTING`, but without `MICROSTRUCTURECORE_PROFILE`.

Both targets are excluded from the normal build by `EXCLUDE_FROM_ALL` and are explicitly built by the profiling runner.

The shipped `MicrostructureCore` shared-library target is defined separately and does not enable `MICROSTRUCTURECORE_PROFILE`. Profile-only fields and functions in the public header/source are conditional on the profiling macro. This keeps the instrumentation out of the ordinary production library build.

The profiling executable also uses test-only grain injection to establish deterministic injected-grain cases. Those test hooks are compiled under `MICROSTRUCTURECORE_TESTING`, not into the shipped shared library.

## How this differs from the benchmark harness

The [native solver benchmark guide](../benchmarks/README.md) measures 32 simulation steps per sample and reports stepping throughput, render time, coverage, and nucleus count. This profiler measures four steps per sample and adds internal stage timings and work counters, with a paired uninstrumented capture to estimate instrumentation overhead. Although both currently use the same 18 workload configurations, their timing windows and output contracts differ; their results should not be treated as directly interchangeable.

## Interpreting results

- Start with the external step and render timings to understand end-to-end work inside the measured regions.

- Use stage timings to see whether nucleation, growth or rendering dominates, while remembering that the timers add overhead.

- Use traversal and ownership counters to understand how much candidate work is performed relative to successful ownership updates.

- Compare injected and stochastic workloads separately. They exercise different event-generation paths.

- Compare the instrumented and baseline external step medians before trusting the instrumented stage timings.

- Keep source revision, compiler, configuration and host conditions fixed when comparing changes.

- Treat seven measured runs as a small sample. Median/minimum/maximum describe this capture; repeated captures are useful when differences are small.

- Do not interpret a counter reduction as a speedup by itself. Check the external timings as well.

## Maintenance guidance

When changing the native profile metrics or harness:

1. Update `MS_ProfileMetrics` in [../../native/MicrostructureCore.h](../../native/MicrostructureCore.h), the corresponding accounting in [../../native/MicrostructureCore.cpp](../../native/MicrostructureCore.cpp), this harness and the validator together.

2. Keep the instrumented and uninstrumented workload definitions identical.

3. Preserve the raw schema versioning when changing the CSV contract.

4. Keep the paired validator strict about Release configuration and matching source/build metadata.

5. Distinguish internal stage timers from external wall-clock measurements.

6. Document any changes to workload dimensions, run counts, metric names or output paths here.

This README describes the profiling code and runner contract. It does not claim that a profiling capture or benchmark has been executed as part of this documentation change.
