# Architecture

Microstructure Studio separates the scientific simulation engine from the desktop UI. The current application targets Windows x64 and consists of a managed Avalonia front end and a native C++17 library.

## Runtime architecture

```text
Avalonia UI (C# / .NET 11)
        |
        | commands and immutable snapshots
        v
SimulationWorker (dedicated owner thread)
        |
        | P/Invoke through the C ABI
        v
MicrostructureCore.dll (C++17)
        |
        +-- stochastic nucleation
        +-- isotropic radial growth
        +-- earliest-arrival pixel ownership
        +-- RGBA framebuffer rendering
        |
        v
Capacity-one latest-frame mailbox
        |
        v
Avalonia UI thread -> WriteableBitmap
```

The UI does not call the active native simulation session directly. A dedicated `SimulationWorker` owns the live native session and serializes stepping, configuration, reset, rendering, snapshot capture, and destruction on its owner thread. The UI receives immutable, generation-tagged snapshots through a capacity-one mailbox. New snapshots replace pending older snapshots, keeping delivery bounded without dropping simulation steps. Stale-session frames are rejected before bitmap application.

Replay runs in an isolated temporary native session, so replay does not mutate the active run.

## Managed layer

`managed/` contains the Avalonia application, UI, worker orchestration, snapshot mailbox, run-record validation/replay, grain statistics, scientific export, and P/Invoke declarations.

The managed project targets .NET 11 and publishes a self-contained, single-file `win-x64` application. The .NET runtime and managed dependencies are bundled into `MicrostructureStudio.exe`.

## Native layer

`native/` builds `MicrostructureCore.dll`, a C++17 library independent of Avalonia and .NET. Its public interface is the C ABI declared in `native/MicrostructureCore.h`. The managed application accesses it through P/Invoke.

The native DLL remains a separate file beside the executable. Native simulation and rendering are serial in the shipped implementation. The experimental row-parallel/OpenMP candidate is not part of the production library and is not enabled by the application.

## Ownership and lifecycle

- The worker owns the active native session and performs native operations on its owner thread.
- The native session is released exactly once by the worker lifecycle.
- The UI consumes snapshots, not pointers into mutable native state.
- Snapshot generation and layout metadata are checked before frame application.
- Reset, parameter changes, resize, export capture, and shutdown are serialized through worker operations.
- Replay uses a separate temporary session.

## Build and deployment

CMake builds the native library with MSVC or MinGW-w64 and invokes the official `dotnet publish` mechanism through the `publish_dotnet` target. Publishing is configured as self-contained and single-file for `win-x64`; CMake then places `MicrostructureCore.dll` beside the executable and removes PDB files from the publish directory.

See the root [README](../README.md) for exact requirements and commands, and [Third-party notices](../THIRD-PARTY-NOTICES.md) for redistribution checks.
