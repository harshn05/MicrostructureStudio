#include "MicrostructureCore.h"

/* This translation unit is intentionally compiled as C11. It references
 * every production declaration so the public surface stays C-consumable. */
int microstructure_core_c_abi_header_check(void)
{
    MS_Simulation simulation = (MS_Simulation)0;
    uint32_t seed = UINT32_C(7);
    uint8_t pixel[4] = {0, 0, 0, 0};

    MS_Simulation created = ms_create(1, 1, seed);
    ms_destroy(created);
    ms_destroy(simulation);
    ms_reset(simulation, seed);
    ms_set_parameters(simulation, 0.0, 1.0, 1.0);
    ms_step(simulation, 0.1);
    ms_render_rgba(simulation, pixel, 4);

    (void)ms_get_nucleus_count(simulation);
    (void)ms_get_simulation_time(simulation);
    (void)ms_get_coverage(simulation);
    (void)ms_get_grain_area_pixels(simulation, (uint64_t*)0, 0);
    return 0;
}
