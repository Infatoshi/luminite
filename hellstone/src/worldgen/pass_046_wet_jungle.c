#include "terraria/worldgen_pass_046_wet_jungle.h"

#include <stdint.h>
#include <string.h>

#include "terraria/numeric.h"

enum {
    TR_TILE_JUNGLE_GRASS = 60
};

static int cs_is_nan(double x)
{
    return x != x;
}

static int cs_is_negative(double x)
{
    uint64_t bits;

    memcpy(&bits, &x, sizeof(bits));
    return (int)(bits >> 63);
}

/*
 * .NET 8 System.Math.Max(double, double) / IEEE 754:2019 maximum.
 * If either input is NaN, that NaN is returned (val1 wins when val1 is NaN).
 * +0.0 is greater than -0.0.
 */
double tr_cs_math_max(double val1, double val2)
{
    if (val1 != val2) {
        if (cs_is_nan(val1))
            return val1;
        return val2 < val1 ? val1 : val2;
    }
    if (cs_is_negative(val2))
        return val1;
    return val2;
}

int tr_worldgen_pass_wet_jungle(tr_worldgen_sim_t *sim)
{
    tr_world_t *world;
    int32_t max_x;
    int32_t max_y;
    int32_t x;

    if (sim == NULL || sim->world == NULL || sim->world->tile_type == NULL
        || sim->world->wall_type == NULL || sim->world->liquid == NULL
        || sim->world->visibility == NULL || sim->world->state == NULL)
        return TR_WG_ERR_INVAL;
    world = sim->world;
    max_x = world->width;
    max_y = world->height;
    if (max_x <= 0 || max_y <= 0)
        return TR_WG_ERR_INVAL;

    /*
     * WorldGen.cs 9433-9443. Non-finite surfaces are not rejected up front.
     * conv.i4 is the inner-loop initializer. The condition is a double
     * compare against Main.worldSurface - 1.0 (NaN compares false; signed
     * zeros follow IEEE). Tile access throws after any prior writes.
     */
    for (x = 0; x < max_x; x++) {
        int32_t y;

        for (y = tr_f64_to_i32(sim->gen_world_surface_low);
             (double)y < sim->main_world_surface - 1.0;
             y = (int32_t)((uint32_t)y + 1u)) {
            size_t id;

            if (y < 0 || y >= max_y)
                return TR_WG_ERR_RANGE;
            id = tr_tile_id(world, x, y);
            if ((world->state[id].bits & TR_STATE_ACTIVE) == 0)
                continue;
            if (world->tile_type[id] == (uint16_t)TR_TILE_JUNGLE_GRASS) {
                int32_t y_above;

                /* Write y-1 before the y-2 indexer (WorldGen.cs 9437-9438). */
                y_above = y - 1;
                if (y_above < 0 || y_above >= max_y)
                    return TR_WG_ERR_RANGE;
                world->liquid[tr_tile_id(world, x, y_above)].amount =
                    UINT8_C(255);
                y_above = y - 2;
                if (y_above < 0 || y_above >= max_y)
                    return TR_WG_ERR_RANGE;
                world->liquid[tr_tile_id(world, x, y_above)].amount =
                    UINT8_C(255);
            }
            break;
        }
    }
    return TR_WG_OK;
}
