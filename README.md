# Microstructure Studio

**A real-time 2D nucleation and grain-growth demonstrator built with Avalonia UI and a native C++ engine.**

Microstructure Studio couples a cross-platform-style .NET desktop UI with a standalone C++17 simulation library. The current application targets Windows x64 and demonstrates continuous nucleation, isotropic grain growth, impingement and live visualization.

> **Project status:** early-stage research / educational prototype. The model and numerical implementation are intentionally compact. See [model limitations](SCIENTIFIC-MODEL-CONTRACT.md).

## Features

- Continuous stochastic nucleation using a Poisson process.
- Isotropic circular growth with a configurable random velocity interval.
- Kinetic Voronoi-like grain ownership based on earliest arrival time.
- Per-grain colour assignment and pixel-level boundary rendering.
- Live simulation controls, time, grain count and area coverage.
- Background simulation through a dedicated worker that owns the active native session.
- Bounded latest-frame delivery to the UI, with stale-session frame rejection.
- Serialized reset, parameter changes, resize and shutdown lifecycle operations.
- Consistent run-record and scientific export snapshots, with worker fault recovery.
- Native C++ engine exposed through a small C ABI and consumed through C# P/Invoke.
- CMake build support for MSVC and MinGW-w64.
- Self-contained, single-file .NET publishing for Windows x64.
- Release output excludes PDB debugging-symbol files.
- Static compiler runtime linking options for native Windows deployment.

**OpenMP is not implemented in this version.** The simulation and renderer currently run serially in the native engine. The managed worker provides background execution; it does not imply native parallelism.

## Screenshot

![Microstructure Studio Screenshot](assets/screenshot.png)

## Documentation

Start with the [Scientific Model Contract](SCIENTIFIC-MODEL-CONTRACT.md), then read the component guides in [managed/](managed/README.md) and [native/](native/README.md). The [scripts guide](scripts/README.md) documents build, run and licence-audit helpers, while the [tests guide](tests/README.md) explains correctness suites, benchmarks, profiling and validation.

## Architecture

~~~text
Avalonia UI / C# / .NET 11
        |
        | commands / immutable snapshots
        v
SimulationWorker (dedicated owner thread)
        |
        | P/Invoke (C ABI)
        v
MicrostructureCore.dll / C++17
        |
        +-- Poisson nucleation
        +-- isotropic radial growth
        +-- earliest-arrival pixel ownership
        +-- RGBA framebuffer rendering
        |
        v
Worker snapshot -> capacity-one latest-frame mailbox
        |
        v
Avalonia WriteableBitmap
~~~

- **managed/** — Avalonia desktop application, worker orchestration and P/Invoke declarations.
- **native/** — independent C++ simulation engine.
- **scripts/** — build, publish, run and licence-audit helpers. See [scripts/README.md](scripts/README.md).
- **cmake/** — CMake helper scripts used by the build and publish targets.

The worker exclusively owns each live native simulation session. Native calls and destruction are serialized on its owner thread. The UI consumes bounded, generation-tagged snapshots rather than accessing the live native session directly. Replay uses an isolated temporary native session.

The native library does not depend on Avalonia or .NET. This separation is intentional so the engine can later be reused by other front ends.

## Mathematical model

The nucleation rate $J$ is defined per unit of currently available area and time. In this 2D pixel model, the instantaneous intensity is $J A_{\\mathrm{available}}(t)$, where available area counts pixel centres not yet reached by any grain:

$$
N_{\\mathrm{new}} \\sim
\\mathrm{Poisson}\\!\\left(J A_{\\mathrm{available}}(t)\\Delta t\\right)
$$

The native engine uses candidate-event thinning to realize this state-dependent intensity. Candidate positions are sampled uniformly over the domain and accepted only when their pixel centre is still available at the candidate birth time. Thus, fully transformed regions cannot nucleate new grains.

A nucleus $i$, born at position $(x_i,y_i)$ at time $t_i$, grows at constant radial velocity $v_i$:

$$
R_i(t) = v_i(t-t_i)
$$

The arrival time at a point $(x,y)$ is:

$$
\\tau_i(x,y) = t_i + \\frac{\\sqrt{(x-x_i)^2+(y-y_i)^2}}{v_i}
$$

The grain with the earliest arrival time owns that point:

$$
G(x,y) = \\underset{i}{\\mathrm{arg\\,min}} \\; \\tau_i(x,y)
$$

The engine samples the continuous model at pixel centres and updates the newly swept annulus of each grain. See [SCIENTIFIC-MODEL-CONTRACT.md](SCIENTIFIC-MODEL-CONTRACT.md) for assumptions and limitations.

## Requirements

- Windows 10/11 x64
- CMake 3.21 or newer
- Ninja
- One C++17 compiler:
  - MSVC x64 (Visual Studio Build Tools / WinDev MSVC environment), or
  - MinGW-w64 GCC
- .NET 11 SDK
- Internet access for the first NuGet restore, unless dependencies are already available in the configured NuGet cache

The managed project currently references Avalonia 12.2.0.

## Build

Open the appropriate WinDev terminal with the compiler, CMake, Ninja and dotnet available on PATH. Run commands from the repository root.

Both build scripts configure a Release build, compile the native engine, publish the managed application for win-x64, copy MicrostructureCore.dll beside the executable and remove PDB files from the publish directory.

### MSVC

Build:

~~~bat
scripts\build-msvc.bat
~~~

Run:

~~~bat
scripts\run-msvc.bat
~~~

The MSVC build uses the static MSVC runtime for the native Release build. Its publish output is:

~~~text
build_msvc/dotnet_publish/
~~~

### MinGW-w64

Build:

~~~bat
scripts\build-mingw.bat
~~~

Run:

~~~bat
scripts\run-mingw.bat
~~~

The MinGW build requests static GCC and C++ runtime linking for the native DLL. Its publish output is:

~~~text
build_mingw/dotnet_publish/
~~~

### Direct CMake commands

If you prefer to invoke CMake directly, use the matching build directory.

MSVC:

~~~bat
cmake -S . -B build_msvc -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build_msvc --config Release --target publish_dotnet --parallel
~~~

MinGW-w64:

~~~bat
cmake -S . -B build_mingw -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build_mingw --config Release --target publish_dotnet --parallel
~~~

To rebuild after changing source files, run the corresponding cmake --build command again. CMake will rebuild the native target as needed and run the .NET publish step.

### Publish output

The publish directory is intentionally minimal:

~~~text
dotnet_publish/
|-- MicrostructureStudio.exe
+-- MicrostructureCore.dll
~~~

- **MicrostructureStudio.exe** is the self-contained, single-file managed application. The .NET runtime and managed dependencies are bundled into the executable. Required bundled native/content components may be extracted to a temporary location at runtime.
- **MicrostructureCore.dll** is the native C++ simulation engine loaded by the application through P/Invoke. It remains beside the executable.
- PDB debugging-symbol files are removed automatically after publishing. They are not required to run the application.

The build uses the official `dotnet publish` mechanism through the CMake `publish_dotnet` target. The managed project remains framework-dependent during ordinary builds so it can be referenced by the managed test harness. The CMake publish target supplies the self-contained and single-file options at publish time. The central correctness-test runner is `tests\\run-all-tests.cmd`; see [tests/README.md](tests/README.md) for the suites it runs and for separate benchmark and profiling commands.

## Simulation defaults

| Parameter | Default |
|---|---:|
| Domain | 2400 × 1400 pixels |
| Nucleation rate | 0.00012 nuclei / pixel² / second |
| Minimum growth velocity | 30 pixels / second |
| Maximum growth velocity | 60 pixels / second |
| UI responsiveness heartbeat | 100 ms |

The values above match the defaults initialized by the managed UI. The simulation worker uses a 33 ms command-wait timeout while running; this is not the UI timer interval. These are demonstration values, not calibrated material parameters.

## Deployment notes

- The application is published for win-x64.
- Self-contained publishing bundles the .NET runtime; it does not bundle Windows itself.
- Single-file publishing combines the managed application and its managed dependencies into MicrostructureStudio.exe. Some bundled native/content files may be extracted at runtime.
- MicrostructureCore.dll is a separate native library and must remain in the same directory as the executable.
- PDB files are intentionally excluded from the publish output. Keep local build symbols if source-level debugging is needed.
- The MSVC native DLL uses the static MSVC runtime in Release configuration.
- MinGW builds request static GCC and C++ runtimes. Verify actual dependencies for the chosen MinGW distribution with objdump -p MicrostructureCore.dll.
- Windows system DLLs and API-set dependencies remain operating-system dependencies.
- Before redistributing binaries, review [THIRD-PARTY-NOTICES.md](THIRD-PARTY-NOTICES.md) and include the full applicable third-party licence texts and runtime notices.

## Tests

Run the standard correctness suites from the repository root on Windows:

~~~bat
tests\\run-all-tests.cmd
~~~

This runs the native deterministic-reference, rendering-equivalence, spatial-support and standalone-kernel contract suites, followed by the managed test harness. It does not run performance benchmarks, profiling captures or the opt-in Phase 2D OpenMP experiment. See [tests/README.md](tests/README.md) for individual runners, prerequisites and details.

## Repository hygiene

Build directories, bin/, obj/, PDB files, publish output and archives are excluded by .gitignore. Do not commit local paths, compiler installations, NuGet caches or generated binaries.

## Roadmap

- [x] Background simulation, worker-owned native-session lifecycle and bounded frame delivery.
- [x] Grain statistics, histograms and scientific data export.
- [x] Consistent export snapshots and worker fault recovery.
- [ ] Responsiveness and throughput measurements (Phase 2B-2 P5).
- [ ] Exact spatial acceleration for larger domains (Phase 2C).
- [ ] Deterministic parallel execution (Phase 2D; OpenMP or another portable approach to be evaluated).
- [ ] Alternative selectable growth physics, including anisotropic models (Phase 3A).
- [ ] 3D engine and visualization feasibility (Phase 3B).

See the [detailed roadmap](roadmap.md) for completed milestones, acceptance criteria and planned work.

## License

The original Microstructure Studio source code is distributed under the MIT License. See [LICENSE](LICENSE).

Third-party dependencies remain under their respective licences. See [THIRD-PARTY-NOTICES.md](THIRD-PARTY-NOTICES.md).
