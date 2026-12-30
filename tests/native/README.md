# Native Simulation Tests

This directory contains the native C/C++ test source for the Microstructure Studio simulation engine.

The main purpose of this test area is to verify the behaviour exposed by the native C ABI and, most importantly, to compare the production solver's numerical state against an independent deterministic reference implementation.

The tests are compiled as dedicated test executables. They are not part of the shipped `MicrostructureCore.dll`, and they do not replace the normal application build.

## Files in this directory

| File | Purpose |
|---|---|
| [SimulationTests.cpp](SimulationTests.cpp) | Main native simulation verification suite. Exercises deterministic event injection, pixel ownership, arrival times, coverage, stochastic event generation, reset behaviour, edge cases, and optional profiling/parallel contracts. |
| [CAbiHeaderCompile.c](CAbiHeaderCompile.c) | Compiles the public native header as C11 to check that the exported interface remains valid C, rather than only compiling successfully as C++. |

The deterministic oracle used by `SimulationTests.cpp` lives in [../reference/](../reference/). Its implementation is deliberately separate from the production solver.

## How the tests are built

The test targets are declared in [../../native/CMakeLists.txt](../../native/CMakeLists.txt).

When `BUILD_TESTING=ON`, CMake defines a standalone executable target:

- `MicrostructureCoreTests`

It compiles:

- `native/MicrostructureCore.cpp`, the production implementation.
- `tests/native/SimulationTests.cpp`, the test harness.
- `tests/reference/ReferenceSolver.cpp`, the independent oracle.

The test target is built with `MICROSTRUCTURECORE_TESTING`. This enables test-only deterministic seams and inspection functions used by the tests, such as grain injection and access to pixel owner/arrival state. Those functions are not part of the ordinary public production ABI.

The public native library is built separately as `MicrostructureCore`. The test executable does not modify the shipped DLL or turn test-only functions into production features.

CMake also defines an object target named `MicrostructureCoreCAbiHeaderCheck`, compiling `CAbiHeaderCompile.c` as C. The native deterministic test target depends on this object target, so building `MicrostructureCoreTests` also checks the C-facing header contract.

## SimulationTests.cpp: what is verified

The test harness uses explicit checks and reports failures to standard error. Its final process exit code is non-zero when one or more checks fail.

### 1. Deterministic solver versus independent reference

The suite injects a known set of grain events into the native simulation through the test-only event seam. It then computes the expected state using `reference::solve`.

At each observation step, it compares the native and reference results across the complete pixel domain:

- Pixel owner/grain identity.
- Pixel arrival time.
- Whether an untransformed pixel retains an infinite arrival time.
- Number of transformed pixels.
- Historical transformed-pixel count.
- Coverage.

This is stronger than comparing only final nucleus count or coverage. It checks spatial ownership and arrival state at pixel level at intermediate observation times.

The deterministic cases exercise different grain positions, birth times and velocities, including sub-pixel coordinates, domain edges, narrow growth radii and scanline tangencies.

### 2. Step partition independence and reproducibility

The suite creates simulations with the same dimensions, seed and parameters, but advances them using different time-step partitions.

It compares:

- Nucleus count.
- Accumulated simulation time.
- Coverage.
- Rendered RGBA output.
- Pixel owner map.
- Pixel arrival-time array.

It also resets the simulations with the original seed and repeats the run. This checks that reset restores the random-number stream and pending-event clock sufficiently for the replayed run to match.

### 3. Available-area nucleation intensity

The suite includes a statistical multi-seed check for the available-area nucleation process.

It runs many independent seeded simulations with an initial deterministic grain, then reconstructs the available-pixel-time from the accepted grain history. The observed number of subsequently accepted nuclei is compared with the expected intensity:

`J \times \int A_{available}(t)\,dt`

The test also checks that the scenario exercises meaningful thinning, rather than behaving like an unthinned constant-area process.

This is a statistical acceptance check, not a requirement that each individual random seed produce an exact predetermined nucleus count.

### 4. Growth and ownership edge cases

Dedicated checks cover important numerical and state-transition contracts, including:

- A fully transformed domain must reject later nucleation candidates.
- Simulation time continues to advance after full transformed coverage.
- A later-processed grain must not replace an earlier-arriving grain when its arrival time is slower.
- Conservative row-scan bounds must agree with the exhaustive reference solver for difficult geometric cases.

These tests are intended to catch subtle errors in candidate traversal and ownership updates, where a visually plausible output may still hide an incorrect pixel owner.

### 5. Profiling instrumentation contract

When the same test source is compiled with `MICROSTRUCTURECORE_PROFILE`, additional checks verify profile-counter behaviour.

They exercise an empty workload and a deterministic active-grain workload, checking that counters and timings are consistent with the work performed. Examples include grains visited, rows visited/rejected, candidate pixels, arrival evaluations, ownership comparisons and updates.

The profile-enabled target is separately compiled as `MicrostructureCoreProfileTests`. CMake registers it as `MicrostructureCore.ProfileDeterministicReference`. The ordinary native test runner builds and runs `MicrostructureCoreTests`, not this profile-enabled variant.

Profiling instrumentation is test-only and is not enabled in the shipped shared library.

### 6. Experimental parallel determinism

When built with the opt-in experimental Phase 2D configuration, the same test source includes additional OpenMP checks.

Those checks verify:

- Requested OpenMP team sizes.
- Deterministic reference equivalence under multiple thread counts.
- Exact arrival-time comparisons for the parallel path.
- Fixed-seed stochastic reproducibility between one-thread and multi-thread runs.
- Matching metrics, pixel owners, arrival-time arrays, and rendered RGBA data.

This is compiled into a separate `MicrostructureCoreParallelTests` target by the Phase 2D experiment configuration. It is not enabled by the ordinary native test command and does not change the production library's serial build.

See [../README.md](../README.md) for the dedicated Phase 2D experimental runner and its OpenMP requirements.

## CAbiHeaderCompile.c: public C interface check

The public API in [../../native/MicrostructureCore.h](../../native/MicrostructureCore.h) is intended to be callable from managed code through P/Invoke and is declared with C ABI compatibility.

A C++ compiler accepting this header is not sufficient proof that it is valid C. `CAbiHeaderCompile.c` is therefore compiled as a C source file under the repository's required C11 standard.

This build-time check helps detect accidental introduction of C++-only syntax or declarations into the public C ABI header.

It does not execute the DLL or verify every runtime calling convention. It is a compile-time language-compatibility contract.

## Running the native deterministic tests

From the repository root on Windows, run:

```bat
tests\run-native-tests.cmd
```

The wrapper invokes [../run-native-tests.ps1](../run-native-tests.ps1), which:

1. Configures CMake in `build-native-tests` with `BUILD_TESTING=ON`.
2. Builds the `MicrostructureCoreTests` target for the selected configuration.
3. Runs the CTest test matching `DeterministicReference`.
4. Reports success only when configure, build and CTest all return success.

The default configuration is Release. You can override the build directory or configuration:

```bat
tests\run-native-tests.cmd -Configuration Release -BuildDirectory build-native-tests
```

The wrapper can be launched from the repository root or another current directory because the PowerShell script resolves the repository root relative to its own location.

### Direct CMake equivalent

The relevant steps can also be run manually:

```powershell
cmake -S . -B build-native-tests -DBUILD_TESTING=ON
cmake --build build-native-tests --config Release --target MicrostructureCoreTests
ctest --test-dir build-native-tests -C Release -R DeterministicReference --output-on-failure
```

For a Visual Studio multi-configuration generator, the `--config Release` argument selects the configuration at build and test time.

## Relationship to other test areas

- [Reference solver](../reference/) provides the independent numerical oracle.
- [Managed tests](../managed/) verify the C# worker, validation, replay, statistics and export infrastructure.
- [Rendering tests](../rendering/) focus on rendering equivalence and performance.
- [Spatial tests](../spatial/) cover isolated tile-pruning support invariants.
- [Top-level test guide](../README.md) documents all correctness, benchmark, profiling and experimental test workflows.
- [Native engine guide](../../native/README.md) describes the production C++ implementation and public native interface.

## Maintenance guidance

When changing the native solver or adding native tests:

1. Keep the deterministic reference implementation independent of the production algorithm.
2. Compare full spatial state where the contract requires it, not only aggregate metrics.
3. Add explicit cases for boundary conditions, time partitioning, reset/reproducibility and ownership ordering when those behaviours are affected.
4. Keep test-only exports and instrumentation behind their existing test build definitions.
5. Keep the production shared-library target separate from experimental and test-only executables.
6. Update this README when test coverage, CMake target names, compile definitions, or runner behaviour changes.

This document describes the current source and CMake wiring. It does not claim that these tests have been executed on every toolchain or machine.
