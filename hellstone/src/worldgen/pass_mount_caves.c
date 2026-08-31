#include "terraria/worldgen_mount_caves.h"

#include "terraria/numeric.h"
#include "terraria/worldgen_terrain_runners.h"

enum {
    TR_TILE_SAND = 53,
    TR_TILE_SANDSTONE_BRICK = 151,
    TR_TILE_DESERT_FOSSIL = 274,
    SITE_MC_X = 600
};

static int tile_in_world(const tr_world_t *world, int32_t x, int32_t y)
{
    return world != NULL && x >= 0 && y >= 0 && x < world->width
        && y < world->height;
}

static int tile_active(const tr_world_t *world, int32_t x, int32_t y)
{
    return (world->state[tr_tile_id(world, x, y)].bits & TR_STATE_ACTIVE) != 0;
}

static int32_t i32_abs(int32_t x)
{
    if (x < 0)
        return -x;
    return x;
}

/* Oracle Main.tile[xx,yy] throws on OOB. Do not skip. Scan the full box. */
static int sand_nearby(const tr_world_t *world, int32_t x, int32_t y, int *found)
{
    int32_t xx;
    int32_t yy;

    if (found == NULL)
        return TR_WG_ERR_INVAL;
    *found = 0;
    if (world == NULL || world->tile_type == NULL || world->state == NULL)
        return TR_WG_ERR_INVAL;

    for (xx = x - 50; xx < x + 50; xx++) {
        for (yy = y - 25; yy < y + 25; yy++) {
            size_t id;
            uint16_t type;

            if (!tile_in_world(world, xx, yy))
                return TR_WG_ERR_RANGE;
            id = tr_tile_id(world, xx, yy);
            if ((world->state[id].bits & TR_STATE_ACTIVE) == 0)
                continue;
            type = world->tile_type[id];
            if (type == (uint16_t)TR_TILE_SAND
                || type == (uint16_t)TR_TILE_SANDSTONE_BRICK
                || type == (uint16_t)TR_TILE_DESERT_FOSSIL)
                *found = 1;
        }
    }
    return TR_WG_OK;
}

int tr_worldgen_pass_mount_caves(tr_worldgen_sim_t *sim)
{
    tr_world_t *world;
    tr_rng_stream_t *rng;
    int32_t max_x;
    int32_t count;
    int32_t n;
    int32_t x_lo;
    int32_t x_hi;
    int32_t mid_lo;
    int32_t mid_hi;
    int32_t retry_cap;
    int rc;

    if (sim == NULL || sim->world == NULL || sim->world->tile_type == NULL
        || sim->world->state == NULL
        || sim->m_cave_x == NULL || sim->m_cave_y == NULL
        || sim->m_cave_cap <= 0)
        return TR_WG_ERR_INVAL;

    world = sim->world;
    rng = &sim->gen_rand;
    max_x = world->width;
    if (max_x <= 0 || world->height <= 0)
        return TR_WG_ERR_INVAL;

    rc = tr_worldgen_clear_mcaves(sim);
    if (rc != TR_WG_OK)
        return rc;

    count = tr_f64_to_i32((double)max_x * 0.001);
    if (sim->identity.remix)
        count = tr_f64_to_i32((double)count * 1.5);

    x_lo = tr_f64_to_i32((double)max_x * 0.25);
    x_hi = tr_f64_to_i32((double)max_x * 0.75);
    mid_lo = max_x / 2 - 90;
    mid_hi = max_x / 2 + 90;
    retry_cap = max_x / 5;

    for (n = 0; n < count; n++) {
        int32_t retries = 0;
        int give_up = 0;
        int placed_ok = 0;
        int32_t x = tr_rng_next_range(rng, x_lo, x_hi, SITE_MC_X);
        int32_t y;

        while (!placed_ok) {
            int32_t k;

            placed_ok = 1;
            if (!sim->identity.remix) {
                while (x > mid_lo && x < mid_hi)
                    x = tr_rng_next_range(rng, x_lo, x_hi, SITE_MC_X);
            }

            for (k = 0; k < sim->num_mcaves; k++) {
                if (i32_abs(x - sim->m_cave_x[k]) < 100) {
                    retries++;
                    placed_ok = 0;
                    break;
                }
            }

            if (retries >= retry_cap) {
                give_up = 1;
                break;
            }
        }

        if (give_up)
            continue;

        for (y = 0; (double)y < sim->main_world_surface; y++) {
            int nearby = 0;

            if (!tile_in_world(world, x, y))
                return TR_WG_ERR_RANGE;
            if (!tile_active(world, x, y))
                continue;
            rc = sand_nearby(world, x, y, &nearby);
            if (rc != TR_WG_OK)
                return rc;
            if (nearby)
                give_up = 1;
            if (!give_up) {
                tr_worldgen_mountinater(sim, x, y);
                rc = tr_worldgen_append_mcave(sim, x, y);
                if (rc != TR_WG_OK)
                    return rc;
                break;
            }
        }
    }

    return TR_WG_OK;
}
