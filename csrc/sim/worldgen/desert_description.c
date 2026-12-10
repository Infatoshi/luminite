#include "terraria/worldgen_desert.h"

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/world.h"

#include <limits.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

enum {
    SITE_DD_BLOCK_ROWS = 2010,
    SITE_DD_ORIGIN_Y = 2011
};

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

static int32_t cs_add(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a + (uint32_t)b);
}

static int32_t cs_sub(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a - (uint32_t)b);
}

int tr_worldgen_desert_row_has_invalid_tiles(const tr_worldgen_sim_t *sim,
                                             int32_t start_x, int32_t start_y,
                                             int32_t width, int *out)
{
    const tr_world_t *w;
    int32_t i;
    int32_t end;
    int rc;

    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    if (out == NULL)
        return TR_WG_ERR_INVAL;
    if (width < 0)
        return TR_WG_ERR_INVAL;
    if (sim->skip_desert_tile_check) {
        *out = 0;
        return TR_WG_OK;
    }
    if (width == 0) {
        *out = 0;
        return TR_WG_OK;
    }
    if (start_x > INT32_MAX - width)
        return TR_WG_ERR_OVERFLOW;

    w = sim->world;
    end = start_x + width;
    if (start_y < 0 || start_y >= w->height)
        return TR_WG_ERR_RANGE;
    if (start_x < 0 || end > w->width)
        return TR_WG_ERR_RANGE;

    /* Half-open [startX, startX + width). Type only; active is not read. */
    for (i = start_x; i < end; i++) {
        uint16_t type = w->tile_type[tr_tile_id(w, i, start_y)];

        switch (type) {
        case TR_DESERT_TILE_MUD:
        case TR_DESERT_TILE_JUNGLE_GRASS:
            *out = 1;
            return TR_WG_OK;
        case TR_DESERT_TILE_SNOW:
        case TR_DESERT_TILE_ICE:
            *out = 1;
            return TR_WG_OK;
        default:
            break;
        }
    }
    *out = 0;
    return TR_WG_OK;
}

int tr_worldgen_desert_description_create_from_placement(tr_worldgen_sim_t *sim,
                                                         int32_t origin_x,
                                                         int32_t origin_y,
                                                         tr_desert_description_t *out)
{
    tr_desert_surface_map_t surface;
    double num;
    double nd;
    int32_t num2;
    int32_t num3;
    int32_t num4;
    int32_t num5;
    int32_t num6;
    int32_t num7;
    int32_t origin_y_new;
    int invalid = 0;
    int rc;

    (void)origin_y;
    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    if (out == NULL)
        return TR_WG_ERR_INVAL;

    memset(out, 0, sizeof(*out));
    num = (double)sim->identity.max_tiles_x / 4200.0;
    num2 = tr_f64_to_i32(80.0 * num);
    nd = tr_rng_next_double(&sim->gen_rand, SITE_DD_BLOCK_ROWS);
    num3 = tr_f64_to_i32((nd * 0.5 + 1.5) * 170.0 * num);
    if (sim->identity.remix)
        num3 = tr_f64_to_i32(340.0 * num);

    num4 = tr_f64_to_i32(4.0 * (double)num2);
    num5 = tr_f64_to_i32(2.0 * (double)num3);
    origin_x = cs_sub(origin_x, num4 / 2);

    if (num4 > INT32_MAX - 2 * TR_DESERT_SCAN_PADDING)
        return TR_WG_ERR_OVERFLOW;
    rc = tr_worldgen_desert_surface_map_from_area(sim,
                                                  cs_sub(origin_x, TR_DESERT_SCAN_PADDING),
                                                  cs_add(num4, 2 * TR_DESERT_SCAN_PADDING),
                                                  &surface);
    if (rc != TR_WG_OK)
        return rc;

    rc = tr_worldgen_desert_row_has_invalid_tiles(sim, origin_x, surface.bottom,
                                                  num4, &invalid);
    if (rc != TR_WG_OK)
        return rc;
    if (invalid) {
        out->is_valid = 0;
        return TR_WG_OK;
    }

    num6 = tr_f64_to_i32(surface.average + (double)surface.bottom) / 2;
    origin_y_new = cs_add(num6, tr_rng_next_range(&sim->gen_rand, 40, 60,
                                                  SITE_DD_ORIGIN_Y));
    num7 = 0;
    if (sim->identity.tenth_anniversary)
        num7 = tr_f64_to_i32(20.0 * num);

    out->combined_area.x = origin_x;
    out->combined_area.y = num6;
    out->combined_area.width = num4;
    out->combined_area.height = cs_sub(cs_add(origin_y_new, num5), num6);
    out->hive.x = origin_x;
    out->hive.y = cs_add(origin_y_new, num7);
    out->hive.width = num4;
    out->hive.height = cs_sub(num5, num7);
    out->desert.x = origin_x;
    out->desert.y = num6;
    out->desert.width = num4;
    out->desert.height = cs_add(cs_sub(cs_add(origin_y_new, num5 / 2), num6),
                                num7);
    out->block_scale.x = 4.0;
    out->block_scale.y = 2.0;
    out->block_column_count = num2;
    out->block_row_count = num3;
    out->surface = surface;
    out->is_valid = 1;
    return TR_WG_OK;
}
