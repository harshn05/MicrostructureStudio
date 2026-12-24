#include "MicrostructureCore.h"

/* This translation unit is intentionally compiled as C11. */
int microstructure_core_c_abi_header_check(void)
{
    MS_Simulation simulation = (MS_Simulation)0;
    uint32_t seed = UINT32_C(7);
    uint8_t pixel[4] = {0, 0, 0, 0};
    ms_reset(simulation, seed);
    ms_render_rgba(simulation, pixel, 4);
    return ms_get_nucleus_count(simulation);
}
