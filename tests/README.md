# Tests, Benchmarks and Validation

The `tests/` directory contains the repository's automated verification code and its supporting benchmark and profiling tools.

It is not part of the desktop application's runtime. The files here are used by developers to check that the managed application layer, native simulation engine, rendering paths, and selected experimental implementations behave as expected. Separate opt-in tools measure performance and produce machine-readable observations.

The directory has two related but distinct purposes:

1. **Correctness and contract verification**: detect regressions in numerical behaviour, native/managed integration, rendering output, data validation, worker lifecycle, and supporting algorithms.
2. **Performance investigation**: capture repeatable workloads, compare implementation variants, profile internal work, and validate the resulting CSV data.

A successful benchmark is not a substitute for correctness tests. Likewise, a correctness test passing does not establish a performance improvement.

## Directory map

| Path | Purpose |
|---|---|
| [managed/](managed/) | Standalone managed-layer validation tests for the .NET application code. |
| [native/](native/) | Native C++ simulation and C ABI verification tests. |
| [reference/](reference/) | Independent deterministic reference solver used to check the production native solver. |
| [rendering/](rendering/) | Rendering equivalence tests and rendering performance benchmark. |
| [spatial/](spatial/) | Isolated tests for conservative tile-pruning support logic and summary invariants. |
| [benchmarks/](benchmarks/) | Native solver workload benchmark and raw-CSV validator. |
| [profiling/](profiling/) | Instrumented native profiler, uninstrumented comparison executable source, and profiling CSV validator. |
| [kernels/](kernels/) | Standalone kernel contract tests, kernel benchmark implementation, and CSV validator. |
| [phase2d/](phase2d/) | Experimental serial-versus-OpenMP Phase 2D benchmark and its CSV validator. |

The root-level `run-*.cmd` files are convenient Windows entry points. Each delegates to a corresponding PowerShell script in the same directory. The PowerShell scripts contain the actual configure, build, execution, and validation steps.

## What each test area verifies

### Managed application tests

Location: [managed/](managed/)

Project: `MicrostructureStudio.ManagedTests.csproj`

This is a small executable test harness targeting .NET 11. It references the production `managed/MicrostructureStudio.csproj` project and exercises internal managed implementation types through the test assembly's friend-assembly access.

The current test groups cover:

- **Run-record validation**: supported schema version, malformed JSON, duplicate properties, dimensions, UTC timestamps, timestep validity and limits, accumulated-time consistency, metric ranges, and required reproducibility metadata.
- **Simulation replay**: replay behaviour and comparison of recorded versus reproduced run metrics.
- **Simulation worker**: owner-thread session creation and disposal, serialized commands, start/pause/reset behaviour, snapshots, diagnostic counters, and fault handling.
- **Snapshot mailbox and frame validation**: capacity-one publication behaviour, generation handling, and protection against stale or malformed frames.
- **UI responsiveness monitoring**: managed heartbeat and snapshot-application timing behaviour.
- **Managed workload observations**: observation-window data and diagnostic counter handling.
- **Grain statistics**: native grain-area retrieval, area/radius metrics, population summaries, and invalid input handling.
- **Grain-size histograms**: fixed-width/fixed-count bins, edge inclusion, normalized frequencies, probability density, empty populations, and zero-area phantom grains.
- **Scientific data export**: managed CSV/JSON export behaviour.

The harness is implemented as an executable rather than using a test-framework runner. Its `Program.cs` invokes the test groups, prints individual PASS/FAIL messages, and returns a non-zero exit code when any check fails.

Some grain-statistics checks call the real native DLL through P/Invoke. The test runner therefore needs the built native DLL directory on `PATH`; the native test runner below is separate and does not automatically arrange this managed integration-test environment.

### Native simulation tests

Location: [native/](native/)

The main native test source is `SimulationTests.cpp`. It compiles the production `native/MicrostructureCore.cpp` implementation with a test-only deterministic event seam and compares results with the independent solver in [reference/](reference/).

The deterministic reference suite checks the solver's numerical behaviour against expected/reference state, including simulation metrics and pixel-level state. It is intended to catch changes in the numerical path, not merely verify that the DLL loads.

The native C ABI header is also compiled as C11 from `CAbiHeaderCompile.c`. This checks that the public native header remains consumable from C, independently of C++ compilation.

The production shared-library target remains separate from these test executables. Test-only compilation definitions and seams are not enabled in the shipped library.

### Independent reference solver

Location: [reference/](reference/)

- `ReferenceSolver.h`
- `ReferenceSolver.cpp`

This is a deliberately separate reference implementation used by native deterministic tests. Keeping it separate from the production solver makes the comparison useful: the test does not simply call the same production implementation twice and compare it with itself.

When changing the numerical algorithm, preserve the independence and intended mathematical contract of this reference path. See [SCIENTIFIC-MODEL-CONTRACT.md](../SCIENTIFIC-MODEL-CONTRACT.md) for the model contract.

### Rendering verification and benchmark

Location: [rendering/](rendering/)

- `RenderingEquivalenceTests.cpp` checks that the compared rendering implementations produce equivalent output for the same simulation state.
- `RenderingBenchmarks.cpp` measures the rendering alternatives on comparable input states.

The equivalence test is a correctness check. The benchmark is a measurement tool; its output should be interpreted separately from the equivalence result.

### Spatial support tests

Location: [spatial/](spatial/)

- `TilePruningSupportTests.cpp`
- `TilePruningTestSupport.h`

These tests focus on conservative tile-bound/pruning support calculations and associated summary invariants. They are isolated from the production simulation translation unit. Their purpose is to verify that supporting spatial-acceleration logic does not incorrectly exclude candidates or violate its bookkeeping contracts.

### Native solver benchmark

Location: [benchmarks/](benchmarks/)

- `NativeBenchmarks.cpp` defines a deterministic native workload benchmark.
- `ValidateNativeBenchmarkCsv.py` validates the benchmark's machine-readable output.

The runner records basic host information, builds the benchmark target, and runs the registered performance-baseline test. This is intended for controlled performance observations, not as a pass/fail correctness substitute for the deterministic reference tests.

### Native profiling

Location: [profiling/](profiling/)

- `NativeProfiler.cpp` contains the instrumented profiling workload.
- `ValidateNativeProfilingCsv.py` validates the baseline and instrumented observations.

The profiling runner builds two versions of the same workload executable:

- An instrumented profiler with profiling counters/timers enabled.
- An uninstrumented baseline using the same workload source without the profiling instrumentation definition.

It captures both runs and validates their raw CSV files. The default order is baseline first, then instrumented; `-InstrumentedFirst` reverses that order. This helps investigate the cost and distribution of internal work while making the measurement perturbation visible. Profiling observations should not be confused with ordinary uninstrumented solver timings.

### Standalone kernel tests and benchmarks

Location: [kernels/](kernels/)

- `KernelBenchmarkKernels.cpp/.h` contain the isolated kernel implementations.
- `KernelBenchmarkTests.cpp` checks their contracts.
- `KernelBenchmarkMain.cpp` runs the interleaved kernel benchmark.
- `ValidateKernelBenchmarkCsv.py` validates raw observations and derives the summary CSV.

These targets are standalone: they compile the selected test kernels rather than the production `MicrostructureCore.cpp` solver. The contract test verifies the kernels before performance measurements are interpreted. The benchmark runner explicitly requires the Release configuration.

### Phase 2D serial/OpenMP experiment

Location: [phase2d/](phase2d/)

- `Phase2DBenchmark.cpp` dynamically loads separate serial and experimental parallel engine libraries, executes comparable workloads, and verifies the final state against the serial result.
- `ValidatePhase2DBenchmarkCsv.py` validates the raw capture and derives paired speedup summaries.

The associated CMake option is `MS_ENABLE_PHASE_2D_BENCHMARK`. The benchmark compares the serial and experimental OpenMP variants using interleaved workloads and checks that the measured variants produce matching simulation state.

The separate correctness experiment is enabled with `MS_ENABLE_PHASE_2D_EXPERIMENT`; it builds an experimental parallel test executable and compares it against the deterministic reference suite.

**Important production boundary:** the ordinary `MicrostructureCore` shared-library target does not enable the experimental parallel definition or link OpenMP. These Phase 2D targets are explicitly opt-in test/benchmark builds. Their presence here does not mean OpenMP execution is part of the shipped engine.

## Windows prerequisites

The supplied `.cmd` entry points are Windows-oriented. The runners expect the relevant tools to be available on `PATH`:

- CMake (3.21 or newer, as required by the root `CMakeLists.txt`).
- A working C and C++ compiler toolchain supported by the repository's CMake configuration, such as MSVC or MinGW.
- CTest, normally provided by the CMake installation.
- PowerShell.
- .NET SDK 11 for the managed project.
- Python for benchmark/profiling CSV validation scripts.

The Phase 2D experiment and benchmark additionally require a C++ toolchain with usable OpenMP support. The ordinary native deterministic tests and other targets do not require enabling those experimental options.

Run the scripts from a Windows checkout of the repository. The scripts resolve the repository root relative to their own location, so the current working directory does not need to be the repository root.

## Running the checks

Run these commands from a Windows command prompt at the repository root. Each `.cmd` wrapper forwards any additional arguments to its PowerShell script.

### Native deterministic reference tests

```bat
tests\run-native-tests.cmd
```

This configures a separate build directory, builds `MicrostructureCoreTests`, and runs the `MicrostructureCore.DeterministicReference` CTest entry.

Optional configuration and build-directory override:

```bat
tests\run-native-tests.cmd -Configuration Release -BuildDirectory build-native-tests
```

### Rendering equivalence tests

```bat
tests\run-rendering-tests.cmd
```

Builds `MicrostructureCoreRenderingTests` and runs `MicrostructureCore.RenderingEquivalence`.

### Native solver performance benchmark

```bat
tests\run-native-benchmarks.cmd
```

Builds and runs `MicrostructureCoreBenchmarks`. The script registers the benchmark with CTest through `MICROSTRUCTURECORE_REGISTER_BENCHMARK_TEST=ON`.

### Rendering performance benchmark

```bat
tests\run-rendering-benchmarks.cmd
```

Builds and runs `MicrostructureCoreRenderingBenchmarks`.

### Native profiling

```bat
tests\run-native-profiling.cmd
```

Captures baseline and instrumented profiler CSV files under the selected build directory. To reverse execution order:

```bat
tests\run-native-profiling.cmd -InstrumentedFirst
```

### Standalone kernel contract tests and benchmark

```bat
tests\run-native-kernel-benchmarks.cmd
```

This checks the kernel contract, runs the Release benchmark executable, and writes:

- `kernel-benchmark-raw.csv`
- `kernel-benchmark-summary.csv`

under the build directory's `kernel-benchmark-output/` folder.

### Phase 2D serial/OpenMP correctness experiment

```bat
tests\run-native-phase-2d-experiment.cmd
```

This is an opt-in experimental correctness build. It requires OpenMP support in the compiler toolchain and checks the serial and experimental parallel deterministic-reference tests.

### Phase 2D serial/OpenMP benchmark

First run the lightweight contract/smoke check:

```bat
tests\run-native-phase-2d-benchmarks.cmd -ContractOnly
```

Then run the full Release performance capture:

```bat
tests\run-native-phase-2d-benchmarks.cmd
```

The full capture writes raw and summary CSV files under the build directory's `phase2d-benchmark-output/` folder. The runner rejects configurations other than Release because these are performance measurements.

### Managed executable test harness

Build the native DLL first, then make it discoverable to the test process. For a CMake build directory called `build_msvc`, the native DLL is emitted under `build_msvc/native_bin`.

From the repository root in PowerShell:

```powershell
$env:PATH = "$(Resolve-Path .\build_msvc\native_bin);$env:PATH"
dotnet run --project .\tests\managed\MicrostructureStudio.ManagedTests.csproj --configuration Release
```

The managed project targets `net11.0` and references the production managed application project. The application project is kept framework-dependent during ordinary build so it can be referenced by the managed test harness. Self-contained and single-file packaging are publish-time choices, not global project settings.

For a self-contained single-file Windows release, pass the packaging options to `dotnet publish`:

```powershell
dotnet publish .\managed\MicrostructureStudio.csproj -c Release -r win-x64 --self-contained true -p:PublishSingleFile=true -p:IncludeNativeLibrariesForSelfExtract=true -p:IncludeAllContentForSelfExtract=true -p:EnableCompressionInSingleFile=true
```

The native DLL on `PATH` is needed for the managed checks that exercise real P/Invoke calls. If only managed checks that do not touch the native DLL are being investigated, remember that the complete harness still invokes the grain-statistics integration checks.

## Build and output behaviour

- The native runners configure independent build directories by default, so they do not need to reuse the application's normal build directory.
- Most test and benchmark CMake executables are marked `EXCLUDE_FROM_ALL`; the runner scripts explicitly request the target they need.
- Build configuration defaults to `Release` in the PowerShell scripts. The kernel and Phase 2D performance runners enforce Release.
- Generated executables, CMake files, raw CSV output, and summary CSV output belong in the selected build directory, not in the source tree.
- The `.cmd` wrappers preserve PowerShell exit codes, so automation can detect a failed configure, build, test, benchmark, or validation step.
- Benchmark CSV validators are part of the measurement workflow. Keep raw observations and derived summaries distinguishable.

## How to choose the right runner

| Goal | Run |
|---|---|
| Check native numerical behaviour against the deterministic reference | `tests\run-native-tests.cmd` |
| Check rendering output equivalence | `tests\run-rendering-tests.cmd` |
| Check managed validation, worker, replay, statistics, and exports | Managed `dotnet run` command above |
| Measure the native solver workload | `tests\run-native-benchmarks.cmd` |
| Measure rendering performance | `tests\run-rendering-benchmarks.cmd` |
| Investigate internal native work and instrumentation overhead | `tests\run-native-profiling.cmd` |
| Check/measure standalone candidate kernels | `tests\run-native-kernel-benchmarks.cmd` |
| Check the experimental parallel path against the serial reference | `tests\run-native-phase-2d-experiment.cmd` |
| Measure serial versus experimental OpenMP growth | Phase 2D benchmark runner above |

## Related documentation

- [Repository overview](../README.md)
- [Scientific model contract](../SCIENTIFIC-MODEL-CONTRACT.md)
- [Managed application layer](../managed/README.md)
- [Native engine](../native/README.md)
- [Detailed roadmap](../roadmap.md)

## Maintenance guidance

When adding a test, benchmark, profiler, validator, or runner:

1. Put it in the directory matching the layer or purpose it verifies.
2. Keep correctness tests separate from performance-only measurements.
3. Keep experimental targets opt-in and document their production boundary.
4. Keep generated build and measurement output outside the source tree.
5. Update this README when files, runner names, CMake options, prerequisites, or output formats change.

This README describes the test and measurement infrastructure currently present in the repository. It does not claim that every runner has been executed on every compiler or machine.


### Run all correctness tests

The central Windows entry point runs the repository's standard correctness suites in one command:

```bat
tests\run-all-tests.cmd
```

The runner configures a dedicated build directory (default: `build-all-tests`), builds the native shared library and the required native test executables, then runs these checks:

- Native deterministic reference tests.
- Rendering equivalence tests.
- Spatial tile-pruning support tests.
- Standalone kernel contract tests.
- Managed application test harness, with the freshly built native DLL directory temporarily added to `PATH`.

The runner prints an individual PASS/FAIL result for each suite and exits with code 1 if one or more suites fail. Configuration or native build failures stop execution because the test executables would not be reliable to run.

You can override the build directory and configuration:

```bat
tests\run-all-tests.cmd -BuildDirectory build-all-tests -Configuration Release
```

The central runner intentionally excludes performance benchmarks, profiling captures, and the opt-in Phase 2D OpenMP experiment. Run those through their dedicated scripts described above. It also does not claim to execute every source file under `tests/`: it executes the registered standard correctness suites listed here. When adding a new correctness suite, add its target/build step and CTest entry to the orchestrator, then update this section.
