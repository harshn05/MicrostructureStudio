# Native Simulation Engine

This directory contains the computational core of Microstructure Studio: a C++17 simulation engine exposed as a small C-compatible shared-library API.

The native layer is responsible for the actual numerical simulation. It generates stochastic nucleation events, grows grains as expanding isotropic disks, assigns pixel-centre ownership according to earliest arrival time, maintains coverage state, and renders the current microstructure into an RGBA image.

The managed .NET/Avalonia application does not implement these numerical operations. It owns and calls the native engine through the exported C ABI declared in `MicrostructureCore.h`.

> **Core ownership boundary:** `MicrostructureCore.cpp` is the production implementation. `MicrostructureCore.h` is its public C ABI contract. `CMakeLists.txt` defines the production shared library and the opt-in native verification, profiling, and benchmark executables.

## 1. Files in this directory

| File | Role |
|---|---|
| [`MicrostructureCore.cpp`](MicrostructureCore.cpp) | Production simulation implementation: state, stochastic event generation, nucleation acceptance, grain growth, pixel ownership, coverage, rendering, grain-area queries, and exported C ABI functions. |
| [`MicrostructureCore.h`](MicrostructureCore.h) | Public C-compatible header: opaque simulation handle, export/calling-convention macros, production API declarations, and conditional test/profiling declarations. |
| [`CMakeLists.txt`](CMakeLists.txt) | Builds the native shared library and, when testing is enabled, declares dedicated correctness tests, C ABI checks, rendering tests, profiling tools, benchmarks, and explicitly opt-in Phase 2D parallel experiments. |

The files are deliberately few. Most of the numerical behaviour lives in one implementation translation unit, while the header is the stable boundary consumed by managed code and native test programs.

## 2. Native engine architecture

```text
Managed application
    |
    | P/Invoke, C calling convention
    v
MicrostructureCore.h
    |
    | exported C ABI
    v
MicrostructureCore.dll
    |
    +-- Sim
    |    |
    |    +-- domain dimensions and simulation clock
    |    +-- seeded random-number generator and next candidate time
    |    +-- grain records (position, birth time, velocity, display colour)
    |    +-- owner[]       current grain ID for each pixel centre
    |    +-- arrival[]     earliest accepted arrival time for each pixel centre
    |    +-- transformedPixels
    |
    +-- stochastic nucleation
    |
    +-- radial growth and earliest-arrival ownership
    |
    +-- RGBA rendering
    |
    +-- metrics and grain-area query
```

The implementation keeps the simulation state in an internal `Sim` object. External callers receive only an opaque `MS_Simulation` handle, represented in the public header as `void*`. The C ABI hides C++ implementation details, STL containers, and object layout from the managed application.

One native handle represents one simulation session. Its state is mutated by calls such as reset, parameter update, and step. The managed `SimulationWorker` is the owner of the live handle and serializes those calls on its dedicated worker thread.

## 3. Numerical model implemented here

### 3.1 Domain and pixel sampling

The engine stores an integer-width, integer-height rectangular domain. Each pixel is represented by its centre:

$$
\mathbf{x}_{xy}=\left(x+\frac{1}{2},\ y+\frac{1}{2}\right).
$$

Grain positions are continuous coordinates in pixel-coordinate space. Distances are Euclidean, and growth is isotropic. Pixel ownership is decided at pixel centres rather than by testing pixel corners or pixel area overlap.

The per-pixel state is stored in row-major arrays, with the pixel index:

```cpp
pixel = static_cast<std::size_t>(y) * w + x;
```

- `owner[pixel]` is the ID of the grain that currently owns the pixel centre. `-1` means that no grain has reached it.
- `arrival[pixel]` stores the earliest computed arrival time currently associated with that owner. Unreached pixels start at positive infinity.

The grain vector stores the continuous nucleus position, birth time, constant radial velocity, and RGB display colour for each accepted grain.

### 3.2 Stochastic nucleation

The nucleation rate is stored as `rate` and is interpreted in nuclei per pixel² per second. Candidate positions are sampled uniformly over the continuous domain.

The implementation uses a homogeneous upper-bound Poisson candidate stream with rate

$$
\lambda_{\mathrm{candidate}}=J A_{\mathrm{total}},
\qquad A_{\mathrm{total}}=wh.
$$

Candidate inter-arrival times are sampled using an exponential distribution. For each candidate:

1. The candidate birth time is the next event time in the seeded event stream.
2. Continuous x and y coordinates are sampled uniformly over the domain.
3. The containing pixel is obtained by integer conversion of these non-negative coordinates, equivalent to `floor(x_c)` and `floor(y_c)`.
4. Availability is tested at the containing pixel's centre at the candidate birth time.
5. A candidate is accepted only if no existing grain has reached that pixel centre by that time.
6. For an accepted candidate, velocity and display hue are sampled and a grain record is appended.
7. The next candidate event time is generated from the same exponential inter-arrival distribution.

Rejected candidates do not create grains. This thinning process produces the accepted-event intensity based on currently available pixel-centre area, rather than accepting every candidate from the full-domain process.

The random draw order is intentionally documented in the implementation: inter-arrival time, x, y, and, only for an accepted candidate, velocity followed by hue. Changing this order changes the seeded event stream and therefore is a reproducibility-sensitive change.

The event clock is maintained across calls to `step()`. This is important for timestep-partition independence within a compatible build/runtime: splitting a total simulation interval into different step partitions should not itself change the candidate event stream.

### 3.3 Grain growth

Each grain has:

- Continuous birth position \((x_i,y_i)\).
- Birth time \(t_i\).
- Constant positive scalar radial velocity \(v_i\), in pixels per second.

At observation time \(t\), its ideal radius is

$$
R_i(t)=v_i(t-t_i).
$$

Its analytical arrival time at a point \(\mathbf{x}\) is

$$
\tau_i(\mathbf{x})=t_i+\frac{\lVert\mathbf{x}-\mathbf{x}_i\rVert_2}{v_i}.
$$

The implementation re-evaluates each grain's reached disk at the current observation time. It does not rely on incrementally advancing only a thin annulus between time steps. This avoids gaps at annulus boundaries and makes the owner/arrival field a direct function of the event stream and observation time.

For efficiency, the solver first restricts work to a grain's clipped axis-aligned bounding region and then narrows each row to a conservative chord of the disk. The chord bounds include a safety margin. The exact squared-distance test remains authoritative, so conservative bounds may examine extra candidate pixels but must not exclude valid pixels.

For pixels inside the reached disk, the solver computes the analytical arrival time and updates ownership only when the newly computed arrival is strictly earlier than the stored arrival. Exact computed ties therefore keep the previously stored owner. No explicit near-equality tolerance is used.

### 3.4 Coverage and grain ownership

The engine tracks two related but different concepts:

- **Current ownership:** the grain ID currently stored in `owner[]` for each pixel centre. A later-processed grain can replace an existing owner if it has an earlier analytical arrival time.
- **Historical transformed coverage:** `transformedPixels` counts pixel centres that have been assigned at least once. This count is monotonic and does not decrease when ownership changes.

The public `ms_get_coverage` function returns

$$
C_{\mathrm{transformed}}=
\frac{N_{\mathrm{ever\ reached}}}{wh}.
$$

It is not the fraction of the domain currently owned by grains. Current per-grain areas are computed from the present `owner[]` assignments when queried.

Grains are not removed merely because they end up with zero currently owned pixels. The area-query API returns one entry per grain, including zero-area grains.

### 3.5 Rendering

The renderer converts the current owner field into a row-major RGBA buffer supplied by the caller.

- Unreached pixels receive the background colour.
- Grain-boundary pixels receive a dark edge colour.
- Interior pixels receive the stored RGB colour of their current owner grain.
- Alpha is set to 255.

The production path uses the optimized row-pointer renderer. A separate reference renderer remains available only in test-enabled builds for byte-exact equivalence checks. The rendering test target compares the two on identical states; the reference renderer is not the production rendering path.

## 4. Internal state and lifecycle

The internal `Sim` structure owns:

| State | Meaning |
|---|---|
| `w`, `h` | Domain width and height in pixels. |
| `t` | Accumulated simulation time in seconds. |
| `rate` | Nucleation rate in nuclei / pixel² / second. |
| `vmin`, `vmax` | Accepted grain-velocity sampling range in pixels / second. |
| `rng` | Seeded `std::mt19937` random-number generator. |
| `nextEventTime` | Absolute time of the next candidate event. |
| `eventClockInitialized` | Whether the first candidate time has been drawn. |
| `grains` | Accepted grains and their physical/display attributes. |
| `owner` | Current owner ID for every pixel centre. |
| `arrival` | Current earliest arrival time for every pixel centre. |
| `transformedPixels` | Number of pixel centres ever reached at least once. |

### Creation

`ms_create(width, height, seed)` validates the requested dimensions, allocates a `Sim`, initializes the owner array to `-1`, initializes arrival times to infinity, and seeds the random-number generator. It returns an opaque handle or `NULL` on invalid dimensions or construction/allocation failure.

The current public creation limit is 1 through 8192 pixels in each dimension.

### Reset

`ms_reset(handle, seed)` resets simulation time, clears the grain list, resets all owner and arrival entries, clears historical transformed coverage, reseeds the random-number generator, and resets the candidate-event clock. The domain dimensions remain unchanged.

### Parameter updates

`ms_set_parameters(handle, rate, minVelocity, maxVelocity)` applies finite values with native-side range clamping:

- Nucleation rate: 0 through 0.001 nuclei / pixel² / second.
- Minimum velocity: 0.1 through 10000 pixels / second.
- Maximum velocity: clamped so it is at least the current minimum and no greater than 10000 pixels / second.

The managed UI may impose its own narrower input limits. The native API remains responsible for enforcing its own accepted range.

### Time stepping

`ms_step(handle, deltaTime)` ignores non-finite or non-positive increments, caps a single increment at 0.25 seconds, and ignores an increment if accumulated time cannot advance to a finite later value. A valid step processes candidate events up to the new observation time, updates grain growth/ownership, and then commits the new simulation time.

### Destruction

`ms_destroy(handle)` releases the `Sim` object. The managed side wraps the handle in `SimulationSafeHandle`, so disposal reaches the native destroy function through the .NET safe-handle lifecycle.

## 5. Public C ABI

The production API is declared in `MicrostructureCore.h`. The header is intentionally C-compatible and uses `extern "C"` when included from C++.

| Function | Responsibility | Important behaviour |
|---|---|---|
| `ms_create` | Create a simulation. | Returns an opaque handle or `NULL`. |
| `ms_destroy` | Destroy a simulation. | Releases the native state. |
| `ms_reset` | Reset the simulation with a new seed. | Clears grains, owner/arrival arrays, time, coverage, and event clock. |
| `ms_set_parameters` | Set nucleation rate and velocity range. | Finite inputs are clamped to native supported limits. |
| `ms_step` | Advance the simulation. | Ignores invalid increments and caps one call at 0.25 seconds. |
| `ms_render_rgba` | Render current state. | Writes to a caller-provided RGBA buffer with a byte stride. |
| `ms_get_nucleus_count` | Return accepted grain count. | Returns zero for a null handle or contained failure. |
| `ms_get_simulation_time` | Return accumulated time. | Returns seconds. |
| `ms_get_coverage` | Return historical transformed coverage. | Returns a fraction in [0, 1]. |
| `ms_get_grain_area_pixels` | Query current area per grain. | Supports a size-query call followed by a caller-buffer fill. |

### Grain-area query contract

`ms_get_grain_area_pixels` uses a two-call pattern:

1. Call with `destination = NULL` and `capacity = 0` to obtain the required number of grain entries.
2. Allocate a destination array with that many `uint64_t` elements.
3. Call again with the array and its capacity.
4. The function returns the required/written grain count. If the destination is null, capacity is negative, or capacity is too small, it returns the required count without writing a partial result.

The implementation builds a complete temporary area array before copying into caller memory. This avoids exposing a partially written result if an allocation fails or an owner ID is invalid.

### Error and null-handle behaviour

The exported functions are designed not to allow C++ exceptions to escape across the C ABI boundary. Functions with output values return their documented neutral/error value when the handle is null or an exception is contained. Void operations become no-ops on a null handle and contain exceptions.

This C ABI is intentionally conservative. Because several operations are void-returning, a contained native failure is not necessarily reported as a rich error code to the caller. The managed worker treats its own managed exceptions as worker faults, but the native ABI's legacy no-op/error-neutral contract remains as declared.

## 6. Build configuration

The repository root `CMakeLists.txt` selects C11 for C sources and C++17 for C++ sources, enables CTest, and adds this directory with `add_subdirectory(native)`.

The native shared-library target is named `MicrostructureCore` and is emitted without the usual platform library prefix, with the output name `MicrostructureCore`. In the Windows application build, the runtime DLL is named `MicrostructureCore.dll`.

The target uses:

- MSVC: `/W4`, `/permissive-`, and `/EHsc`.
- MinGW and other GCC/Clang-style toolchains: `-Wall`, `-Wextra`, and `-Wpedantic`.
- MinGW additionally requests static linking of GCC and C++ standard-library runtimes.

The target output directories are:

- Runtime/shared library: `<build-dir>/native_bin`.
- Import/static archive: `<build-dir>/native_lib`.

### Build the production native library

From the repository root on Windows:

```bat
cmake -S . -B build_msvc -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build_msvc --config Release --target MicrostructureCore --parallel
```

For a MinGW configuration, use the MinGW toolchain/environment and a separate build directory:

```bat
cmake -S . -B build_mingw -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build_mingw --config Release --target MicrostructureCore --parallel
```

Do not reuse one CMake build directory when switching compiler/toolchain families.

### Production versus verification builds

The shipped `MicrostructureCore` shared-library target does **not** define the test-only or experimental-parallel macros. Test hooks and profiling APIs are conditional and are not part of the production DLL's public surface.

With `BUILD_TESTING=ON`, CMake also declares separate executables for deterministic reference checks, profiling, rendering equivalence, kernel contracts, and other supporting tests. Many of these targets are marked `EXCLUDE_FROM_ALL`, so they must be built explicitly before running their registered CTest entries.

Configure a test-enabled build with:

```bat
cmake -S . -B build_native_tests -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON
```

Build the deterministic native tests explicitly:

```bat
cmake --build build_native_tests --config Release --target MicrostructureCoreTests MicrostructureCoreProfileTests MicrostructureCoreRenderingTests --parallel
```

Then run the registered tests:

```bat
ctest --test-dir build_native_tests -C Release --output-on-failure
```

The full CMake test configuration contains additional targets sourced from the repository's `tests/` tree. Check the root test configuration and target list when selecting a focused test subset; not every test executable is built by a normal application build.

## 7. Verification, profiling, and benchmark targets

The native CMake file deliberately separates shipped code from test and measurement variants.

| Target / option | Purpose | Production status |
|---|---|---|
| `MicrostructureCore` | Shared library used by the application. | **Production engine.** |
| `MicrostructureCoreTests` | Deterministic native simulation tests compared with the trusted reference solver. | Test-only executable. |
| `MicrostructureCoreProfileTests` | Same deterministic reference suite with profiling instrumentation enabled. | Test-only executable. |
| `MicrostructureCoreCAbiHeaderCheck` | Compiles the public header as C11 to check C compatibility. | Build-time verification object target. |
| `MicrostructureCoreBenchmarks` | Explicit native simulation benchmark harness. | Benchmark-only executable. |
| `MicrostructureCoreProfiler` | Instrumented native workload profiler. | Profiling-only executable. |
| `MicrostructureCoreProfilerBaseline` | Matching profiler workload without profiling instrumentation. | Baseline measurement executable. |
| `MicrostructureCoreRenderingTests` | Byte-exact comparison of optimized and reference rendering. | Test-only executable. |
| `MicrostructureCoreRenderingBenchmarks` | Rendering-path benchmark. | Benchmark-only executable. |
| `MicrostructureCoreTilePruningSupportTests` | Isolated tests for conservative spatial/tile-pruning support. | Test-only executable. |
| `MicrostructureCoreKernelBenchmarkTests` | Standalone kernel benchmark contract tests. | Test-only executable; does not compile the production engine. |
| `MicrostructureCoreKernelBenchmarks` | Standalone kernel benchmark harness. | Benchmark-only executable; does not compile the production engine. |
| `MS_ENABLE_PHASE_2D_EXPERIMENT` | Enables a separate experimental row-parallel correctness target. | **Opt-in experiment; not the shipped solver.** |
| `MS_ENABLE_PHASE_2D_BENCHMARK` | Enables isolated serial/OpenMP shared-library variants and comparison harness. | **Opt-in benchmark; not the shipped solver.** |

The benchmark and profiling targets are not part of the normal production build. Keep their results distinct from production application measurements, and record build type, compiler, source revision, workload, dimensions, parameters, seed, timestep schedule, and measurement method.

### Profiling instrumentation

When `MICROSTRUCTURECORE_PROFILE` is defined for a dedicated executable, the engine accumulates counters and nanosecond timings for areas such as:

- Nucleation and growth time.
- Grain setup and growth traversal.
- Bounding-box and row/chord candidate traversal.
- Annulus/disk pixels and arrival-time evaluations.
- Ownership comparisons and updates.
- Renderer pixels and edge pixels.

The profiling structure is conditionally declared in the header. These hooks are not enabled for the production shared-library target.

### Test-only API

When `MICROSTRUCTURECORE_TESTING` is defined, additional functions expose deterministic test seams and state inspection, including adding a grain with known parameters, reading grain data, inspecting pixel ownership and arrival times, copying complete owner/arrival arrays, reading transformed-pixel counts, and invoking the reference renderer.

These symbols are deliberately compiled only into opt-in test/benchmark targets. They are not part of the shipped shared library's production API.

## 8. Experimental Phase 2D parallel path

The source contains a compile-time guarded OpenMP row-parallel growth path under `MICROSTRUCTURECORE_EXPERIMENTAL_PARALLEL`. Its intended decomposition is by pixel row for a grain: each parallel row iteration writes a disjoint row of the owner and arrival arrays, while grains themselves remain processed serially. A reduction combines local transformed-pixel increments.

CMake keeps this separate from the production library:

- The shipped `MicrostructureCore` target does not define `MICROSTRUCTURECORE_EXPERIMENTAL_PARALLEL` and does not link OpenMP.
- `MS_ENABLE_PHASE_2D_EXPERIMENT` is OFF by default and requires `BUILD_TESTING=ON` plus a usable OpenMP C++ toolchain.
- `MS_ENABLE_PHASE_2D_BENCHMARK` is also OFF by default and builds isolated serial and parallel library variants for controlled comparison.

This is an experimental verification/benchmark path, not a claim that the production solver is parallel. The production solver remains serial unless a separately reviewed integration changes the target configuration and is supported by correctness, race-safety, memory, and performance evidence.

## 9. Engineering invariants to preserve

Changes to the native core can alter scientific results even when the UI still looks correct. The following are important compatibility and correctness constraints:

1. **Pixel-centre sampling:** nucleation availability and grain ownership use pixel centres.
2. **Containing-pixel mapping:** a continuously sampled candidate position is mapped to its containing pixel before checking that pixel centre's availability.
3. **Seeded event stream:** preserve the event-time state and random-number draw order unless a deliberate reproducibility change is reviewed.
4. **Earliest-arrival ownership:** a pixel owner changes only when a newly computed arrival is strictly earlier than its stored arrival.
5. **Exact tie behaviour:** computed ties retain the previous owner; no implicit tolerance is applied.
6. **Historical coverage:** transformed coverage counts pixels reached at least once and is monotonic. It is not current owned-domain fraction.
7. **Zero-area grains:** accepted grains remain in the grain list and area output even when their current owned area is zero.
8. **Time-step handling:** invalid increments are ignored and one native call advances by at most 0.25 seconds.
9. **Conservative spatial bounds:** bounding-box and chord pruning may add candidate work but must not omit pixels that pass the exact disk-distance test.
10. **C ABI containment:** do not allow C++ exceptions to escape through exported C functions.
11. **Caller-owned output memory:** rendering and grain-area queries write only into buffers supplied with their documented capacities/strides.
12. **Production/experiment separation:** test hooks, profiling instrumentation, and experimental OpenMP code must remain outside the normal production target unless explicitly integrated and reviewed.

For the full scientific meaning of the shipped solver, see the [Scientific Model Contract](../docs/scientific-model-contract.md). For the managed/native thread and session ownership boundaries, see [Managed Application Layer](../managed/README.md) and [Architecture](../docs/architecture.md).

## 10. Related documentation

- [Repository overview](../README.md)
- [Managed application layer](../managed/README.md)
- [Architecture](../docs/architecture.md)
- [Mathematical model](../docs/mathematical-model.md)
- [Scientific model contract](../docs/scientific-model-contract.md)
- [Native tests](../tests/native/)
- [Reference solver](../tests/reference/)

## Maintainer note

Treat this directory as the numerical core, not merely a low-level implementation detail. A change to event generation, pixel sampling, arrival calculations, strict ownership comparison, coverage accounting, or rendering can affect reproducibility or scientific interpretation. Update the scientific contract and relevant deterministic/reference tests when such semantics change. Keep this README synchronized with the actual production and test target configuration.
