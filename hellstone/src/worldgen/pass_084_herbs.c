#include "terraria/worldgen_pass_084_herbs.h"

#include <stdint.h>

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_queries.h"
#include "terraria/worldgen_tile_core.h"

enum {
    SITE_P84_X = 8400,
    SITE_P84_DEPTH_CHOICE = 8401,
    SITE_P84_DEPTH_CHOICE_SUB = 8402,
    SITE_P84_Y = 8403
};

static int32_t cs_add(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a + (uint32_t)b);
}

static int32_t cs_sub(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a - (uint32_t)b);
}

static inline int32_t cs_clamp(int32_t value, int32_t min, int32_t max)
{
    if (value < min)
        return min;
    if (value > max)
        return max;
    return value;
}

static int require_pass(const tr_worldgen_sim_t *sim)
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
    if (sim->identity.max_tiles_x <= 0 || sim->identity.max_tiles_y <= 0)
        return TR_WG_ERR_INVAL;
    return TR_WG_OK;
}

static int require_standard_secret_flags(const tr_worldgen_sim_t *sim)
{
    /* WorldGen.cs 12246-12247: remixWorldGen multiplies iterations by 5.
     * WorldGen.cs 31165: remixWorldGen changes Y range. Fail closed. */
    if (sim->identity.remix || sim->identity.drunk || sim->identity.dont_starve
        || sim->identity.tenth_anniversary || sim->identity.not_the_bees
        || sim->identity.for_the_worthy || sim->identity.no_traps
        || sim->identity.zenith)
        return TR_WG_ERR_UNIMPLEMENTED;
    return TR_WG_OK;
}

/* WorldGen.cs 31161-31211 PlantAlch */
static int plant_alch(tr_worldgen_sim_t *sim)
{
    tr_world_t *w = sim->world;
    int32_t max_x = sim->identity.max_tiles_x;
    int32_t max_y = sim->identity.max_tiles_y;
    int32_t num;
    int32_t num2;
    int32_t y_limit;
    size_t id_landing;
    size_t id_above;
    int32_t num3;
    int32_t num4;
    int32_t num5;
    int32_t num6, num7, num8, num9;
    int32_t i, j;
    uint16_t landing_type;
    int rc;

    /* WorldGen.cs 31163: genRand.Next(20, Main.maxTilesX - 20) */
    num = tr_rng_next_range(&sim->gen_rand, 20, cs_sub(max_x, 20), SITE_P84_X);

    /* WorldGen.cs 31165: non-remix depth choice */
    if (tr_rng_next_max(&sim->gen_rand, 40, SITE_P84_DEPTH_CHOICE) == 0) {
        int32_t y_start = (int32_t)(sim->main_rock_layer + (double)max_y) / 2;
        num2 = tr_rng_next_range(&sim->gen_rand, y_start, cs_sub(max_y, 20),
                                 SITE_P84_Y);
    } else {
        if (tr_rng_next_max(&sim->gen_rand, 10, SITE_P84_DEPTH_CHOICE_SUB) != 0) {
            int32_t y_start = (int32_t)sim->main_world_surface;
            num2 = tr_rng_next_range(&sim->gen_rand, y_start, cs_sub(max_y, 20),
                                     SITE_P84_Y);
        } else {
            num2 = tr_rng_next_range(&sim->gen_rand, 20, cs_sub(max_y, 20),
                                     SITE_P84_Y);
        }
    }

    /* WorldGen.cs 31165: for (; num2 < Main.maxTilesY - 20 && !Main.tile[num, num2].active(); num2++) */
    y_limit = cs_sub(max_y, 20);
    for (; num2 < y_limit; num2 = cs_add(num2, 1)) {
        size_t id = tr_tile_id(w, num, num2);
        if ((w->state[id].bits & TR_STATE_ACTIVE) != 0)
            break;
    }

    id_landing = tr_tile_id(w, num, num2);
    id_above = tr_tile_id(w, num, cs_sub(num2, 1));

    /* WorldGen.cs 31168: !Main.tile[num, num2].nactive() || Main.tile[num, num2 - 1].active() || Main.tile[num, num2 - 1].liquid != 0 */
    if ((w->state[id_landing].bits & TR_STATE_ACTIVE) == 0
        || (w->state[id_landing].bits & TR_STATE_ACTUATED) != 0)
        return TR_WG_OK;

    if ((w->state[id_above].bits & TR_STATE_ACTIVE) != 0)
        return TR_WG_OK;

    if (w->liquid[id_above].amount != 0)
        return TR_WG_OK;

    /* WorldGen.cs 31171-31175: search radius and herb density */
    num3 = 15;
    num4 = 5;
    num5 = 0;
    num3 = (int32_t)((double)num3 * ((double)max_x / 4200.0));
    num6 = cs_clamp(cs_sub(num, num3), 4, cs_sub(max_x, 4));
    num7 = cs_clamp(cs_add(num, num3), 4, cs_sub(max_x, 4));
    num8 = cs_clamp(cs_sub(num2, num3), 4, cs_sub(max_y, 4));
    num9 = cs_clamp(cs_add(num2, num3), 4, cs_sub(max_y, 4));

    /* WorldGen.cs 31179-31184: count nearby herbs */
    for (i = num6; i <= num7; i = cs_add(i, 1)) {
        for (j = num8; j <= num9; j = cs_add(j, 1)) {
            size_t id = tr_tile_id(w, i, j);
            if (tr_tile_sets_main_tile_alch((int32_t)w->tile_type[id]))
                num5++;
        }
    }

    /* WorldGen.cs 31186-31207: style by ground tile type */
    if (num5 < num4) {
        landing_type = w->tile_type[id_landing];

        if (landing_type == 2 || landing_type == 109) {
            rc = tr_worldgen_place_alch(sim, num, cs_sub(num2, 1), 0);
            if (rc < 0)
                return rc;
        }

        if (landing_type == 60) {
            rc = tr_worldgen_place_alch(sim, num, cs_sub(num2, 1), 1);
            if (rc < 0)
                return rc;
        }

        if (landing_type == 0 || landing_type == 59) {
            rc = tr_worldgen_place_alch(sim, num, cs_sub(num2, 1), 2);
            if (rc < 0)
                return rc;
        }

        if (landing_type == 23 || landing_type == 661 || landing_type == 25
            || landing_type == 203 || landing_type == 199 || landing_type == 662) {
            rc = tr_worldgen_place_alch(sim, num, cs_sub(num2, 1), 3);
            if (rc < 0)
                return rc;
        }

        if ((landing_type == 53 || landing_type == 116)
            && num >= TR_WORLDGEN_BEACH_DISTANCE
            && num <= cs_sub(max_x, TR_WORLDGEN_BEACH_DISTANCE)) {
            rc = tr_worldgen_place_alch(sim, num, cs_sub(num2, 1), 4);
            if (rc < 0)
                return rc;
        }

        if (landing_type == 57 || landing_type == 633) {
            rc = tr_worldgen_place_alch(sim, num, cs_sub(num2, 1), 5);
            if (rc < 0)
                return rc;
        }

        if (landing_type == 147 || landing_type == 163 || landing_type == 164
            || landing_type == 161 || landing_type == 200) {
            rc = tr_worldgen_place_alch(sim, num, cs_sub(num2, 1), 6);
            if (rc < 0)
                return rc;
        }
    }

    return TR_WG_OK;
}

/* WorldGen.cs 12244-12254 Pass 84 "Herbs" */
int tr_worldgen_pass_084_herbs(tr_worldgen_sim_t *sim)
{
    const tr_world_t *w;
    int32_t max_x;
    int32_t max_y;
    double num276;
    int32_t num277;
    int rc;

    rc = require_pass(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = require_standard_secret_flags(sim);
    if (rc != TR_WG_OK)
        return rc;

    w = sim->world;
    max_x = sim->identity.max_tiles_x;
    max_y = sim->identity.max_tiles_y;
    if (max_x > w->width || max_y > w->height)
        return TR_WG_ERR_RANGE;
    if (w->width != max_x || w->height != max_y)
        return TR_WG_ERR_RANGE;

    /* WorldGen.cs 12245: double num276 = (double)Main.maxTilesX * 1.7; */
    num276 = (double)max_x * 1.7;

    for (num277 = 0; (double)num277 < num276; num277 = cs_add(num277, 1)) {
        rc = plant_alch(sim);
        if (rc != TR_WG_OK)
            return rc;
    }

    return TR_WG_OK;
}
