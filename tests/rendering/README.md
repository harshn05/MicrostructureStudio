# Rendering Tests and Benchmarks

This directory contains the native rendering verification and performance comparison harnesses for the microstructure engine.

It has two distinct responsibilities:

- **Rendering equivalence**: compare the production RGBA renderer byte-for-byte against the retained reference renderer on identical simulation states.

- **Rendering benchmark**: measure the reference and candidate renderers on the same states, refusing to report timing results if their output differs.

Both executables are opt-in test targets. They compile the native engine with test-only rendering access; the ordinary production shared library does not include the reference-renderer test hook.

## Files

| File | Responsibility |
|---|---|
| [RenderingEquivalenceTests.cpp](RenderingEquivalenceTests.cpp) | Runs representative simulation cases and compares every output byte from the reference and candidate renderers. |
| [RenderingBenchmarks.cpp](RenderingBenchmarks.cpp) | Benchmarks reference and candidate renderers across domain sizes and injected-grain counts after confirming byte equality. |
| [../run-rendering-tests.ps1](../run-rendering-tests.ps1) | Configures and builds the equivalence test, then runs its CTest entry. |
| [../run-rendering-tests.cmd](../run-rendering-tests.cmd) | CMD entry point for the equivalence test runner. |
| [../run-rendering-benchmarks.ps1](../run-rendering-benchmarks.ps1) | Configures and builds the rendering benchmark, then executes it. |
| [../run-rendering-benchmarks.cmd](../run-rendering-benchmarks.cmd) | CMD entry point for the benchmark runner. |
| [../../native/MicrostructureCore.cpp](../../native/MicrostructureCore.cpp) | Contains the reference and optimized rendering implementations. |
| [../../native/MicrostructureCore.h](../../native/MicrostructureCore.h) | Declares the test-only reference renderer hook under `MICROSTRUCTURECORE_TESTING`. |

CMake target definitions are in [../../native/CMakeLists.txt](../../native/CMakeLists.txt).

## Renderer implementations

The public rendering entry point is `ms_render_rgba`. In the current native implementation it calls `render_optimized`.

The comparison path calls `ms_test_render_reference`, which invokes the retained `render_reference` implementation. The reference renderer uses direct row-major owner indexing, while the optimized renderer uses row pointers and precomputed current/previous/next row pointers.

Both paths produce an RGBA image from the same simulation owner map. The renderer distinguishes untransformed pixels, grain interior pixels and grain boundary pixels, and writes an alpha value for each output pixel.

The reference implementation remains available as a correctness oracle and benchmark baseline. It is not the production rendering entry point.

## Rendering equivalence tests

`RenderingEquivalenceTests.cpp` creates a simulation, injects deterministic grains, advances the simulation, and renders the same state through both paths:

1. `ms_test_render_reference` produces the reference image.

2. `ms_render_rgba` produces the candidate image.

3. The test compares the complete destination buffers byte-by-byte.

4. Any mismatch increments the failure count and causes a non-zero process exit.

The test cases cover:

- Empty simulation.

- A single grain.

- Overlapping grains with unequal velocities.

- Domain corners.

- Non-square dimensions and padded row stride.

The test deliberately uses a stride of `width * 4 + 13` bytes. It compares the full allocated buffers, which also checks that row padding remains untouched and both implementations agree on the complete output layout.

The test uses a deterministic seed and fixed event injection. It is not a stochastic renderer test: rendering is checked for already-established simulation states.

## Rendering benchmark

`RenderingBenchmarks.cpp` compares the two renderer implementations on a common simulation state for nine workloads:

| Domain | Injected grain counts |
|---|---|
| 256 × 256 | 16, 64, 256 |
| 512 × 512 | 16, 64, 256 |
| 1024 × 1024 | 16, 64, 256 |

Each workload uses seed `12345`, disables stochastic nucleation, injects grains on a deterministic grid, and advances the simulation through four steps of `0.25`.

Before collecting timing observations, the benchmark performs five warm-up renders for each implementation and checks that the reference and candidate buffers are identical. If they differ, the benchmark throws and refuses to time a non-equivalent candidate.

Timing methodology:

- Five warm-up calls per renderer before measurement.

- Nine measured runs.

- Forty render iterations inside each measured run.

- Alternating measurement order between reference-first and candidate-first runs.

- `std::chrono::steady_clock` for elapsed-time measurement.

- Per-render average for each measured run.

The benchmark reports median, minimum and maximum render time for each implementation. It also reports candidate improvement relative to the reference median:

```text
(reference median - candidate median) / reference median * 100
```

A positive percentage means the candidate renderer is faster than the reference renderer for that workload. A negative percentage means it is slower.

This is a focused renderer microbenchmark. It does not measure UI presentation, texture upload, Avalonia composition, end-to-end frame latency or the complete simulation step.

## Running equivalence tests

From the repository root, use the CMD entry point:

```bat
tests\run-rendering-tests.cmd
```

The PowerShell runner defaults to build directory `build-rendering-tests` and configuration `Release`. It:

1. Configures CMake with `BUILD_TESTING=ON`.

2. Builds `MicrostructureCoreRenderingTests`.

3. Runs CTest test `MicrostructureCore.RenderingEquivalence` with failure output and verbose logging.

To override the build directory or configuration, call the PowerShell runner directly:

```powershell
tests\run-rendering-tests.ps1 -BuildDirectory build-rendering-tests -Configuration Release
```

A successful run prints `Rendering equivalence tests passed.` and exits with code zero. A failed assertion, configure error, build error or CTest failure causes a non-zero exit.

## Running rendering benchmarks

Use the CMD entry point:

```bat
tests\run-rendering-benchmarks.cmd
```

The PowerShell runner defaults to `build-rendering-benchmarks` and `Release`. It:

1. Configures CMake with `BUILD_TESTING=ON`.

2. Builds `MicrostructureCoreRenderingBenchmarks`.

3. Locates the executable in the configuration-specific or non-configuration-specific native output directory.

4. Runs the benchmark executable and propagates any failure.

To override the build directory or configuration:

```powershell
tests\run-rendering-benchmarks.ps1 -BuildDirectory build-rendering-benchmarks -Configuration Release
```

The benchmark writes its tabular results to standard output. The current runner does not write a CSV file.

## CMake integration and production boundary

When `BUILD_TESTING=ON`, CMake defines two separate targets:

- `MicrostructureCoreRenderingTests`, registered with CTest as `MicrostructureCore.RenderingEquivalence`.

- `MicrostructureCoreRenderingBenchmarks`, built explicitly by the benchmark runner and not registered as a normal CTest performance test.

Both compile `MicrostructureCore.cpp` with `MICROSTRUCTURECORE_TESTING` so the test-only reference renderer hook is available.

The shipped `MicrostructureCore` shared-library target is declared separately and does not define `MICROSTRUCTURECORE_TESTING`. The reference-renderer test hook is therefore not part of the ordinary production library's exported test surface.

## Interpreting results

- Treat byte-for-byte equivalence as a prerequisite for interpreting candidate timing results.

- Compare results on the same machine, build configuration, compiler and system load.

- Use median alongside minimum and maximum; the minimum alone is not a reliable performance claim.

- The measurement order alternates to reduce a simple systematic first/second bias, but it cannot remove thermal, scheduling or frequency effects.

- A renderer-level speedup does not directly imply the same speedup for complete application frame time.

- Re-run measurements when comparing small differences and preserve the source revision and environment with archived results.

## Maintenance guidance

When changing rendering code or these tests:

1. Keep the reference and optimized paths callable on the same immutable simulation state.

2. Preserve complete-buffer byte comparisons, including row padding in the equivalence test.

3. Keep benchmark timing behind the output-equivalence check.

4. Update benchmark workload dimensions, warm-up/measurement counts and this README together.

5. Keep test-only reference access out of the shipped production target.

6. Document any change to output format, stride contract or comparison semantics.

This README describes the current rendering tests and benchmark implementation. It does not claim that the tests or benchmark have been executed as part of this documentation change.
