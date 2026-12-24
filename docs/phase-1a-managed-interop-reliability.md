# Phase 1A: Managed/Native Interop Reliability

**Status:** Implementation proposal on `phase-1a/managed-interop-reliability`  
**Base:** `272cb3d2a36f594e3d3814f94c98f174b79a351f`

## Scope

This phase hardens ownership of the native simulation handle in the Avalonia application. It does not change the native simulation model, C ABI signatures, rendering algorithm, or UI layout.

## Changes

- Replace the raw `IntPtr` owner in `MainWindow` with `SimulationSafeHandle`.
- Route every simulation operation through P/Invoke declarations that accept the SafeHandle, allowing the runtime to keep the native handle alive for the duration of each call.
- Keep the raw pointer only at the native create/destroy boundary.
- Allocate a replacement native simulation and bitmap before disposing the current pair. If bitmap creation fails, dispose the newly created native handle and retain the current simulation.
- Dispose the owned native handle and bitmap on window close.
- Use `Stopwatch.GetTimestamp()` and `Stopwatch.GetElapsedTime()` for elapsed simulation time instead of wall-clock UTC time.

## Ownership invariants

1. A non-zero native handle has exactly one managed SafeHandle owner.
2. A SafeHandle owns the native handle from successful construction until its one release.
3. The old simulation remains valid until both resources for its replacement have been created.
4. A failed replacement does not destroy the currently active simulation.
5. Each P/Invoke call receives the SafeHandle, not a copied raw pointer.
6. The bitmap and native simulation are disposed when the window closes.

## Verification

Run the managed build and the existing native suites on Windows:

```powershell
dotnet build managed/MicrostructureStudio.csproj -c Release
tests/run-native-tests.cmd
tests/run-rendering-tests.cmd
```

Then perform the following application smoke checks:

- Launch the application and confirm the initial viewport renders.
- Start, pause, resume, and reset a simulation.
- Apply a new valid resolution several times.
- Enter a resolution that causes native allocation failure if the machine permits a controlled reproduction; confirm the current viewport remains intact.
- Close the application while paused and while running; confirm clean exit.
- Repeat resolution changes and close/reopen cycles while observing process memory for unbounded growth.

The managed build and interactive smoke checks must be run on the target Windows environment. No such local execution is claimed by this document.

## Explicitly deferred

- Moving simulation stepping off the UI thread.
- Introducing asynchronous rendering or cancellation.
- Changing native API error reporting.
- Persisting simulation seeds or exposing seed controls.
- Adding a general managed test framework solely for this lifecycle change.
