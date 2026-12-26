#ifndef MICROSTRUCTURE_CORE_H
#define MICROSTRUCTURE_CORE_H

#include <stdint.h>

#if defined(_WIN32)
#if defined(MICROSTRUCTURECORE_EXPORTS)
#define MS_API __declspec(dllexport)
#else
#define MS_API __declspec(dllimport)
#endif
#define MS_CALL __cdecl
#else
#define MS_API __attribute__((visibility("default")))
#define MS_CALL
#endif

#ifdef __cplusplus
extern "C" {
#endif

typedef void* MS_Simulation;

/*
 * Opaque simulation handle. Invalid dimensions, allocation failure, or
 * construction failure return NULL. Passing NULL to other API functions
 * is safe and follows each function's documented neutral/no-op behaviour.
 */
MS_API MS_Simulation MS_CALL ms_create(int width, int height, uint32_t seed);
MS_API void MS_CALL ms_destroy(MS_Simulation simulation);
MS_API void MS_CALL ms_reset(MS_Simulation simulation, uint32_t seed);
MS_API void MS_CALL ms_set_parameters(MS_Simulation simulation,
                                      double nucleation_rate,
                                      double minimum_velocity,
                                      double maximum_velocity);
MS_API void MS_CALL ms_step(MS_Simulation simulation, double delta_time);
MS_API void MS_CALL ms_render_rgba(MS_Simulation simulation,
                                   uint8_t* destination,
                                   int stride_bytes);
MS_API int MS_CALL ms_get_nucleus_count(MS_Simulation simulation);
MS_API double MS_CALL ms_get_simulation_time(MS_Simulation simulation);
MS_API double MS_CALL ms_get_coverage(MS_Simulation simulation);
/* Returns the required grain count. A null destination is a size query.
 * Insufficient/negative capacity leaves destination untouched. */
MS_API uint64_t MS_CALL ms_get_grain_area_pixels(MS_Simulation simulation,
                                                  uint64_t* destination,
                                                  int capacity);

#ifdef __cplusplus
} /* extern "C" */
#endif

#ifdef MICROSTRUCTURECORE_PROFILE
/* Profiling data is available only in the standalone profiling executable. */
typedef struct MS_ProfileMetrics
{
    uint64_t nucleation_nanoseconds;
    uint64_t growth_nanoseconds;
    uint64_t render_nanoseconds;
    uint64_t bounding_box_pixels;
    uint64_t row_scan_pixels;
    uint64_t annulus_pixels;
    uint64_t ownership_updates;
    uint64_t grains_visited;
    uint64_t grains_skipped_before_birth;
    uint64_t nonempty_bounding_boxes;
    uint64_t rows_visited;
    uint64_t rows_rejected_vertical;
    uint64_t rows_with_candidate_spans;
    uint64_t arrival_evaluations;
    uint64_t ownership_comparisons;
    uint64_t grain_setup_nanoseconds;
    uint64_t growth_traversal_nanoseconds;
    uint64_t render_edge_pixels;
    uint64_t render_pixels;
} MS_ProfileMetrics;

#ifdef __cplusplus
extern "C" {
#endif
MS_API void MS_CALL ms_profile_reset(MS_Simulation simulation);
MS_API void MS_CALL ms_profile_get(MS_Simulation simulation,
                                   MS_ProfileMetrics* metrics);
#ifdef __cplusplus
}
#endif
#endif

#ifdef MICROSTRUCTURECORE_TESTING
/* Internal test hooks. Compiled only into opt-in native test/benchmark targets, never the shipped library. */
#ifdef __cplusplus
extern "C" {
#endif
MS_API int MS_CALL ms_test_add_grain(MS_Simulation simulation,
                                     double x, double y,
                                     double birth, double velocity);
MS_API int MS_CALL ms_test_get_grain(MS_Simulation simulation, int grain_id,
                                     double* x, double* y,
                                     double* birth, double* velocity);
MS_API int MS_CALL ms_test_get_owner(MS_Simulation simulation, int x, int y);
MS_API double MS_CALL ms_test_get_arrival(MS_Simulation simulation, int x, int y);
/* Copies the complete owner/arrival arrays into caller-owned buffers. */
MS_API int MS_CALL ms_test_copy_state(MS_Simulation simulation,
                                      int* owner_destination,
                                      double* arrival_destination,
                                      uint64_t capacity);
MS_API int MS_CALL ms_test_get_transformed_pixels(MS_Simulation simulation);
MS_API void MS_CALL ms_test_render_reference(MS_Simulation simulation,
                                             uint8_t* destination,
                                             int stride_bytes);
#ifdef __cplusplus
}
#endif
#endif

#endif /* MICROSTRUCTURE_CORE_H */
