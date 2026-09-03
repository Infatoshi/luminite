#include "terraria/worldgen_pass_063_water_chests.h"

#include <stdint.h>

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_buried_chest.h"
#include "terraria/worldgen_queries.h"

enum {
    TR_P63_RETRY_CAP = 10000,
    SITE_P63_OCEAN_CONTAIN = 63001,
    SITE_P63_OCEAN_X       = 63002,
    SITE_P63_OCEAN_Y       = 63003,
    SITE_P63_CHEST_CONTAIN = 63004,
    SITE_P63_PASS1_X       = 63005,
    SITE_P63_PASS1_Y_INIT  = 63006,
    SITE_P63_PASS1_Y_LOOP  = 63007,
    SITE_P63_PASS2_X       = 63008,
    SITE_P63_PASS2_Y       = 63009
};

static int32_t cs_sub(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a - (uint32_t)b);
}

static int32_t cs_add(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a + (uint32_t)b);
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
    if (sim->identity.max_tiles_x > w->width
        || sim->identity.max_tiles_y > w->height)
        return TR_WG_ERR_RANGE;
    if (sim->chests == NULL)
        return TR_WG_ERR_INVAL;
    if (sim->tile_solid == NULL || sim->tile_solid_top == NULL)
        return TR_WG_ERR_INVAL;
    return TR_WG_OK;
}

static int require_standard_secret_flags(const tr_worldgen_sim_t *sim)
{
    if (sim->identity.remix || sim->identity.drunk || sim->identity.dont_starve
        || sim->identity.tenth_anniversary || sim->identity.not_the_bees
        || sim->identity.for_the_worthy || sim->identity.no_traps
        || sim->identity.zenith)
        return TR_WG_ERR_UNIMPLEMENTED;
    return TR_WG_OK;
}

static int conv_i32(double x, int32_t *out)
{
    if (!(x >= -2147483648.0 && x < 2147483648.0))
        return TR_WG_ERR_RANGE;
    *out = tr_f64_to_i32(x);
    return TR_WG_OK;
}

int tr_worldgen_pass_063_water_chests(tr_worldgen_sim_t *sim)
{
    /* WorldGen.cs 10390-10474: Pass "Water Chests". */
    static const int16_t k_ocean_cave_items[5] = {863, 186, 277, 187, 4404};
    const tr_world_t *w;
    int32_t max_x;
    int32_t max_y;
    int32_t underworld;
    int32_t surface_i;
    int32_t num518;
    int32_t num522;
    int32_t num524;
    double num523;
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
    if (max_x <= 100 || max_y <= 250)
        return TR_WG_ERR_RANGE;

    /* Main.UnderworldLayer => maxTilesY - 200, Main.cs:2751. */
    underworld = cs_sub(max_y, 200);
    if (underworld <= 50)
        return TR_WG_ERR_RANGE;

    rc = conv_i32(sim->main_world_surface, &surface_i);
    if (rc != TR_WG_OK)
        return rc;
    if (surface_i >= underworld || surface_i < 0)
        return TR_WG_ERR_RANGE;

    /* WorldGen.cs 10392-10420: Ocean cave treasure chests. */
    if (sim->num_ocean_cave_treasure < 0
        || sim->num_ocean_cave_treasure > TR_WG_OCEAN_CAVE_TREASURE_CAP)
        return TR_WG_ERR_RANGE;

    for (num518 = 0; num518 < sim->num_ocean_cave_treasure;
         num518 = cs_add(num518, 1)) {
        int32_t c_idx;
        int32_t contain;
        int flag28;
        double num519;

        /* WorldGen.cs 10393-10400: NextFromList(863, 186, 277, 187, 4404). */
        c_idx = tr_rng_next_max(&sim->gen_rand, 5, SITE_P63_OCEAN_CONTAIN);
        contain = (int32_t)k_ocean_cave_items[c_idx];

        flag28 = 0;
        num519 = 2.0;
        /* WorldGen.cs 10403: while (!flag28 && num519 < 50.0). */
        while (!flag28 && num519 < 50.0) {
            int32_t d_i;
            int32_t d_y;
            int32_t num520;
            int32_t num521;
            size_t tid;

            num519 += 0.1;
            d_i = (int32_t)num519;
            d_y = d_i / 2;

            /* WorldGen.cs 10405-10406: genRand.Next ranges. */
            num520 = tr_rng_next_range(
                &sim->gen_rand,
                cs_sub(sim->ocean_cave_treasure_x[num518], d_i),
                cs_add(cs_add(sim->ocean_cave_treasure_x[num518], d_i), 1),
                SITE_P63_OCEAN_X);
            num521 = tr_rng_next_range(
                &sim->gen_rand,
                cs_sub(sim->ocean_cave_treasure_y[num518], d_y),
                cs_add(cs_add(sim->ocean_cave_treasure_y[num518], d_y), 1),
                SITE_P63_OCEAN_Y);

            /* WorldGen.cs 10407: num520 ternary. */
            if (num520 >= max_x)
                num520 = (int32_t)((double)num520 + num519 / 2.0);
            else
                num520 = (int32_t)((double)num520 - num519 / 2.0);

            if (!tr_worldgen_tile_in_array(w, num520, num521))
                return TR_WG_ERR_RANGE;

            tid = tr_tile_id(w, num520, num521);
            /* WorldGen.cs 10408: Main.tile[num520, num521].liquid > 250 && ... */
            if (w->liquid[tid].amount > 250
                && ((w->liquid[tid].flags & TR_LIQUID_TYPE_MASK) == 0
                    || sim->identity.not_the_bees || sim->identity.remix)) {
                int placed = 0;

                rc = tr_worldgen_add_buried_chest(
                    sim, sim->chests, num520, num521, contain,
                    0, 17, 1, 0, &placed);
                if (rc != TR_WG_OK)
                    return rc;
                flag28 = (placed != 0);
            }
        }
    }

    /* WorldGen.cs 10421-10423: num522 and num523 scale factor. */
    num522 = 0;
    num523 = (double)max_x / 4200.0;

    /* WorldGen.cs 10423: for (int num524 = 0; (double)num524 < 9.0 * num523; num524++). */
    for (num524 = 0; (double)num524 < 9.0 * num523; num524 = cs_add(num524, 1)) {
        int32_t num525;
        int32_t max_value_8;
        int flag29;
        int32_t num526;

        num525 = 0;
        num522 = cs_add(num522, 1);
        max_value_8 = 10;
        if (sim->identity.tenth_anniversary)
            max_value_8 = 7;

        /* WorldGen.cs 10431: if (genRand.Next(maxValue8) == 0). */
        if (tr_rng_next_max(&sim->gen_rand, max_value_8,
                            SITE_P63_CHEST_CONTAIN) == 0) {
            num525 = 863;
        } else {
            /* WorldGen.cs 10434-10442. */
            switch (num522) {
            case 1:
                num525 = 186;
                break;
            case 2:
                num525 = 4404;
                break;
            case 3:
                num525 = 277;
                break;
            default:
                num525 = 187;
                num522 = 0;
                break;
            }
        }

        /* WorldGen.cs 10444-10456: First placement loop (y: 1 to UnderworldLayer). */
        flag29 = 0;
        num526 = 0;
        while (!flag29) {
            int32_t num527 = tr_rng_next_range(
                &sim->gen_rand, 50, cs_sub(max_x, 50), SITE_P63_PASS1_X);
            int32_t num528 = tr_rng_next_range(
                &sim->gen_rand, 1, underworld, SITE_P63_PASS1_Y_INIT);
            while (1) {
                size_t tid;
                int liquid_ok;

                if (!tr_worldgen_tile_in_array(w, num527, num528))
                    return TR_WG_ERR_RANGE;
                tid = tr_tile_id(w, num527, num528);
                liquid_ok = (w->liquid[tid].amount >= 250)
                    && ((w->liquid[tid].flags & TR_LIQUID_TYPE_MASK) == 0
                        || sim->identity.not_the_bees || sim->identity.remix);
                if (liquid_ok)
                    break;
                num527 = tr_rng_next_range(
                    &sim->gen_rand, 50, cs_sub(max_x, 50), SITE_P63_PASS1_X);
                num528 = tr_rng_next_range(
                    &sim->gen_rand, 50, underworld, SITE_P63_PASS1_Y_LOOP);
            }

            {
                int try_slope = (num527 < TR_WORLDGEN_BEACH_DISTANCE
                                 || num527 > cs_sub(max_x, TR_WORLDGEN_BEACH_DISTANCE))
                                    ? 1
                                    : 0;
                int placed = 0;

                rc = tr_worldgen_add_buried_chest(
                    sim, sim->chests, num527, num528, num525,
                    0, 17, try_slope, 0, &placed);
                if (rc != TR_WG_OK)
                    return rc;
                flag29 = (placed != 0);
            }
            num526 = cs_add(num526, 1);
            if (num526 > TR_P63_RETRY_CAP)
                break;
        }

        /* WorldGen.cs 10458-10471: Second placement loop (y: worldSurface to UnderworldLayer). */
        flag29 = 0;
        num526 = 0;
        while (!flag29) {
            int32_t num529 = tr_rng_next_range(
                &sim->gen_rand, 50, cs_sub(max_x, 50), SITE_P63_PASS2_X);
            int32_t num530 = tr_rng_next_range(
                &sim->gen_rand, surface_i, underworld, SITE_P63_PASS2_Y);
            while (1) {
                size_t tid;
                int liquid_ok;

                if (!tr_worldgen_tile_in_array(w, num529, num530))
                    return TR_WG_ERR_RANGE;
                tid = tr_tile_id(w, num529, num530);
                liquid_ok = (w->liquid[tid].amount >= 250)
                    && ((w->liquid[tid].flags & TR_LIQUID_TYPE_MASK) == 0
                        || sim->identity.not_the_bees);
                if (liquid_ok)
                    break;
                num529 = tr_rng_next_range(
                    &sim->gen_rand, 50, cs_sub(max_x, 50), SITE_P63_PASS2_X);
                num530 = tr_rng_next_range(
                    &sim->gen_rand, surface_i, underworld, SITE_P63_PASS2_Y);
            }

            {
                int try_slope = (num529 < TR_WORLDGEN_BEACH_DISTANCE
                                 || num529 > cs_sub(max_x, TR_WORLDGEN_BEACH_DISTANCE))
                                    ? 1
                                    : 0;
                int placed = 0;

                rc = tr_worldgen_add_buried_chest(
                    sim, sim->chests, num529, num530, num525,
                    0, 17, try_slope, 0, &placed);
                if (rc != TR_WG_OK)
                    return rc;
                flag29 = (placed != 0);
            }
            num526 = cs_add(num526, 1);
            if (num526 > TR_P63_RETRY_CAP)
                break;
        }
    }

    return TR_WG_OK;
}
