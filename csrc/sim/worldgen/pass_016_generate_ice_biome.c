#include "terraria/worldgen_pass_016_generate_ice_biome.h"

#include <stdint.h>

#include "terraria/numeric.h"
#include "terraria/world.h"

enum {
    TR_TILE_DIRT = 0,
    TR_TILE_STONE = 1,
    TR_TILE_GRASS = 2,
    TR_TILE_CORRUPT_GRASS = 23,
    TR_TILE_CLAY = 40,
    TR_TILE_SAND = 53,
    TR_TILE_SNOW = 147,
    TR_TILE_ICE = 161,
    TR_WALL_DIRT_UNSAFE = 2,
    TR_WALL_SNOW_UNSAFE = 40,
    SITE_P16_CUT_CLASSIC = 1600,
    SITE_P16_CUT_REMIX = 1601,
    SITE_P16_LEFT = 1602,
    SITE_P16_RIGHT = 1603,
    SITE_P16_SHIFT = 1604,
    SITE_P16_THICK = 1605,
    SITE_P16_THICK2_GATE = 1606,
    SITE_P16_THICK2 = 1607,
    SITE_P16_THICK3_GATE = 1608,
    SITE_P16_THICK3 = 1609,
    SITE_P16_THICK_LO = 1610,
    SITE_P16_THICK_HI = 1611
};

static int32_t cs_add(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a + (uint32_t)b);
}

static int32_t cs_sub(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a - (uint32_t)b);
}

static int require_world(const tr_worldgen_sim_t *sim)
{
    const tr_world_t *w;

    if (sim == NULL || sim->world == NULL)
        return TR_WG_ERR_INVAL;
    w = sim->world;
    if (w->tile_type == NULL || w->wall_type == NULL || w->liquid == NULL
        || w->state == NULL || w->visibility == NULL)
        return TR_WG_ERR_INVAL;
    if (w->width <= 0 || w->height <= 0)
        return TR_WG_ERR_INVAL;
    return TR_WG_OK;
}

static int snow_read(const int32_t *arr, int32_t len, int32_t idx, int32_t *out)
{
    if (arr == NULL || out == NULL || idx < 0 || idx >= len)
        return TR_WG_ERR_RANGE;
    *out = arr[idx];
    return TR_WG_OK;
}

static int snow_write(int32_t *arr, int32_t len, int32_t idx, int32_t value)
{
    if (arr == NULL || idx < 0 || idx >= len)
        return TR_WG_ERR_RANGE;
    arr[idx] = value;
    return TR_WG_OK;
}

static int convert_ice_tile(tr_world_t *world, int32_t x, int32_t y)
{
    size_t id;
    uint16_t type;

    if (x < 0 || y < 0 || x >= world->width || y >= world->height)
        return TR_WG_ERR_RANGE;
    id = tr_tile_id(world, x, y);
    if (world->wall_type[id] == (uint16_t)TR_WALL_DIRT_UNSAFE)
        world->wall_type[id] = (uint16_t)TR_WALL_SNOW_UNSAFE;
    type = world->tile_type[id];
    if (type == (uint16_t)TR_TILE_DIRT || type == (uint16_t)TR_TILE_GRASS
        || type == (uint16_t)TR_TILE_CORRUPT_GRASS
        || type == (uint16_t)TR_TILE_CLAY || type == (uint16_t)TR_TILE_SAND)
        world->tile_type[id] = (uint16_t)TR_TILE_SNOW;
    else if (type == (uint16_t)TR_TILE_STONE)
        world->tile_type[id] = (uint16_t)TR_TILE_ICE;
    return TR_WG_OK;
}

int tr_worldgen_pass_generate_ice_biome(tr_worldgen_sim_t *sim)
{
    tr_world_t *world;
    tr_rng_stream_t *rng;
    int32_t cut_y;
    int32_t loop_hi;
    int32_t y_last;
    int32_t left;
    int32_t right;
    int32_t thick;
    int32_t num980;
    int remix;

    if (require_world(sim) != TR_WG_OK)
        return TR_WG_ERR_INVAL;

    world = sim->world;
    rng = &sim->gen_rand;
    remix = sim->identity.remix ? 1 : 0;

    sim->snow_top = tr_f64_to_i32(sim->main_world_surface);
    /* C# always draws lavaLine - Next(160, 200), then remix overwrites. */
    cut_y = cs_sub(sim->lava_line,
                   tr_rng_next_range(rng, 160, 200, SITE_P16_CUT_CLASSIC));
    loop_hi = sim->lava_line;
    if (remix) {
        int32_t remix_cut;

        remix_cut = tr_rng_next_range(rng, 160, 200, SITE_P16_CUT_REMIX);
        /* Remix reads Main.maxTilesY only after both cut draws. */
        loop_hi = cs_sub(sim->identity.max_tiles_y, 250);
        cut_y = cs_sub(loop_hi, remix_cut);
    }

    left = sim->snow_origin_left;
    right = sim->snow_origin_right;
    thick = 10;
    y_last = cs_sub(loop_hi, 140);

    for (num980 = 0; num980 <= y_last; num980 = cs_add(num980, 1)) {
        int32_t x;
        int rc;

        left = cs_add(left, tr_rng_next_range(rng, -4, 4, SITE_P16_LEFT));
        right = cs_add(right, tr_rng_next_range(rng, -3, 5, SITE_P16_RIGHT));
        if (num980 > 0) {
            int32_t prev = cs_sub(num980, 1);
            int32_t prev_min;
            int32_t prev_max;

            rc = snow_read(sim->snow_min_x, sim->snow_min_x_len, prev, &prev_min);
            if (rc != TR_WG_OK)
                return rc;
            left = cs_add(left, prev_min) / 2;
            rc = snow_read(sim->snow_max_x, sim->snow_max_x_len, prev, &prev_max);
            if (rc != TR_WG_OK)
                return rc;
            right = cs_add(right, prev_max) / 2;
        }

        if (sim->dungeon_side > 0) {
            if (tr_rng_next_max(rng, 4, SITE_P16_SHIFT) == 0) {
                left = cs_add(left, 1);
                right = cs_add(right, 1);
            }
        } else if (tr_rng_next_max(rng, 4, SITE_P16_SHIFT) == 0) {
            left = cs_add(left, -1);
            right = cs_add(right, -1);
        }

        rc = snow_write(sim->snow_min_x, sim->snow_min_x_len, num980, left);
        if (rc != TR_WG_OK)
            return rc;
        rc = snow_write(sim->snow_max_x, sim->snow_max_x_len, num980, right);
        if (rc != TR_WG_OK)
            return rc;

        for (x = left; x < right; x = cs_add(x, 1)) {
            if (num980 < cut_y) {
                rc = convert_ice_tile(world, x, num980);
                if (rc != TR_WG_OK)
                    return rc;
            } else {
                int32_t y;
                int32_t y_hi;

                thick = cs_add(thick,
                               tr_rng_next_range(rng, -3, 4, SITE_P16_THICK));
                if (tr_rng_next_max(rng, 3, SITE_P16_THICK2_GATE) == 0) {
                    thick = cs_add(thick, tr_rng_next_range(rng, -4, 5,
                                                            SITE_P16_THICK2));
                    if (tr_rng_next_max(rng, 3, SITE_P16_THICK3_GATE) == 0)
                        thick = cs_add(thick, tr_rng_next_range(
                                                     rng, -6, 7, SITE_P16_THICK3));
                }
                if (thick < 0)
                    thick = tr_rng_next_max(rng, 3, SITE_P16_THICK_LO);
                else if (thick > 50)
                    thick = cs_sub(50, tr_rng_next_max(rng, 3, SITE_P16_THICK_HI));

                y_hi = cs_add(num980, thick);
                for (y = num980; y < y_hi; y = cs_add(y, 1)) {
                    rc = convert_ice_tile(world, x, y);
                    if (rc != TR_WG_OK)
                        return rc;
                }
            }
        }

        if (sim->snow_bottom < num980)
            sim->snow_bottom = num980;
    }
    return TR_WG_OK;
}
