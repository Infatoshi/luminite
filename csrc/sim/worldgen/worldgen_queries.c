#include "terraria/worldgen_queries.h"

double tr_worldgen_ocean_level(double world_surface, double rock_layer)
{
    return (world_surface + rock_layer) / 2.0 + 40.0;
}

int tr_worldgen_ocean_depths(const tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    int32_t max_x;

    if (sim == NULL)
        return 0;
    if ((double)y > tr_worldgen_ocean_level(sim->main_world_surface,
                                           sim->main_rock_layer))
        return 0;
    if (sim->world != NULL && sim->world->width > 0)
        max_x = sim->world->width;
    else
        max_x = sim->identity.max_tiles_x;
    if (x < TR_WORLDGEN_BEACH_DISTANCE
        || x > max_x - TR_WORLDGEN_BEACH_DISTANCE)
        return 1;
    return 0;
}
