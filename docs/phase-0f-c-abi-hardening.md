# Phase 0F: Native C ABI hardening

## Scope

This phase hardens the existing C-facing boundary without changing the
simulation model, numerical algorithm, rendering output, or public function
signatures/semantics.

## Changes

- The public header uses C99/C11 fixed-width integer types from
  `<stdint.h>`, avoiding C++-only `std::uint*_t` declarations.
- CMake enables C11 alongside C++17 and compiles a dedicated translation
  unit that includes the public header as C.
- `ms_reset` and `ms_step` catch all C++ exceptions so none can unwind
  through the C ABI into the managed host. Their existing void signatures
  mean failures remain non-reporting; a status-returning API is a future
  ABI design decision.
- `ms_get_nucleus_count` saturates at `INT_MAX` rather than performing an
  implementation-defined narrowing conversion.
- Native tests cover null handles, invalid dimensions, invalid time steps,
  undersized render strides, row-padding preservation, and reset behaviour.

## Error and neutral-value contract

| Function | Null/invalid behaviour |
|---|---|
| `ms_create` | Returns `NULL` for invalid dimensions or construction failure |
| `ms_destroy`, `ms_reset`, `ms_set_parameters`, `ms_step` | No-op for a null handle |
| `ms_render_rgba` | No-op for a null handle, null destination, or stride smaller than width × 4 |
| `ms_get_nucleus_count` | Returns 0 for a null handle; saturates at `INT_MAX` |
| `ms_get_simulation_time`, `ms_get_coverage` | Return 0.0 for a null handle |

The API still accepts opaque handles. It cannot validate arbitrary non-null
pointers supplied by a caller; callers must pass handles returned by
`ms_create` and must not use them after `ms_destroy`.

## Deliberate non-goals

- No change to the stochastic nucleation process or acceptance of candidate
  nuclei. Phantom nuclei remain part of the Phase 0A reference model.
- No change to ownership, arrival-time, coverage, or rendering algorithms.
- No new exported functions and no ABI version bump.
- No claim that allocation failure is recoverable by the caller: the current
  void API has no error channel. This phase guarantees only that exceptions
  do not escape across the ABI boundary.

## Local verification

Run:

```powershell
tests\run-native-tests.cmd
```

The C11 header check is compiled as part of the native test target. The
existing deterministic reference suite remains registered with CTest.
