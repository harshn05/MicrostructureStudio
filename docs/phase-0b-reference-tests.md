# Phase 0B: Reference Solver and Deterministic Tests

**Branch:** `phase-0b/reference-solver-tests`  
**Base commit:** `285c9518cd2f9ecda0b8d00bd0478770c8a4dfe1`

## What is implemented

- An exhaustive analytical reference solver that evaluates every event at every pixel centre.
- A test-only deterministic event injection seam compiled into the standalone test executable.
- Comparisons against the actual production annulus-growth implementation for pixel owners, arrival times, and transformed-pixel counts.
- CTest registration through the native CMake project.
- A Windows CMD entry point that invokes the PowerShell test runner.

The test-only symbols are guarded by `MICROSTRUCTURECORE_TESTING`. They are not compiled into the shipped `MicrostructureCore` shared library and do not extend the public runtime ABI.

## Test cases

The deterministic suite currently covers:

- no events;
- one nucleus;
- an event born inside a timestep interval;
- an event born after the observation horizon;
- overlapping grains with unequal velocities;
- nuclei at domain edges and corners;
- exact arrival-time ties, preserving the first processed event.

The production timestep cap of 0.25 is respected by the test driver. Both the production implementation and reference solver receive the same ordered event list and observation horizon.

## Run on Windows

From the repository root:

```bat
tests\run-native-tests.cmd
```

The runner configures CMake with `BUILD_TESTING=ON`, builds `MicrostructureCoreTests`, and invokes CTest with failure output enabled.

Equivalent manual commands:

```powershell
cmake -S . -B build-native-tests -DBUILD_TESTING=ON
cmake --build build-native-tests --config Release --target MicrostructureCoreTests
ctest --test-dir build-native-tests -C Release --output-on-failure
```

The root CMake project currently requires the .NET SDK during configuration, as it did before this phase.

## Scope and limitations

This phase does not change the stochastic nucleation process, growth law, public C ABI, UI, or production rendering path. It does not add a timestep-independent random event generator. Tests use injected events specifically to isolate deterministic geometry and ownership correctness from random-number distribution behaviour.

The test suite has been committed to the branch but must still be built and run on the project's supported local toolchains before merge. No successful local or CI test run is claimed by this document.
