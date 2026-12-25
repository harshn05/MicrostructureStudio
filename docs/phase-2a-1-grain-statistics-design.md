# Phase 2A-1: Native grain pixel-area statistics

## Status
Design and implementation contract for the first Phase 2A slice.

## Goal
Expose the current pixel ownership area of every grain through the stable C ABI. The ownership array is authoritative. Do not derive area from a grain's theoretical growth radius or from historical transformed coverage.

## Semantics
- Grain IDs are zero-based and correspond to nucleation/event insertion order.
- The output contains exactly one unsigned 64-bit pixel count per current grain, including phantom grains with zero owned pixels.
- A pixel contributes to the grain ID currently stored in the owner array. Ownership can change when an earlier-arriving grain is discovered during a later step.
- Untransformed pixels (owner -1) contribute to no grain.
- The sum of all grain areas equals the number of currently owned pixels. It can be lower than historical transformed-pixel coverage because a pixel may have been transformed and subsequently reassigned.
- Area is measured in pixel counts, not physical units.

## C ABI
`uint64_t ms_get_grain_area_pixels(MS_Simulation simulation, uint64_t* destination, int capacity);`

Contract:
1. Return the required number of entries, equal to the current nucleus/grain count.
2. If simulation is null, return zero.
3. If destination is null, return the required count without writing.
4. If capacity is negative or smaller than the required count, return the required count and write nothing.
5. If capacity is sufficient, zero the destination entries, scan the owner array once, and increment the entry for each valid non-negative owner ID.
6. Keep all C++ exceptions inside the ABI boundary. On an internal exception, return zero. The destination must not be partially written by validation failures; implementation should compute into a temporary vector before copying to caller memory.

The caller owns the destination buffer. As with the existing ABI, calls on one simulation handle are serialized by the host; concurrent stepping and inspection are not supported.

## Managed boundary
Add a Cdecl P/Invoke declaration using `ulong[]` marshalled as an output array. A managed helper first queries the required count with a null destination and zero capacity, allocates exactly that many entries, then calls again to fill. It verifies the second returned count matches the first and reports a failure if the simulation changed between calls. The UI currently serializes native access on its dispatcher; no background concurrent inspection is introduced.

## Native tests
Use deterministic test-hook grain insertion and production stepping to cover:
- null simulation and zero grains;
- null destination as a size query;
- negative and undersized capacity with sentinel memory unchanged;
- single and multiple grains;
- phantom grains with zero owned pixels;
- reassigned ownership;
- sum of areas equals current owned-pixel count;
- reset returns an empty result.

## Out of scope
Equivalent diameter, fractions, distributions, perimeter, neighbourhood/topology, UI, CSV/JSON export, time-series sampling, and parallel computation. These belong to later Phase 2A slices and must use explicitly documented estimators and units.

## Verification
- Build native shared library and test executable with MSVC.
- Run CTest, including deterministic reference and C ABI header compilation.
- Build managed Release application and run managed validation/replay test harness with the CMake `native_bin` directory on `PATH`, exercising the real C ABI through P/Invoke.
