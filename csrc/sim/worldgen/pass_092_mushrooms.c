#include "terraria/worldgen_pass_092_mushrooms.h"

#include <math.h>

#include "terraria/numeric.h"

enum {
    TR_TILE_PLANTS = 3,
    TR_TILE_CORRUPT_PLANTS = 24,
    TR_TILE_CRIMSON_PLANTS = 201,
    TR_FRAME_MUSHROOM = 144,
    TR_FRAME_CRIMSON_MUSHROOM = 270,
    SITE_MUSH_X = 9200,
    SITE_MUSH_RAD_X = 9201,
    SITE_MUSH_RAD_Y = 9202,
    SITE_MUSH_RAD_X_REMIX = 9203,
    SITE_MUSH_RAD_Y_REMIX = 9204,
    SITE_MUSH_Y_REMIX = 9205
};

static int tile_active(const tr_world_t *world, int32_t x, int32_t y)
{
    size_t id = tr_tile_id(world, x, y);
    return (world->state[id].bits & TR_STATE_ACTIVE) != 0;
}

/* Oracle bound checks `break` the y loop. A negative start y skips the column. */
static void paint_mushroom_frames(tr_world_t *world, int32_t cx, int32_t cy,
                                  int32_t rad_x, int32_t rad_y)
{
    int32_t max_x = world->width;
    int32_t max_y = world->height;
    int32_t x;

    for (x = cx - rad_x; x < cx + rad_x; x++) {
        int32_t y;
        for (y = cy - rad_y; y < cy + rad_y; y++) {
            size_t id;
            uint16_t type;
            if (x < 10)
                break;
            if (y < 0)
                break;
            if (x > max_x - 10)
                break;
            if (y > max_y - 10)
                break;
            id = tr_tile_id(world, x, y);
            type = world->tile_type[id];
            if (type == (uint16_t)TR_TILE_PLANTS
                || type == (uint16_t)TR_TILE_CORRUPT_PLANTS)
                world->state[id].frame_x = (int16_t)TR_FRAME_MUSHROOM;
            else if (type == (uint16_t)TR_TILE_CRIMSON_PLANTS)
                world->state[id].frame_x = (int16_t)TR_FRAME_CRIMSON_MUSHROOM;
        }
    }
}

int tr_worldgen_pass_mushrooms(tr_worldgen_sim_t *sim)
{
    tr_world_t *world;
    tr_rng_stream_t *rng;
    int32_t max_x;
    int32_t max_y;
    int32_t count;
    int32_t n;
    int32_t x_lo;
    int32_t x_hi;
    int remix;

    if (sim == NULL || sim->world == NULL || sim->world->tile_type == NULL
        || sim->world->state == NULL)
        return TR_WG_ERR_INVAL;
    world = sim->world;
    max_x = world->width;
    max_y = world->height;
    if (max_x <= 0 || max_y <= 0)
        return TR_WG_ERR_INVAL;

    x_lo = 20;
    x_hi = max_x - 20;
    if (x_lo > x_hi)
        return TR_WG_ERR_INVAL;

    remix = sim->identity.remix ? 1 : 0;
    if (remix) {
        int32_t rock = tr_f64_to_i32(sim->main_rock_layer);
        int32_t y_hi;
        if (max_y < 350)
            return TR_WG_ERR_INVAL;
        y_hi = max_y - 350;
        if (rock == INT32_MIN || rock < 0 || rock > y_hi)
            return TR_WG_ERR_INVAL;
    } else {
        /* Classic scans y from 1 while y < Main.worldSurface-1.0. Reject
         * before any draw if that limit is non-finite or can reach max_y. */
        double y_lim = sim->main_world_surface - 1.0;
        if (!isfinite(y_lim) || y_lim > (double)max_y)
            return TR_WG_ERR_RANGE;
    }

    count = tr_f64_to_i32((double)max_x * 0.002);
    if (count < 0)
        return TR_WG_ERR_INVAL;
    if (remix) {
        if (count > (INT32_MAX / 9))
            return TR_WG_ERR_INVAL;
        count *= 9;
    }

    rng = &sim->gen_rand;
    for (n = 0; n < count; n++) {
        int32_t x = tr_rng_next_range(rng, x_lo, x_hi, SITE_MUSH_X);
        int32_t rad_x = tr_rng_next_range(rng, 4, 10, SITE_MUSH_RAD_X);
        int32_t rad_y = tr_rng_next_range(rng, 15, 30, SITE_MUSH_RAD_Y);

        if (x < 0 || x >= max_x)
            return TR_WG_ERR_RANGE;

        if (remix) {
            int32_t y;
            int32_t rock = tr_f64_to_i32(sim->main_rock_layer);
            rad_x = tr_rng_next_range(rng, 8, 17, SITE_MUSH_RAD_X_REMIX);
            rad_y = tr_rng_next_range(rng, 8, 17, SITE_MUSH_RAD_Y_REMIX);
            y = tr_rng_next_range(rng, rock, max_y - 350, SITE_MUSH_Y_REMIX);
            if (y < 0 || y >= max_y)
                return TR_WG_ERR_RANGE;
            if (tile_active(world, x, y))
                paint_mushroom_frames(world, x, y, rad_x, rad_y);
        } else {
            int32_t y;
            for (y = 1; (double)y < sim->main_world_surface - 1.0; y++) {
                if (y >= max_y)
                    return TR_WG_ERR_RANGE;
                if (tile_active(world, x, y)) {
                    paint_mushroom_frames(world, x, y, rad_x, rad_y);
                    break;
                }
            }
        }
    }
    return TR_WG_OK;
}
