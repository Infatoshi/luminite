/* Registered pass 85: WorldGen "Dye Plants" lambda, WorldGen.cs 12256-12264.
 * Places dye plants via plantDye, then MatureTheHerbPlants and GrowGlowTulips.
 * Helpers: plantDye 52799-52914, MatureTheHerbPlants 31044-31065,
 * GrowGlowTulips 31011-31042, TryGrowingGlowTulip 54029-54049,
 * HasValidGroundForGlowTulipBelowSpot 54010-54027, NoNearbyGlowTulips 54051-54066. */

#include "terraria/worldgen_pass_085_dye_plants.h"

#include <stdbool.h>
#include <stdint.h>

#include "terraria/rng_stream.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_tile_core.h"

enum {
    TR_TILE_DYE_PLANTS = 227,
    TR_TILE_GLOW_TULIP = 656,
    TR_LIQUID_HONEY = 2,
    SITE_P85_X = 85000,
    SITE_P85_Y = 85001,
    SITE_P85_STYLE_GRASS = 85002,
    SITE_P85_STYLE_JUNGLE = 85003,
    SITE_P85_STYLE_UNDERGROUND_JUNGLE_1 = 85004,
    SITE_P85_STYLE_UNDERGROUND_JUNGLE_2 = 85005,
    SITE_P85_STYLE_UNDERGROUND_DIRT = 85006,
    SITE_P85_EXOTIC = 85007,
    SITE_P85_HERB_CHANCE = 85008,
    SITE_P85_HERB_GROW = 85009,
    SITE_P85_HERB_BLOOM_1 = 85010,
    SITE_P85_HERB_BLOOM_2 = 85011,
    SITE_P85_TULIP_SIDE = 85012,
    SITE_P85_TULIP_POS_X = 85013,
    SITE_P85_TULIP_POS_Y = 85014,
    SITE_P85_TULIP_X = 85015,
    SITE_P85_TULIP_Y = 85016
};

static int32_t cs_sub(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a - (uint32_t)b);
}

static int32_t cs_add(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a + (uint32_t)b);
}

/* Utils.Clamp<int>: compare to max first, then min. */
static int32_t cs_clamp_i32(int32_t value, int32_t min_v, int32_t max_v)
{
    if (value > max_v)
        return max_v;
    if (value < min_v)
        return min_v;
    return value;
}

static int in_array(const tr_world_t *w, int32_t x, int32_t y)
{
    return x >= 0 && x < w->width && y >= 0 && y < w->height;
}

static int active_at(const tr_world_t *w, size_t id)
{
    return (w->state[id].bits & TR_STATE_ACTIVE) != 0;
}

static int require_sim(const tr_worldgen_sim_t *sim)
{
    if (sim == NULL || sim->world == NULL || sim->tile_solid == NULL)
        return TR_WG_ERR_INVAL;
    return TR_WG_OK;
}

static int require_pass(const tr_worldgen_sim_t *sim)
{
    const tr_world_t *w;

    if (sim == NULL || sim->world == NULL || sim->tile_solid == NULL)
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
    if (sim->identity.remix || sim->identity.drunk || sim->identity.dont_starve
        || sim->identity.tenth_anniversary || sim->identity.not_the_bees
        || sim->identity.for_the_worthy || sim->identity.no_traps
        || sim->identity.zenith)
        return TR_WG_ERR_UNIMPLEMENTED;
    return TR_WG_OK;
}

static int dye_replaceable_above(int32_t t)
{
    /* WorldGen.cs 52809 and 52866. */
    return t == 3 || t == 51 || t == 61 || t == 73 || t == 74 || t == 184;
}

static int liquid_lava(const tr_world_t *w, size_t id)
{
    return (w->liquid[id].flags & TR_LIQUID_TYPE_MASK) == (uint8_t)TR_LIQUID_LAVA;
}

static int liquid_honey(const tr_world_t *w, size_t id)
{
    return (w->liquid[id].flags & TR_LIQUID_TYPE_MASK) == (uint8_t)TR_LIQUID_HONEY;
}

static int place_dye_style(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                           int32_t style)
{
    int rc;

    rc = tr_worldgen_place_tile(sim, x, y, TR_TILE_DYE_PLANTS, true, false, -1,
                                style);
    if (rc < 0)
        return rc;
    return TR_WG_OK;
}

/* WorldGen.cs 52799-52914 plantDye */
int tr_worldgen_plant_dye(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                          bool exotic_plant)
{
    tr_world_t *w;
    tr_rng_stream_t *rng;
    int32_t max_x;
    int32_t max_y;
    int32_t underworld_layer;
    int32_t num;
    size_t id;
    size_t id_up;
    int rc;

    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;

    w = sim->world;
    max_x = sim->identity.max_tiles_x;
    max_y = sim->identity.max_tiles_y;
    if (!in_array(w, i, j))
        return TR_WG_OK;

    /* WorldGen.cs 52801-52803. */
    id = tr_tile_id(w, i, j);
    if (!active_at(w, id) || i < 95 || i > cs_sub(max_x, 95) || j < 95
        || j > cs_sub(max_y, 95))
        return TR_WG_OK;

    rng = sim->gen ? &sim->gen_rand : &sim->main_rand;
    num = exotic_plant ? 240 : 90;
    underworld_layer = cs_sub(max_y, 200);

    /* WorldGen.cs 52809-52861 surface (or remix). */
    if ((double)j < sim->main_world_surface || sim->identity.remix) {
        if (!in_array(w, i, j - 1))
            return TR_WG_OK;
        id_up = tr_tile_id(w, i, j - 1);
        if (!active_at(w, id_up)
            || dye_replaceable_above((int32_t)w->tile_type[id_up])) {
            int32_t num2 = cs_clamp_i32(cs_sub(i, num), 1, cs_sub(max_x, 2));
            int32_t num3 = cs_clamp_i32(cs_add(i, num), 1, cs_sub(max_x, 2));
            int32_t num4 = cs_clamp_i32(cs_sub(j, num), 1, cs_sub(max_y, 2));
            int32_t num5 = cs_clamp_i32(cs_add(j, num), 1, cs_sub(max_y, 2));
            int32_t k, l;

            for (k = num2; k < num3; k++) {
                for (l = num4; l < num5; l++) {
                    size_t kid;

                    if (!in_array(w, k, l))
                        continue;
                    kid = tr_tile_id(w, k, l);
                    if (active_at(w, kid)
                        && w->tile_type[kid] == TR_TILE_DYE_PLANTS) {
                        int16_t fx = w->state[kid].frame_x;

                        if ((!exotic_plant || fx >= 272)
                            && (exotic_plant || fx < 272))
                            return TR_WG_OK;
                    }
                }
            }

            if (exotic_plant) {
                int32_t type = (int32_t)w->tile_type[id];
                int flag = tr_tile_sets_conversion_grass(type)
                    || tr_tile_sets_conversion_moss(type) || type == 0;

                if (w->liquid[id_up].amount > 0
                    && (liquid_lava(w, id_up) || liquid_honey(w, id_up)))
                    flag = 0;
                if (flag) {
                    int32_t ex_style = tr_rng_next_range(&sim->gen_rand, 8, 12,
                                                         SITE_P85_EXOTIC);

                    rc = place_dye_style(sim, i, j - 1, ex_style);
                    if (rc != TR_WG_OK)
                        return rc;
                }
            } else if (w->tile_type[id] == 2 || w->tile_type[id] == 109) {
                int32_t st = (tr_rng_next_max(rng, 4, SITE_P85_STYLE_GRASS) == 0)
                    ? 4 : 3;

                rc = place_dye_style(sim, i, j - 1, st);
                if (rc != TR_WG_OK)
                    return rc;
            } else if (w->tile_type[id] == 60) {
                int32_t st = (tr_rng_next_max(rng, 2, SITE_P85_STYLE_JUNGLE) == 0)
                    ? 2 : 4;

                rc = place_dye_style(sim, i, j - 1, st);
                if (rc != TR_WG_OK)
                    return rc;
            } else if (w->tile_type[id] == 53 && w->liquid[id_up].amount == 255
                       && in_array(w, i, j - 2)
                       && w->liquid[tr_tile_id(w, i, j - 2)].amount == 255) {
                rc = place_dye_style(sim, i, j - 1, 2);
                if (rc != TR_WG_OK)
                    return rc;
            } else if (w->tile_type[id] == 80 && in_array(w, i - 1, j - 1)
                       && in_array(w, i + 1, j - 1)
                       && !active_at(w, tr_tile_id(w, i - 1, j - 1))
                       && !active_at(w, tr_tile_id(w, i + 1, j - 1))) {
                /* WorldGen.cs 52846-52859 try/catch around the sand scan. */
                int flag2 = 1;
                int32_t m, n;

                for (m = cs_sub(i, 5); m <= cs_add(i, 5); m++) {
                    for (n = cs_sub(j, 5); n <= cs_add(j, 15); n++) {
                        if (!in_array(w, m, n))
                            continue;
                        {
                            size_t mid = tr_tile_id(w, m, n);

                            if (active_at(w, mid)
                                && (w->tile_type[mid] == 112
                                    || w->tile_type[mid] == 234))
                                flag2 = 0;
                        }
                    }
                }
                if (flag2) {
                    rc = place_dye_style(sim, i, j - 1, 6);
                    if (rc != TR_WG_OK)
                        return rc;
                }
            }
        }
    }

    /* WorldGen.cs 52863. */
    if ((!((double)j >= sim->main_world_surface) && !sim->identity.remix)
        || j >= underworld_layer)
        return TR_WG_OK;

    /* WorldGen.cs 52866-52900 underground floor. */
    if (!in_array(w, i, j - 1))
        return TR_WG_OK;
    id_up = tr_tile_id(w, i, j - 1);
    if (!active_at(w, id_up)
        || dye_replaceable_above((int32_t)w->tile_type[id_up])) {
        int32_t num6 = cs_clamp_i32(cs_sub(i, num), 1, cs_sub(max_x, 2));
        int32_t num7 = cs_clamp_i32(cs_add(i, num), 1, cs_sub(max_x, 2));
        int32_t num8 = cs_clamp_i32(cs_sub(j, num), 1, cs_sub(max_y, 2));
        int32_t num9 = cs_clamp_i32(cs_add(j, num), 1, cs_sub(max_y, 2));
        int32_t num10, num11;

        for (num10 = num6; num10 < num7; num10++) {
            for (num11 = num8; num11 < num9; num11++) {
                size_t nid;

                if (!in_array(w, num10, num11))
                    continue;
                nid = tr_tile_id(w, num10, num11);
                if (active_at(w, nid)
                    && w->tile_type[nid] == TR_TILE_DYE_PLANTS) {
                    int16_t fx = w->state[nid].frame_x;

                    if ((!exotic_plant || fx >= 272)
                        && (exotic_plant || fx < 272))
                        return TR_WG_OK;
                }
            }
        }

        if (exotic_plant) {
            int32_t type2 = (int32_t)w->tile_type[id];

            if (tr_tile_sets_conversion_grass(type2)
                || tr_tile_sets_conversion_moss(type2) || type2 == 0) {
                int32_t ex_style = tr_rng_next_range(&sim->gen_rand, 8, 12,
                                                     SITE_P85_EXOTIC);

                rc = place_dye_style(sim, i, j - 1, ex_style);
                if (rc != TR_WG_OK)
                    return rc;
            }
        } else if (w->tile_type[id] == 60) {
            if (tr_rng_next_max(rng, 2, SITE_P85_STYLE_UNDERGROUND_JUNGLE_1)
                == 0) {
                rc = place_dye_style(sim, i, j - 1, 2);
            } else if (tr_rng_next_max(rng, 2,
                                       SITE_P85_STYLE_UNDERGROUND_JUNGLE_2)
                       == 0) {
                rc = place_dye_style(sim, i, j - 1, 0);
            } else {
                rc = place_dye_style(sim, i, j - 1, 1);
            }
            if (rc != TR_WG_OK)
                return rc;
        } else if (w->tile_type[id] == 0 || w->tile_type[id] == 1
                   || w->tile_type[id] == 59) {
            int32_t st = (tr_rng_next_max(rng, 2,
                                          SITE_P85_STYLE_UNDERGROUND_DIRT) == 0)
                ? 0 : 1;

            rc = place_dye_style(sim, i, j - 1, st);
            if (rc != TR_WG_OK)
                return rc;
        } else if (w->liquid[id_up].amount == 255 && in_array(w, i, j - 2)
                   && w->liquid[tr_tile_id(w, i, j - 2)].amount == 255) {
            rc = place_dye_style(sim, i, j - 1, 5);
            if (rc != TR_WG_OK)
                return rc;
        }
    }

    /* WorldGen.cs 52902-52914 ceiling. */
    if (!in_array(w, i, j + 1))
        return TR_WG_OK;
    if (active_at(w, tr_tile_id(w, i, j + 1)) || exotic_plant)
        return TR_WG_OK;

    {
        int32_t num12, num13;

        for (num12 = cs_sub(i, num); num12 < cs_add(i, num); num12++) {
            for (num13 = cs_sub(j, num); num13 < cs_add(j, num); num13++) {
                if (!in_array(w, num12, num13))
                    continue;
                {
                    size_t cid = tr_tile_id(w, num12, num13);

                    if (active_at(w, cid)
                        && w->tile_type[cid] == TR_TILE_DYE_PLANTS)
                        return TR_WG_OK;
                }
            }
        }
    }

    if (w->tile_type[id] == 0) {
        rc = place_dye_style(sim, i, j + 1, 7);
        if (rc != TR_WG_OK)
            return rc;
    }
    return TR_WG_OK;
}

/* WorldGen.cs 31044-31065 MatureTheHerbPlants */
static int mature_the_herb_plants(tr_worldgen_sim_t *sim)
{
    tr_world_t *w = sim->world;
    int32_t max_x = sim->identity.max_tiles_x;
    int32_t max_y = sim->identity.max_tiles_y;
    int32_t i, j;

    for (i = 10; i < cs_sub(max_x, 10); i++) {
        for (j = 10; j < cs_sub(max_y, 10); j++) {
            size_t id = tr_tile_id(w, i, j);
            size_t id_dn = tr_tile_id(w, i, cs_add(j, 1));
            int solid;

            if ((double)j > sim->main_rock_layer
                && (w->tile_type[id_dn] == 59 || w->tile_type[id_dn] == 0)) {
                solid = tr_worldgen_solid_tile(sim, i, cs_add(j, 1), 0);
                if (solid < 0)
                    return solid;
                if (solid && !active_at(w, id) && w->liquid[id].amount == 0
                    && tr_rng_next_max(&sim->gen_rand, 25,
                                       SITE_P85_HERB_CHANCE) == 0) {
                    w->state[id].bits |= TR_STATE_ACTIVE;
                    w->tile_type[id] = 82;
                    w->state[id].frame_x = 36;
                    w->state[id].frame_y = 0;
                }
            }

            if (w->tile_type[id] == 82
                && tr_rng_next_max(&sim->gen_rand, 3, SITE_P85_HERB_GROW)
                    == 0) {
                w->tile_type[id] = 83;
                if (w->state[id].frame_x == 36
                    && tr_rng_next_max(&sim->gen_rand, 2,
                                       SITE_P85_HERB_BLOOM_1) == 0)
                    w->tile_type[id] = 84;
                if (w->state[id].frame_x == 108
                    && tr_rng_next_max(&sim->gen_rand, 3,
                                       SITE_P85_HERB_BLOOM_2) == 0)
                    w->tile_type[id] = 84;
            }
        }
    }
    return TR_WG_OK;
}

/* WorldGen.cs 54010-54027 HasValidGroundForGlowTulipBelowSpot */
static int has_valid_ground_for_glow_tulip_below_spot(tr_worldgen_sim_t *sim,
                                                     int32_t x, int32_t y)
{
    tr_world_t *w = sim->world;
    int32_t max_x = sim->identity.max_tiles_x;
    int32_t max_y = sim->identity.max_tiles_y;
    size_t id_dn;
    int32_t type;
    int allow;

    if (x < 2 || x >= cs_sub(max_x, 2) || y < 2 || y >= cs_sub(max_y, 2))
        return 0;
    if (!in_array(w, x, cs_add(y, 1)))
        return 0;
    id_dn = tr_tile_id(w, x, cs_add(y, 1));
    if (!active_at(w, id_dn))
        return 0;
    type = (int32_t)w->tile_type[id_dn];
    if (type != 0 && type != 70 && type != 633 && type != 59 && type != 225
        && !tr_tile_sets_conversion_grass(type)
        && !tr_tile_sets_conversion_stone(type)
        && !tr_tile_sets_main_tile_moss(type))
        return 0;
    allow = tr_worldgen_solid_tile_allow_bottom_slope(sim, x, cs_add(y, 1));
    if (allow < 0)
        return allow;
    return allow > 0;
}

/* WorldGen.cs 54051-54066 NoNearbyGlowTulips */
static int no_nearby_glow_tulips(const tr_world_t *w, int32_t max_x,
                                 int32_t max_y, int32_t i, int32_t j)
{
    int32_t num = cs_clamp_i32(cs_sub(i, 120), 10, cs_sub(max_x, 11));
    int32_t num2 = cs_clamp_i32(cs_add(i, 120), 10, cs_sub(max_x, 11));
    int32_t num3 = cs_clamp_i32(cs_sub(j, 120), 10, cs_sub(max_y, 11));
    int32_t num4 = cs_clamp_i32(cs_add(j, 120), 10, cs_sub(max_y, 11));
    int32_t k, l;

    for (k = num; k <= num2; k++) {
        for (l = num3; l <= num4; l++) {
            size_t id;

            if (!in_array(w, k, l))
                continue;
            id = tr_tile_id(w, k, l);
            if (active_at(w, id) && w->tile_type[id] == TR_TILE_GLOW_TULIP)
                return 0;
        }
    }
    return 1;
}

/* WorldGen.cs 54029-54049 TryGrowingGlowTulip. 1 placed, 0 miss, <0 error. */
static int try_growing_glow_tulip(tr_worldgen_sim_t *sim, int32_t i, int32_t j)
{
    tr_world_t *w = sim->world;
    int32_t max_x = sim->identity.max_tiles_x;
    int32_t max_y = sim->identity.max_tiles_y;
    int k;

    for (k = 0; k < 5; k++) {
        int32_t x_lo = (cs_sub(i, 10) > 10) ? cs_sub(i, 10) : 10;
        int32_t x_hi = (cs_add(i, 10) < cs_sub(max_x, 10)) ? cs_add(i, 10)
                                                           : cs_sub(max_x, 10);
        int32_t y_lo = (cs_sub(j, 10) > 10) ? cs_sub(j, 10) : 10;
        int32_t y_hi = (cs_add(j, 10) < cs_sub(max_y, 10)) ? cs_add(j, 10)
                                                           : cs_sub(max_y, 10);
        int32_t num2 = tr_rng_next_range(&sim->gen_rand, x_lo, x_hi,
                                         SITE_P85_TULIP_X);
        int32_t num3 = tr_rng_next_range(&sim->gen_rand, y_lo, y_hi,
                                         SITE_P85_TULIP_Y);
        int ground;
        int rc;

        ground = has_valid_ground_for_glow_tulip_below_spot(sim, num2, num3);
        if (ground < 0)
            return ground;
        if (!ground || !no_nearby_glow_tulips(w, max_x, max_y, num2, num3))
            continue;

        rc = tr_worldgen_place_tile(sim, num2, num3, TR_TILE_GLOW_TULIP, true,
                                    false, -1, 0);
        if (rc < 0)
            return rc;
        {
            size_t id = tr_tile_id(w, num2, num3);

            if (active_at(w, id) && w->tile_type[id] == TR_TILE_GLOW_TULIP)
                return 1;
        }
    }
    return 0;
}

/* WorldGen.cs 31011-31042 GrowGlowTulips */
static int grow_glow_tulips(tr_worldgen_sim_t *sim)
{
    int32_t max_x = sim->identity.max_tiles_x;
    int32_t max_y = sim->identity.max_tiles_y;
    int32_t num = (max_x > 4200) ? ((max_x <= 6400) ? 1 : 2) : 0;
    int32_t num2 = 100;
    int32_t num3 = 300;
    int32_t num4;
    int32_t num5;
    int32_t num6;
    int32_t num7;

    switch (num) {
    case 1:
        num4 = 4;
        break;
    case 2:
        num4 = 6;
        break;
    default:
        num4 = 2;
        break;
    }

    num5 = 0;
    num6 = 10000;
    num7 = (int32_t)((double)num6 * 0.75);
    while (num5 < num4) {
        int32_t i;
        int32_t j;
        int32_t y_hi;
        int placed;

        num6--;
        if (num6 <= 0)
            break;

        if (num5 >= num4 / 2
            && (num6 <= num7
                || tr_rng_next_max(&sim->gen_rand, 2, SITE_P85_TULIP_SIDE)
                    != 0)) {
            i = tr_rng_next_range(&sim->gen_rand, cs_sub(max_x, num3),
                                  cs_sub(max_x, num2), SITE_P85_TULIP_POS_X);
        } else {
            i = tr_rng_next_range(&sim->gen_rand, num2, num3,
                                  SITE_P85_TULIP_POS_X);
        }

        y_hi = (!sim->identity.remix) ? cs_sub(max_y, 200) : cs_sub(max_y, 350);
        j = tr_rng_next_range(&sim->gen_rand, (int32_t)sim->main_world_surface,
                              y_hi, SITE_P85_TULIP_POS_Y);

        placed = try_growing_glow_tulip(sim, i, j);
        if (placed < 0)
            return placed;
        if (placed)
            num5++;
    }
    return TR_WG_OK;
}

int tr_worldgen_pass_085_dye_plants(tr_worldgen_sim_t *sim)
{
    int32_t max_x;
    int32_t max_y;
    int32_t underworld_layer;
    int32_t num275;
    int rc;

    rc = require_pass(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = require_standard_secret_flags(sim);
    if (rc != TR_WG_OK)
        return rc;

    max_x = sim->identity.max_tiles_x;
    max_y = sim->identity.max_tiles_y;
    if (max_x > sim->world->width || max_y > sim->world->height)
        return TR_WG_ERR_RANGE;

    underworld_layer = cs_sub(max_y, 200);

    /* WorldGen.cs 12258-12260 */
    for (num275 = 0; num275 < max_x; num275++) {
        int32_t i = tr_rng_next_range(&sim->gen_rand, 100, cs_sub(max_x, 100),
                                      SITE_P85_X);
        int32_t j = tr_rng_next_range(&sim->gen_rand, 100, underworld_layer,
                                      SITE_P85_Y);

        rc = tr_worldgen_plant_dye(sim, i, j, false);
        if (rc != TR_WG_OK)
            return rc;
    }

    rc = mature_the_herb_plants(sim);
    if (rc != TR_WG_OK)
        return rc;
    return grow_glow_tulips(sim);
}
