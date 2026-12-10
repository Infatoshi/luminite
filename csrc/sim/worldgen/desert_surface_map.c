#include "terraria/worldgen_desert.h"

#include "terraria/numeric.h"
#include "terraria/world.h"
#include "terraria/worldgen_desert_work.h"

#include <limits.h>
#include <stddef.h>
#include <stdint.h>

static int require_sim(const tr_worldgen_sim_t *sim)
{
    const tr_world_t *w;

    if (sim == NULL || sim->world == NULL)
        return TR_WG_ERR_INVAL;
    w = sim->world;
    if (w->tile_type == NULL || w->wall_type == NULL || w->liquid == NULL
        || w->visibility == NULL || w->state == NULL)
        return TR_WG_ERR_INVAL;
    if (w->width <= 0 || w->height <= 0)
        return TR_WG_ERR_INVAL;
    return TR_WG_OK;
}

static int in_world(const tr_world_t *w, int32_t x, int32_t y)
{
    return x >= 0 && y >= 0 && x < w->width && y < w->height;
}

static int32_t cs_add(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a + (uint32_t)b);
}

int tr_worldgen_desert_surface_map_from_area(tr_worldgen_sim_t *sim,
                                             int32_t start_x, int32_t width,
                                             tr_desert_surface_map_t *out)
{
    const tr_world_t *w;
    int32_t scan;
    int32_t i;
    int32_t max_h;
    int32_t min_h;
    int32_t sum;
    int32_t end;
    int rc;

    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    if (out == NULL)
        return TR_WG_ERR_INVAL;
    if (width <= 0)
        return TR_WG_ERR_INVAL;
    if (width > sim->desert_surface_cap)
        return TR_WG_ERR_OVERFLOW;
    if (start_x > INT32_MAX - width)
        return TR_WG_ERR_OVERFLOW;

    w = sim->world;
    end = start_x + width;
    scan = sim->identity.max_tiles_y / 2;
    if (start_x < 0 || end > w->width)
        return TR_WG_ERR_RANGE;
    if (scan > 0) {
        if (50 > INT32_MAX - scan)
            return TR_WG_ERR_OVERFLOW;
        if (50 >= w->height || 50 + scan > w->height)
            return TR_WG_ERR_RANGE;
    }

    rc = tr_worldgen_desert_surface_begin(sim, start_x, width);
    if (rc != TR_WG_OK)
        return rc;

    max_h = 0;
    min_h = INT32_MAX;
    sum = 0;
    for (i = start_x; i < end; i++) {
        int flag = 0;
        int32_t num2 = 0;
        int32_t j;
        int16_t stored;
        int32_t as_i32;

        /* Half-open [50, 50 + Main.maxTilesY / 2). */
        for (j = 50; j < 50 + scan; j++) {
            size_t id;

            if (!in_world(w, i, j))
                return TR_WG_ERR_RANGE;
            id = tr_tile_id(w, i, j);
            if ((w->state[id].bits & TR_STATE_ACTIVE) != 0) {
                uint16_t type = w->tile_type[id];

                if (type == (uint16_t)TR_DESERT_TILE_CLOUDS
                    || type == (uint16_t)TR_DESERT_TILE_RAIN_CLOUD
                    || type == (uint16_t)TR_DESERT_TILE_SNOW_CLOUD) {
                    flag = 0;
                } else if (!flag) {
                    num2 = j;
                    flag = 1;
                }
            }
            if (!flag)
                num2 = scan + 50;
        }
        stored = tr_i32_to_i16(num2);
        rc = tr_worldgen_desert_surface_put(sim, i, stored);
        if (rc != TR_WG_OK)
            return rc;
        as_i32 = (int32_t)stored;
        sum = cs_add(sum, as_i32);
        if (as_i32 > max_h)
            max_h = as_i32;
        if (as_i32 < min_h)
            min_h = as_i32;
    }

    /* (double)max > Main.worldSurface - 10.0 then (int)Main.worldSurface - 10. */
    if ((double)max_h > sim->main_world_surface - 10.0)
        max_h = tr_f64_to_i32(sim->main_world_surface) - 10;

    out->x = start_x;
    out->width = width;
    out->bottom = max_h;
    out->top = min_h;
    out->average = (double)sum / (double)width;
    return TR_WG_OK;
}
