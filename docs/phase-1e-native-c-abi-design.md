# Phase 1E — Native C ABI hardening design

**Status:** Design baseline; initial implementation and local native verification in progress  
**Branch:** `phase-1e/native-c-abi-hardening`  
**Base:** Phase 1D merge commit `fb56589e49889ea95327e76b32c8f198ef8266d3`

## 1. Scope and compatibility decision

Harden the existing native C interface without changing simulation physics, managed application behaviour, or the signatures and calling conventions of existing exported functions.

The current API is a small opaque-handle interface in `native/MicrostructureCore.h`. The managed application calls it through C# `DllImport` declarations using `CallingConvention.Cdecl` and owns the native handle through `SimulationSafeHandle`.

**Compatibility rule:** Phase 1E must not change the signature, parameter order, return type, calling convention, or meaning of an existing exported function. Any future API that needs richer error reporting or buffer-capacity information must be additive and separately reviewed. Existing void-returning functions cannot report detailed failures without an ABI change; preserve their established no-op/neutral failure behaviour.

## 2. Current API inventory

| Function | Current null/invalid behaviour | Hardening focus |
|---|---|---|
| `ms_create` | Rejects non-positive dimensions and dimensions above 8192; catches construction failures and returns NULL | Preserve limits; verify allocation-size arithmetic and C consumer behaviour |
| `ms_destroy` | Deletes the opaque handle; deleting NULL is safe | Document ownership and exactly-once destruction |
| `ms_reset` | NULL is a no-op; catches exceptions | Verify reset state, seed restart and exception containment |
| `ms_set_parameters` | NULL is a no-op; finite values are clamped; non-finite values leave the corresponding previous value unchanged | Specify independent parameter update and min/max ordering semantics |
| `ms_step` | NULL, non-finite or non-positive dt is a no-op; dt is capped at 0.25; catches exceptions | Test NaN/infinities/zero/negative/oversized dt and state preservation |
| `ms_render_rgba` | NULL handle is a no-op; renderer rejects NULL destination and stride smaller than width × 4 | Validate stride arithmetic and document caller-owned destination capacity |
| `ms_get_nucleus_count` | NULL returns 0; saturates at INT_MAX | Preserve neutral value and integer-width behaviour |
| `ms_get_simulation_time` | NULL returns 0.0 | Preserve neutral value |
| `ms_get_coverage` | NULL returns 0.0 | Preserve neutral value and [0,1] invariant |

Profiling and deterministic test hooks are compile-time-only interfaces and are not part of the shipped shared-library ABI. They still must not undermine production API tests.

## 3. Findings from the initial audit

1. The root CMake project already enables both C and C++ and requires C11 and C++17.
2. `native/CMakeLists.txt` already builds `tests/native/CAbiHeaderCompile.c` as a C object target and makes the native test executable depend on it. This is an existing safeguard, not new work to duplicate.
3. The public header currently uses `#pragma once`. It compiles with the current toolchain, but a conventional include guard is the portable C11 choice and should be used for a strict language-level header contract.
4. The public API uses an opaque `void*` handle and fixed-width `uint32_t` / `uint8_t` types. The managed binding uses Cdecl and SafeHandle ownership.
5. The current render API accepts a pointer and stride but no destination capacity. It can validate NULL and minimum stride, but cannot prove that the caller allocated `stride × height` bytes. This limitation must be explicit in the contract; do not claim full buffer-bound validation.
6. The current API has no status return for reset, step, parameter update or render. Preserve this ABI and test the documented no-op/neutral behaviour rather than inventing error codes.
7. Allocation- and mutation-capable production functions contain exception handlers (`ms_create`, `ms_reset`, `ms_step`). The remaining production entry points now also use defensive catch boundaries where a C++ exception could be propagated by implementation details. Getter failures return their existing neutral values; parameter-update and render failures remain no-ops. `ms_destroy` performs only destruction of the owned `Sim`; its implicitly `noexcept` destructor releases standard-library containers. Invalid, stale, or foreign handles remain caller errors and cannot be made safe by catching exceptions.

## 4. Contract to document

### Handle ownership

- A successful `ms_create` returns one owning handle.
- The caller must pass that handle only to this library's API and call `ms_destroy` exactly once.
- `ms_destroy(NULL)` is safe.
- A destroyed handle is invalid; use-after-destroy and double-destroy are caller errors and cannot be detected safely from a raw opaque pointer.
- The API does not promise thread safety for concurrent operations on the same handle. The managed caller must serialize access.

### Dimensions and storage

- Width and height must each be in [1, 8192].
- Pixel count is width × height; RGBA output has four bytes per pixel.
- The render destination is caller-owned and must remain writable for the duration of the call.
- Stride is measured in bytes and must be at least width × 4.
- The caller must allocate at least stride × height bytes. The legacy API has no capacity parameter, so the library cannot validate the actual allocation length.
- Padding bytes between rows are not part of pixel data and must not be assumed to be written.

### Numeric inputs

- `ms_step`: non-finite and non-positive values are ignored; positive values above 0.25 are capped to 0.25.
- `ms_set_parameters`: finite values are clamped to the documented ranges; non-finite values leave the corresponding parameter unchanged. Minimum and maximum velocity must remain ordered.
- Getters on NULL return their documented neutral values.

## 5. Implementation and test sequence

### 1E-1 — Audit/specification (this change)

- Record the existing ABI and managed interop contract.
- Record compatibility constraints and limitations.
- Do not change exported signatures.

### 1E-2 — Header and consumer contract

- Replace `#pragma once` with a conventional include guard.
- Keep the header valid as C11 and C++17.
- Strengthen the C smoke translation unit so it references every public production declaration.
- Add a C++ include/consumer smoke check if needed by the existing build.

### 1E-3 — Defensive implementation

- [x] Audit every production `extern "C"` entry point for exception escape paths.
- [x] Keep catch boundaries around operations that can throw.
- Validate render stride before arithmetic/pointer traversal and avoid signed-overflow expressions.
- Preserve existing dimensions, clamping, timestep and neutral-value semantics.
- Do not add an ABI-breaking buffer-capacity parameter or status return in this phase.

### 1E-4 — API regression tests

Cover at minimum:
- NULL handles for every public function, including NULL destruction.
- Invalid dimensions: zero, negative and above the supported maximum.
- NaN, positive infinity and negative infinity for timestep and parameters.
- Zero, negative and oversized timestep.
- NULL render destination and undersized/negative stride.
- Reset reproducibility and state clearing.
- C11 consumer compile and existing managed SafeHandle integration.

Tests must assert observable behaviour and state preservation, not merely that the process did not crash.

## 6. Acceptance criteria

- [ ] Existing public symbols retain their ABI signatures and Cdecl calling convention.
- [ ] Public header compiles as C11 and C++17.
- [x] Every production C entry point has an explicit exception-safety review.
- [ ] Invalid inputs have documented and tested behaviour.
- [x] Render stride arithmetic is safe; the caller-owned buffer-capacity limitation is documented.
- [ ] Handle ownership and thread-safety contract is documented.
- [ ] Existing native numerical, rendering, and managed integration tests pass.
- [ ] No scientific model or simulation output changes for valid inputs.
