# Tests and Measurement Tools

The `tests/` tree contains automated correctness checks and separate tools for performance measurement. These programs are developer tooling; they are not part of the desktop application's runtime.

Correctness tests establish behaviour and contracts. Benchmarks and profiling tools collect performance evidence. A successful measurement does not replace a correctness check, and a passing correctness suite does not establish a speedup.

## Directory guide

| Directory | Responsibility | Detailed guide |
|---|---|---|
| [managed/](managed/) | Managed application test harness for validation, worker lifecycle, replay, statistics and export. | [Managed tests](managed/README.md) |
| [native/](native/) | Native simulation and public C ABI verification. | [Native tests](native/README.md) |
| [reference/](reference/) | Independent exhaustive solver used as a numerical oracle by native tests. | [Reference solver](reference/README.md) |
| [rendering/](rendering/) | Renderer output-equivalence checks and renderer benchmark. | [Rendering tests](rendering/README.md) |
| [spatial/](spatial/) | Isolated tile-pruning support calculations and summary invariants. | [Spatial support tests](spatial/README.md) |
| [benchmarks/](benchmarks/) | Whole native solver workload benchmark and CSV validation. | [Native solver benchmarks](benchmarks/README.md) |
| [profiling/](profiling/) | Instrumented native workload profiling and baseline comparison. | [Native profiling](profiling/README.md) |
| [kernels/](kernels/) | Standalone arithmetic/ownership kernel contracts and benchmarks. | [Kernel tests and benchmarks](kernels/README.md) |
| [phase2d/](phase2d/) | Experimental serial-versus-OpenMP correctness and performance evaluation. | [Phase 2D experiment](phase2d/README.md) |

Each directory guide owns its detailed file inventory, test cases, workload parameters, validation rules, output schema and dedicated runner instructions. This top-level guide intentionally does not repeat those details.

## Run all standard correctness tests

From the repository root on Windows:

```bat
tests\run-all-tests.cmd
```

The central runner configures the dedicated `build-all-tests` directory by default, builds the required native targets and runs:

1. Native deterministic-reference tests.
2. Rendering-equivalence tests.
3. Spatial tile-pruning support tests.
4. Standalone kernel contract tests.
5. The managed application test harness.

It reports each suite's result and returns a non-zero exit code if a suite fails. Configure or build failures stop the run.

Optional build directory and configuration:

```bat
tests\run-all-tests.cmd -BuildDirectory build-all-tests -Configuration Release
```

The central runner is deliberately limited to standard correctness suites. It does not run performance benchmarks, profiling captures or the opt-in Phase 2D OpenMP experiment.

## Run a focused check or measurement

Use the directory guide for the exact command and options. The available Windows entry points are:

| Purpose | Entry point |
|---|---|
| Native deterministic-reference tests | `tests\run-native-tests.cmd` |
| Rendering-equivalence tests | `tests\run-rendering-tests.cmd` |
| Native solver benchmark | `tests\run-native-benchmarks.cmd` |
| Rendering benchmark | `tests\run-rendering-benchmarks.cmd` |
| Native profiling | `tests\run-native-profiling.cmd` |
| Standalone kernel contracts and benchmark | `tests\run-native-kernel-benchmarks.cmd` |
| Phase 2D experimental correctness | `tests\run-native-phase-2d-experiment.cmd` |
| Phase 2D serial/OpenMP benchmark | `tests\run-native-phase-2d-benchmarks.cmd` |

The managed test harness is invoked with `dotnet run`; its guide documents the native DLL requirement and exact command.

## Prerequisites and output policy

The supplied `.cmd` entry points are Windows-oriented. Depending on the selected suite, the environment requires:

- CMake 3.21 or newer and CTest.
- A supported C/C++ toolchain, such as MSVC or MinGW-w64.
- PowerShell.
- .NET SDK 11 for managed tests.
- Python for CSV validation scripts.
- OpenMP-capable compiler support for the opt-in Phase 2D experiment and benchmark.

Runner-specific requirements are documented in the relevant directory guide. Build trees, executables and measurement output should remain in the selected build directory, not in the source tree. The command wrappers preserve PowerShell exit codes so failures can be detected by automation.

## Related project documentation

- [Project overview and build instructions](../README.md)
- [Scientific model contract](../SCIENTIFIC-MODEL-CONTRACT.md)
- [Managed application architecture](../managed/README.md)
- [Native engine implementation](../native/README.md)
- [Development roadmap](../roadmap.md)

## Maintenance

When adding or changing a test area, update its local guide first. Update this index when a directory, suite purpose or runner changes. Add new standard correctness suites to [`run-all-tests.ps1`](run-all-tests.ps1) and this guide; keep performance-only and experimental workflows separate unless their role changes.


## Optional OpenMP kernel verification

OpenMP support is optional and is not required by the regular application build.
Configure a separate build directory with:

```bat
cmake -S . -B build_openmp -G Ninja -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=ON -DMS_ENABLE_OPENMP_KERNELS=ON
cmake --build build_openmp --config Release --target MicrostructureCoreOpenMPTests MicrostructureCoreOpenMPRenderingTests --parallel
ctest --test-dir build_openmp -C Release --output-on-failure -R "OpenMP"
```

This builds standalone test executables, not an OpenMP-enabled production DLL.
The deterministic-reference suite checks growth and ownership state against the
reference solver, while the rendering suite checks every RGBA byte, including
padded row strides. The registered tests use four OpenMP threads by default.
Repeat with `OMP_NUM_THREADS=1`, `2`, and the target machine's practical
thread count when collecting validation evidence. Use Release builds for
performance measurements.


The Phase 2D Release benchmark measures the current opt-in OpenMP growth and rendering kernels separately. It records paired serial/OpenMP observations for 1, 2, 4, 8 and 16 threads, and validates exact simulation-state and rendered-output equivalence before accepting a measured block. See [Phase 2D experiment guide](phase2d/README.md) for the workload matrix, CSV schema and runner instructions.
