# Phase 2D: Serial Growth and OpenMP Rendering Experiment

This directory contains the Phase 2D experiment for evaluating an opt-in OpenMP implementation of RGBA rendering against the serial renderer; grain growth remains serial.

It has two related but separate purposes:

1. **Correctness verification**: check that the OpenMP rendering preserves the serial renderer's byte-exact RGBA output.
2. **Performance measurement**: compare serial and OpenMP variants under controlled, interleaved Release workloads, while verifying that every measured variant produces the same final simulation state.

Phase 2D remains experimental benchmark infrastructure. Separately, `MS_ENABLE_OPENMP_KERNELS` can opt the application-facing `MicrostructureCore` shared library into OpenMP rendering; it is OFF by default.

## Files in this directory

| File | Responsibility |
|---|---|
| [Phase2DBenchmark.cpp](Phase2DBenchmark.cpp) | Loads separate serial and parallel engine libraries, runs the interleaved benchmark, verifies complete state equivalence, and writes raw CSV observations. |
| [ValidatePhase2DBenchmarkCsv.py](ValidatePhase2DBenchmarkCsv.py) | Validates the raw capture, verifies workload/variant coverage and exact state-equivalence evidence, and derives paired speedup summaries. |

The CMake target and opt-in options are defined in [../../native/CMakeLists.txt](../../native/CMakeLists.txt). Root-level CMD/PowerShell runners live under [../](../).

## Architecture

The Phase 2D benchmark builds and loads two separate shared libraries from the native engine source:

- **Serial reference library**: `MicrostructureCorePhase2DSerial`
- **Experimental parallel library**: `MicrostructureCorePhase2DParallel`

The rendering-enabled library is compiled with `MICROSTRUCTURECORE_USE_OPENMP` and linked with OpenMP. The growth loop is serial in both libraries. This exercises the current row-parallel renderer; grain growth remains serial in both libraries. The serial library is compiled without that definition.

The benchmark executable, `MicrostructureCorePhase2DBenchmarks`, loads both libraries dynamically from its own output directory. It resolves the required C ABI functions, creates an equivalent simulation for each variant, and compares the parallel result to the serial result.

This design is deliberate:

- Both implementations run in one benchmark process.
- Process startup is outside the timed stepping region.
- The same executable controls workload setup, measurement order, state capture and comparisons.
- The serial library is the reference for correctness, not merely a timing baseline.
- The production shared-library target is not replaced by either experiment library.

## Workload matrix

The benchmark currently contains 18 workloads. Rendering is measured independently for every workload and variant.

### Injected-grain workloads

Nine workloads use deterministic grid-injected grains:

| Domain | Injected grain counts |
|---|---|
| 256 × 256 | 16, 64, 256 |
| 512 × 512 | 16, 64, 256 |
| 1024 × 1024 | 16, 64, 256 |

Stochastic nucleation is disabled for these cases. Grain positions and velocities are generated deterministically.

### Stochastic nucleation workloads

Nine workloads use the stochastic nucleation path:

| Domain | Expected nuclei used to derive the rate |
|---|---|
| 256 × 256 | 4, 16, 64 |
| 512 × 512 | 4, 16, 64 |
| 1024 × 1024 | 4, 16, 64 |

The expected-nuclei value is used to derive the nucleation rate for a fixed simulation duration. It is not a promise that every stochastic run will produce exactly that number of nuclei. The same fixed input seed is used by each serial/parallel comparison.

## Variants compared

Each workload is measured with six variants:

| Variant | Implementation | Requested OpenMP threads |
|---|---|---:|
| `serial` | Serial library | 1 |
| `parallel_1` | Experimental OpenMP library | 1 |
| `parallel_2` | Experimental OpenMP library | 2 |
| `parallel_4` | Experimental OpenMP library | 4 |
| `parallel_8` | Experimental OpenMP library | 8 |
| `parallel_16` | Experimental OpenMP library | 16 |

Before measurement, the executable disables OpenMP dynamic teams and verifies that the runtime can create the requested team sizes. The CSV records requested and actual thread counts.

The one-thread OpenMP variant is useful as a comparison with the serial implementation because it exercises the parallel build without requesting multiple worker threads.

## Measurement methodology

The capture uses:

- Fixed input seed: `12345`.
- Three warm-up blocks per workload.
- Eleven measured blocks per workload.
- Four simulation steps per sample.
- `delta_time = 0.25` seconds per step.
- Final simulation time: 1.0 second.

For every measured block, all six variants are run once. Their execution order is shuffled deterministically using a workload/block-specific order seed. The order is interleaved within each block rather than running every serial sample first and every parallel sample afterward.

Growth timing measures only the four calls to the engine's step function and should be equivalent across variants because grain growth is serial in both. Rendering timing is measured separately after growth, using two warm-up frames and ten measured frames. Simulation creation, parameter setup, grain injection, snapshot capture and state comparison are outside both timed regions.

This reduces measurement contamination from setup and verification work. It does not eliminate operating-system scheduling, CPU frequency changes, thermal effects or other machine-level noise.

## Correctness is checked for every measured block

Performance observations are accepted only after the benchmark verifies the final state of every variant against the serial result for that same workload and block.

The captured state includes:

- Final simulation time, compared bit-for-bit as a `double`.
- Historical transformed coverage, compared bit-for-bit.
- Final nucleus count.
- Complete pixel-owner array.
- Complete pixel arrival-time array, compared byte-for-byte.
- Complete rendered RGBA buffer.
- A 64-bit FNV-1a state hash over the captured state.

The benchmark emits samples only after all six variants in a measured block have passed the state comparison. If a state differs, the benchmark fails with workload, block and variant context rather than emitting a successful measurement for that block.

This is stronger than comparing coverage or nucleus count alone. It guards against a parallel implementation that appears statistically similar but assigns different owners or arrival times to pixels.

The benchmark also has a CTest contract mode, invoked with `--self-test`. It dynamically loads both libraries and checks a small injected-grain state across the serial and parallel variants before a full performance capture.

## Raw CSV format

The benchmark writes raw observations to the CSV path supplied as its command-line argument. Each row includes separate growth and rendering timings.

The raw CSV contains one row for every measured workload/block/variant combination. The current capture therefore contains:

`18 workloads × 11 measured blocks × 6 variants = 1,188 raw rows`

The schema is versioned as `2D-growth-render-v2`. Its columns include:

| Column group | Examples |
|---|---|
| Workload identity | workload name/type, domain size, injected grains or expected nuclei, seed |
| Measurement identity | block index, variant, requested/actual threads, order seed, order position |
| Capture setup | warm-up blocks, measured blocks, steps per sample, timestep |
| Timing | growth elapsed nanoseconds, nanoseconds per step, steps per second; render elapsed nanoseconds and nanoseconds per frame |
| Simulation result | final time, coverage, nucleus count |
| Equivalence evidence | state hash, `state_verified` |
| Build/host metadata | compiler, compiler version, C++ standard, configuration, OS, architecture, hardware threads, CPU, machine, source revision, OpenMP version |

The capture includes enough metadata to identify the toolchain, build, source revision and host environment used for a measurement.

## CSV validation and derived summaries

`ValidatePhase2DBenchmarkCsv.py` is run automatically by the full benchmark PowerShell runner after raw capture.

The validator checks:

- Exact raw CSV header and presence of all required fields.
- Consistent build/host/compiler/source metadata across the capture.
- Expected schema version and fixed benchmark constants.
- Release build configuration.
- Valid OpenMP metadata and hardware-thread count.
- The exact 18-workload matrix.
- The six expected variants and their requested/actual thread counts.
- Eleven measured blocks per workload.
- Four steps per sample and the expected timestep/final time.
- Positive finite timing values and consistent derived throughput.
- Valid coverage, nucleus count and state-hash format.
- Exactly one sample for every workload/block/variant combination.
- Six variants and six distinct order positions in every block.
- Unique block order seeds and sufficiently shuffled execution orders.
- Matching state hashes, coverage and nucleus counts across the variants within every block.
- A stable state hash across all measured blocks for each fixed-seed workload.

It then derives 108 summary rows:

`18 workloads × 6 variants = 108 summary rows`

The summary CSV contains:

- Sample count.
- Median, minimum, maximum and median absolute deviation (MAD) of elapsed time.
- Median nanoseconds per step and steps per second.
- Median/minimum/maximum/MAD render nanoseconds per frame and paired render speedup versus the serial library.
- Median/minimum/maximum/MAD speedup relative to the serial sample from the same block.
- Parallel efficiency for parallel variants.
- Median final time, coverage and nucleus count.
- State-verification status.

Speedup is paired by measured block: the serial elapsed time from a block is divided by the corresponding variant's elapsed time from that same block. It is not calculated by dividing unrelated aggregate averages.

The validator writes the summary file separately from the raw observations so the raw evidence remains available for inspection.

## Generated output

With the default build directory, the runner writes:

```text
build_phase_2d_benchmark/
  phase2d-benchmark-bin/
    MicrostructureCorePhase2DSerial.dll
    MicrostructureCorePhase2DParallel.dll
    MicrostructureCorePhase2DBenchmarks.exe
  phase2d-benchmark-output/
    phase2d-kernels-raw.csv
    phase2d-kernels-summary.csv
```

The exact platform-specific library suffix and configuration subdirectory can vary by generator/toolchain. The runner checks the configured output path and locates the benchmark executable accordingly.

These generated files are measurement artifacts, not source files. Keep them in the selected build directory unless a specific result is intentionally being archived.

## Running the Phase 2D benchmark

The recommended Windows entry point is:

```bat
tests\run-native-phase-2d-benchmarks.cmd
```

The runner defaults to:

- Build directory: `build_phase_2d_benchmark`.
- Configuration: `Release`.
- CMake option: `MS_ENABLE_PHASE_2D_BENCHMARK=ON`.

It also sets the OpenMP environment to disable dynamic teams and starts with one requested thread before the executable selects each variant.

### Contract-only check

Run this first to configure/build the two libraries and benchmark executable, then execute the CTest dynamic-loading/state-equivalence smoke test without performing the full 18-workload capture:

```bat
tests\run-native-phase-2d-benchmarks.cmd -ContractOnly
```

### Full Release capture

Run the same command without `-ContractOnly`:

```bat
tests\run-native-phase-2d-benchmarks.cmd
```

The full run performs the interleaved capture and then validates the raw CSV and writes the summary CSV.

The script explicitly rejects configurations other than Release. Debug timings are not accepted as Phase 2D performance measurements.

You can override the build directory:

```bat
tests\run-native-phase-2d-benchmarks.cmd -BuildDirectory build_phase_2d_benchmark -Configuration Release
```

## Running the Phase 2D correctness experiment

The separate correctness runner builds the ordinary serial engine, its deterministic reference tests, and the opt-in OpenMP test executable.

Run:

```bat
tests\run-native-phase-2d-experiment.cmd
```

The runner enables:

`MS_ENABLE_PHASE_2D_EXPERIMENT=ON`

It then runs:

- `MicrostructureCore.DeterministicReference` against the serial test build.
- `MicrostructureCore.Phase2DParallelReference` against the experimental parallel test build.

The parallel build uses the same native deterministic test source and reference solver, with the experimental parallel definition and profiling test seam enabled. It also checks the requested OpenMP team sizes and fixed-seed thread-count determinism.

This runner requires a C++ compiler toolchain with usable OpenMP support. If OpenMP is unavailable, CMake stops with an explicit configuration error. Normal serial builds remain available with the option disabled.

The benchmark runner and correctness runner answer different questions:

- The correctness runner compares the serial and experimental implementation against the deterministic reference test suite.
- The benchmark runner measures Release performance and verifies serial/parallel state equivalence for each measured workload block.

## CMake options and production boundary

The Phase 2D infrastructure is opt-in:

| CMake option | Purpose |
|---|---|
| `MS_ENABLE_PHASE_2D_EXPERIMENT` | Builds the experimental parallel deterministic-reference test executable. |
| `MS_ENABLE_PHASE_2D_BENCHMARK` | Builds separate serial/parallel engine libraries, the dynamic-loading benchmark executable, and its CTest contract. |

Both options require `BUILD_TESTING=ON` and a usable OpenMP C++ toolchain.

**Production boundary:** `MicrostructureCore` remains serial in the default configuration. The separate `MS_ENABLE_OPENMP_KERNELS` option (OFF by default, requires `BUILD_TESTING=ON`) enables `MICROSTRUCTURECORE_USE_OPENMP` and links `OpenMP::OpenMP_CXX` directly to the application-facing shared library, while also building OpenMP correctness executables. The Phase 2D benchmark continues to use its own isolated serial and OpenMP library variants for controlled measurements.

## Interpreting results

- Compare captures from the same machine, operating-system state, power mode, compiler, compiler version, build configuration and source revision.
- Use the paired per-block speedups and their spread. Do not infer performance from one favourable sample.
- Inspect both elapsed-time distributions and parallel efficiency. More threads do not guarantee better scaling.
- The 1-thread OpenMP variant helps distinguish the overhead of the parallel build/path from the serial baseline.
- Consider workload type and domain size. Injected and stochastic workloads exercise different event-generation and growth conditions.
- Treat state verification as a prerequisite for interpreting performance. A faster but state-divergent implementation is not an equivalent optimization.
- Do not extrapolate isolated benchmark throughput directly to UI responsiveness or complete application performance.

## Maintenance guidance

When changing Phase 2D:

1. Keep the Phase 2D benchmark's serial and parallel engine variants isolated from each other; production-library OpenMP enablement is controlled separately by `MS_ENABLE_OPENMP_KERNELS`.
2. Preserve exact state comparisons, not only aggregate metrics or hashes.
3. Update the workload matrix, variant list, block schedule and CSV validator together.
4. Keep Release enforcement for performance captures.
5. Preserve paired same-block speedup calculations and randomized interleaving.
6. Update this README when CMake options, runner behaviour, output paths, schema fields or correctness guarantees change.
7. Describe application-facing OpenMP rendering as opt-in functionality only; the default production build remains serial.

This README describes the current Phase 2D correctness and benchmark infrastructure, including the OpenMP rendering implementation with serial grain growth. It does not claim that the experiment or full benchmark has been run on every machine or compiler.
