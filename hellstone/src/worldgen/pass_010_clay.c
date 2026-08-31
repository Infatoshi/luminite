#include "terraria/worldgen_pass_010_clay.h"

#include <math.h>

#include "terraria/numeric.h"
#include "terraria/worldgen_terrain_runners.h"

enum {
    TR_TILE_DIRT = 0,
    TR_TILE_CLAY = 40,
    SITE_P10_X = 10000,
    SITE_P10_Y_LOW = 10001,
    SITE_P10_STR_LOW = 10002,
    SITE_P10_STEPS_LOW = 10003,
    SITE_P10_Y_REMIX = 10004,
    SITE_P10_STR_REMIX = 10005,
    SITE_P10_STEPS_REMIX = 10006,
    SITE_P10_Y_MID = 10007,
    SITE_P10_STR_MID = 10008,
    SITE_P10_STEPS_MID = 10009,
    SITE_P10_Y_HIGH = 10010,
    SITE_P10_STR_HIGH = 10011,
    SITE_P10_STEPS_HIGH = 10012
};

static int32_t cs_add(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a + (uint32_t)b);
}

static int32_t cs_mul(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a * (uint32_t)b);
}

static int range_throws(int32_t lo, int32_t hi)
{
    return lo > hi;
}

static int tile_active(const tr_world_t *world, int32_t x, int32_t y)
{
    return (world->state[tr_tile_id(world, x, y)].bits & TR_STATE_ACTIVE) != 0;
}

static int run_clay(tr_worldgen_sim_t *sim, int32_t x, int32_t y, int32_t strength,
                    int32_t steps)
{
    return tr_worldgen_tile_runner(sim, x, y, (double)strength, steps,
                                   TR_TILE_CLAY, false, 0.0, 0.0, false, true,
                                   -1);
}

int tr_worldgen_pass_clay(tr_worldgen_sim_t *sim)
{
    tr_world_t *world;
    tr_rng_stream_t *rng;
    int32_t max_x;
    int32_t max_y;
    int32_t area;
    int32_t y1_hi;
    int32_t y_remix_lo;
    int32_t y_remix_hi;
    int32_t y2_lo;
    int32_t y2_hi;
    int32_t y3_lo;
    int32_t y3_hi;
    int32_t n1;
    int32_t n_remix;
    int32_t n2;
    int32_t n3;
    int32_t i;
    int32_t x;
    double y_lim;
    int remix;
    int rc;

    if (sim == NULL || sim->world == NULL || sim->world->tile_type == NULL
        || sim->world->wall_type == NULL || sim->world->liquid == NULL
        || sim->world->visibility == NULL || sim->world->state == NULL)
        return TR_WG_ERR_INVAL;
    world = sim->world;
    max_x = world->width;
    max_y = world->height;
    if (max_x <= 0 || max_y <= 0)
        return TR_WG_ERR_INVAL;

    area = cs_mul(max_x, max_y);
    y1_hi = tr_f64_to_i32(sim->gen_world_surface_low);
    y_remix_lo = cs_add(tr_f64_to_i32(sim->gen_rock_layer), -25);
    y_remix_hi = cs_add(max_y, -350);
    y2_lo = tr_f64_to_i32(sim->gen_world_surface_low);
    y2_hi = cs_add(tr_f64_to_i32(sim->gen_world_surface_high), 1);
    y3_lo = tr_f64_to_i32(sim->gen_world_surface_high);
    y3_hi = cs_add(tr_f64_to_i32(sim->gen_rock_layer_high), 1);

    n1 = tr_f64_to_i32((double)area * 2E-05);
    n_remix = tr_f64_to_i32((double)area * 7E-05);
    n2 = tr_f64_to_i32((double)area * 5E-05);
    n3 = tr_f64_to_i32((double)area * 2E-05);

    remix = sim->identity.remix ? 1 : 0;

    if (n1 > 0 && range_throws(0, y1_hi))
        return TR_WG_ERR_RANGE;
    if (remix) {
        if (n_remix > 0 && range_throws(y_remix_lo, y_remix_hi))
            return TR_WG_ERR_RANGE;
    } else {
        if (n2 > 0 && range_throws(y2_lo, y2_hi))
            return TR_WG_ERR_RANGE;
        if (n3 > 0 && range_throws(y3_lo, y3_hi))
            return TR_WG_ERR_RANGE;
    }

    y_lim = sim->main_world_surface - 1.0;
    if (!isfinite(y_lim))
        return TR_WG_ERR_RANGE;
    if (y_lim > 1.0) {
        if (max_y < 5)
            return TR_WG_ERR_RANGE;
        if (y_lim > (double)max_y || y_lim > (double)(max_y - 4))
            return TR_WG_ERR_RANGE;
    }

    rng = &sim->gen_rand;

    for (i = 0; i < n1; i++) {
        int32_t rx = tr_rng_next_range(rng, 0, max_x, SITE_P10_X);
        int32_t ry = tr_rng_next_range(rng, 0, y1_hi, SITE_P10_Y_LOW);
        int32_t strength = tr_rng_next_range(rng, 4, 14, SITE_P10_STR_LOW);
        int32_t steps = tr_rng_next_range(rng, 10, 50, SITE_P10_STEPS_LOW);
        rc = run_clay(sim, rx, ry, strength, steps);
        if (rc != TR_WG_OK)
            return rc;
    }

    if (remix) {
        for (i = 0; i < n_remix; i++) {
            int32_t rx = tr_rng_next_range(rng, 0, max_x, SITE_P10_X);
            int32_t ry = tr_rng_next_range(rng, y_remix_lo, y_remix_hi,
                                           SITE_P10_Y_REMIX);
            int32_t strength = tr_rng_next_range(rng, 8, 15, SITE_P10_STR_REMIX);
            int32_t steps = tr_rng_next_range(rng, 5, 50, SITE_P10_STEPS_REMIX);
            rc = run_clay(sim, rx, ry, strength, steps);
            if (rc != TR_WG_OK)
                return rc;
        }
    } else {
        for (i = 0; i < n2; i++) {
            int32_t rx = tr_rng_next_range(rng, 0, max_x, SITE_P10_X);
            int32_t ry = tr_rng_next_range(rng, y2_lo, y2_hi, SITE_P10_Y_MID);
            int32_t strength = tr_rng_next_range(rng, 8, 14, SITE_P10_STR_MID);
            int32_t steps = tr_rng_next_range(rng, 15, 45, SITE_P10_STEPS_MID);
            rc = run_clay(sim, rx, ry, strength, steps);
            if (rc != TR_WG_OK)
                return rc;
        }
        for (i = 0; i < n3; i++) {
            int32_t rx = tr_rng_next_range(rng, 0, max_x, SITE_P10_X);
            int32_t ry = tr_rng_next_range(rng, y3_lo, y3_hi, SITE_P10_Y_HIGH);
            int32_t strength = tr_rng_next_range(rng, 8, 15, SITE_P10_STR_HIGH);
            int32_t steps = tr_rng_next_range(rng, 5, 50, SITE_P10_STEPS_HIGH);
            rc = run_clay(sim, rx, ry, strength, steps);
            if (rc != TR_WG_OK)
                return rc;
        }
    }

    for (x = 5; x < cs_add(max_x, -5); x++) {
        int32_t y;
        for (y = 1; (double)y < sim->main_world_surface - 1.0; y++) {
            int32_t y2;
            if (y < 0 || y >= max_y || x < 0 || x >= max_x)
                return TR_WG_ERR_RANGE;
            if (!tile_active(world, x, y))
                continue;
            for (y2 = y; y2 < cs_add(y, 5); y2++) {
                size_t id;
                if (y2 < 0 || y2 >= max_y)
                    return TR_WG_ERR_RANGE;
                id = tr_tile_id(world, x, y2);
                if (world->tile_type[id] == (uint16_t)TR_TILE_CLAY)
                    world->tile_type[id] = (uint16_t)TR_TILE_DIRT;
            }
            break;
        }
    }

    return TR_WG_OK;
}
