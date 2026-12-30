# Microstructure Studio

**A real-time 2D nucleation and grain-growth demonstrator built with Avalonia UI and a native C++ engine.**

Microstructure Studio couples a cross-platform-style .NET desktop UI with a standalone C++17 simulation library. The current application targets Windows x64 and demonstrates continuous nucleation, isotropic grain growth, impingement and live visualization.

> **Project status:** early-stage research / educational prototype. The model and numerical implementation are intentionally compact. See [model limitations](docs/mathematical-model.md).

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
- Self-contained .NET publishing for Windows x64.
- Static compiler runtime linking options for native Windows deployment.

**OpenMP is not implemented in this version.** The simulation and renderer currently run serially in the native engine. The managed worker provides background execution; it does not imply native parallelism.

## Screenshot

![Microstructure Studio Screenshot](docs/screenshot.png)


## Architecture

```text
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
```

- `managed/` — Avalonia desktop application, worker orchestration and P/Invoke declarations.
- `native/` — independent C++ simulation engine.
- `docs/` — architecture and mathematical model.
- `scripts/` — build and run helpers for both compiler toolchains.

The worker exclusively owns each live native simulation session. Native calls and destruction are serialized on its owner thread. The UI consumes bounded, generation-tagged snapshots rather than accessing the live native session directly. Replay uses an isolated temporary native session.

The native library does not depend on Avalonia or .NET. This separation is intentional so the engine can later be reused by other front ends.

## Mathematical model

The nucleation rate $J$ is defined per unit of currently available area and time. In this 2D pixel model, the instantaneous intensity is $J A_{\\mathrm{available}}(t)$, where available area counts pixel centres not yet reached by any grain:

$
N_{\\mathrm{new}} \\sim
\\mathrm{Poisson}\\!\\left(J A_{\\mathrm{available}}(t)\\Delta t\\right)
$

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

The engine samples the continuous model at pixel centres and updates the newly swept annulus of each grain. See [docs/mathematical-model.md](docs/mathematical-model.md) for assumptions and limitations.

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

Open the appropriate WinDev terminal with the compiler, CMake, Ninja and `dotnet` available on `PATH`. Run commands from the repository root.

### MSVC

```bat
scripts\\build-msvc.bat
```

This configures `build_msvc/`, builds `MicrostructureCore.dll` with the static MSVC runtime (`/MT` for Release), publishes the managed application as self-contained `win-x64`, and copies the native DLL beside the executable.

Run:

```bat
scripts\\run-msvc.bat
```

### MinGW-w64

```bat
scripts\\build-mingw.bat
```

This configures `build_mingw/`, builds the native DLL with static GCC / C++ runtime link options, publishes the managed application as self-contained `win-x64`, and copies the native DLL beside the executable.

Run:

```bat
scripts\\run-mingw.bat
```

### Direct CMake commands

MSVC:

```bat
cmake -S . -B build_msvc -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build_msvc --config Release --target publish_dotnet
```

MinGW:

```bat
cmake -S . -B build_mingw -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build_mingw --config Release --target publish_dotnet
```

The publish directory is:

```text
build_<toolchain>/dotnet_publish/
```

It contains `MicrostructureStudio.exe`, managed dependencies, the self-contained .NET runtime, and `MicrostructureCore.dll`.

Self-contained publishing is enforced by the managed project and the CMake publish target. There is no framework-dependent publishing switch for this Windows x64 application.

## Simulation defaults

| Parameter | Default |
|---|---:|
| Domain | 800 × 600 pixels |
| Nucleation rate | 0.000012 nuclei / pixel² / second |
| Minimum growth velocity | 35 pixels / second |
| Maximum growth velocity | 65 pixels / second |
| UI timer interval | approximately 33 ms |

These are demonstration values, not calibrated material parameters.

## Deployment notes

- The application is published for `win-x64`.
- Self-contained publishing bundles the .NET runtime; it does not bundle Windows itself.
- The MSVC native DLL uses the static MSVC runtime in Release configuration.
- MinGW builds request static GCC and C++ runtimes. Verify actual dependencies for the chosen MinGW distribution with `objdump -p MicrostructureCore.dll`.
- Windows system DLLs and API-set dependencies remain operating-system dependencies.
- Before redistributing binaries, review [THIRD-PARTY-NOTICES.md](THIRD-PARTY-NOTICES.md) and include the full applicable third-party licence texts and runtime notices.

## Repository hygiene

Build directories, `bin/`, `obj/`, PDB files, publish output and archives are excluded by `.gitignore`. Do not commit local WinDev paths, compiler installations, NuGet caches or generated binaries.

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
