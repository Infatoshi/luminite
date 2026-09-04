#include "terraria/worldgen_pass_039_shimmer.h"

#include <stdint.h>

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/world.h"
#include "terraria/worldgen_structure_map.h"

enum {
    TR_P39_PAD = 50,
    TR_P39_Y_FLOOR = 250,
    TR_P39_Y_CAP_A = 330,
    TR_P39_Y_CAP_B = 100,
    TR_P39_Y_CAP_C = 30,
    TR_P39_RETRY_WIDE = 20000,
    TR_P39_EDGE = 200,
    TR_P39_SURF_PAD = 150,
    TR_P39_LAYER_PAD = 200,
    TR_P39_MIN_SPAN = 50,
    TR_P39_SURF_RETRY = 100,
    TR_P39_SURF_RETRY_EXTRA = 20,
    TR_P39_LAYER_RETRY = 20,
    TR_P39_PROTECT = 200,
    SITE_P39_Y = 3900,
    SITE_P39_X = 3901,
    SITE_P39_ANNIV_Y = 3902,
    SITE_P39_ANNIV_X = 3903,
    SITE_P39_WIDE_Y = 3904,
    SITE_P39_WIDE_X = 3905,
    SITE_P39_RETRY_Y = 3906,
    SITE_P39_RETRY_X = 3907
};

static int32_t cs_add(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a + (uint32_t)b);
}

static int32_t cs_sub(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a - (uint32_t)b);
}

static int32_t cs_mul(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a * (uint32_t)b);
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
    if (sim->identity.remix || sim->identity.drunk || sim->identity.dont_starve
        || sim->identity.not_the_bees
        || sim->identity.for_the_worthy || sim->identity.no_traps
        || sim->identity.zenith)
        return TR_WG_ERR_UNIMPLEMENTED;
    return TR_WG_OK;
}

static int next_range_or_throw(tr_rng_stream_t *rng, int32_t min_inclusive,
                               int32_t max_exclusive, uint32_t site,
                               int32_t *out)
{
    if (min_inclusive > max_exclusive)
        return TR_WG_ERR_RANGE;
    *out = tr_rng_next_range(rng, min_inclusive, max_exclusive, site);
    return TR_WG_OK;
}

static int conv_i32(double x, int32_t *out)
{
    if (!(x >= -2147483648.0 && x < 2147483648.0))
        return TR_WG_ERR_RANGE;
    *out = tr_f64_to_i32(x);
    return TR_WG_OK;
}

static int preflight_tables(const tr_worldgen_sim_t *sim)
{
    if (sim->tile_solid == NULL || sim->tile_solid_top == NULL)
        return TR_WG_ERR_INVAL;
    if (sim->tile_solid_len <= 1 || sim->tile_solid_top_len <= 1)
        return TR_WG_ERR_RANGE;
    return TR_WG_OK;
}

static int preflight_structures(const tr_worldgen_sim_t *sim)
{
    if (sim->structures == NULL || sim->structure_cap <= 0)
        return TR_WG_ERR_INVAL;
    if (sim->structure_count < 0)
        return TR_WG_ERR_INVAL;
    if (sim->protected_structures == NULL || sim->protected_structure_cap <= 0)
        return TR_WG_ERR_INVAL;
    if (sim->protected_structure_count < 0)
        return TR_WG_ERR_INVAL;
    return TR_WG_OK;
}

static int pick_x_by_dungeon(tr_worldgen_sim_t *sim, double lo_frac,
                             double hi_frac, uint32_t site, int32_t *out)
{
    int32_t max_x;
    int32_t lo;
    int32_t hi;
    int rc;

    max_x = sim->identity.max_tiles_x;
    if (sim->dungeon_side < 0) {
        rc = conv_i32((double)max_x * lo_frac, &lo);
        if (rc != TR_WG_OK)
            return rc;
        hi = cs_sub(max_x, TR_P39_EDGE);
        return next_range_or_throw(&sim->gen_rand, lo, hi, site, out);
    }
    rc = conv_i32((double)max_x * hi_frac, &hi);
    if (rc != TR_WG_OK)
        return rc;
    return next_range_or_throw(&sim->gen_rand, TR_P39_EDGE, hi, site, out);
}

int tr_worldgen_pass_039_shimmer(tr_worldgen_sim_t *sim)
{
    const tr_world_t *w;
    int32_t max_x;
    int32_t max_y;
    int32_t num702;
    int32_t num703;
    int32_t num704;
    int32_t num705;
    int32_t num706;
    int32_t num707;
    int32_t num708;
    int32_t num709;
    int32_t num710;
    int32_t surf_i;
    int32_t y_cap;
    int32_t tmp;
    int32_t made;
    tr_rect_i32_t area;
    int rc;

    rc = require_pass(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = require_standard_secret_flags(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = preflight_tables(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = preflight_structures(sim);
    if (rc != TR_WG_OK)
        return rc;
    w = sim->world;
    max_x = sim->identity.max_tiles_x;
    max_y = sim->identity.max_tiles_y;
    if (max_x > w->width || max_y > w->height)
        return TR_WG_ERR_RANGE;

    /* WorldGen.cs 9075-9115 pass lambda. */
    num702 = TR_P39_PAD;
    rc = conv_i32(sim->main_world_surface + sim->main_rock_layer, &tmp);
    if (rc != TR_WG_OK)
        return rc;
    num703 = cs_add(tmp / 2, num702);
    rc = conv_i32((double)cs_mul(cs_sub(max_y, TR_P39_Y_FLOOR), 2)
                      + sim->main_rock_layer,
                  &tmp);
    if (rc != TR_WG_OK)
        return rc;
    num704 = tmp / 3;
    y_cap = cs_sub(cs_sub(cs_sub(max_y, TR_P39_Y_CAP_A), TR_P39_Y_CAP_B),
                   TR_P39_Y_CAP_C);
    if (num704 > y_cap)
        num704 = y_cap;
    if (num704 <= num703)
        num704 = cs_add(num703, TR_P39_MIN_SPAN);
    rc = next_range_or_throw(&sim->gen_rand, num703, num704, SITE_P39_Y,
                             &num705);
    if (rc != TR_WG_OK)
        return rc;
    rc = pick_x_by_dungeon(sim, 0.89, 0.11, SITE_P39_X, &num706);
    if (rc != TR_WG_OK)
        return rc;
    rc = conv_i32(sim->main_world_surface, &surf_i);
    if (rc != TR_WG_OK)
        return rc;
    num707 = cs_add(surf_i, TR_P39_SURF_PAD);
    rc = conv_i32(sim->main_rock_layer + sim->main_world_surface
                      + (double)TR_P39_LAYER_PAD,
                  &tmp);
    if (rc != TR_WG_OK)
        return rc;
    num708 = tmp / 2;
    if (num708 <= num707)
        num708 = cs_add(num707, TR_P39_MIN_SPAN);
    /* WorldGen.cs 9092-9093. */
    if (sim->identity.tenth_anniversary) {
        rc = next_range_or_throw(&sim->gen_rand, num707, num708,
                                 SITE_P39_ANNIV_Y, &num705);
        if (rc != TR_WG_OK)
            return rc;
    }

    num709 = 0;
    rc = tr_worldgen_shimmer_make_biome(sim, num706, num705, &made);
    if (rc != TR_WG_OK)
        return rc;
    while (!made) {
        num709 = cs_add(num709, 1);
        if (sim->identity.tenth_anniversary && num709 < 10000) {
            /* WorldGen.cs 9098-9100. */
            rc = next_range_or_throw(&sim->gen_rand, num707, num708,
                                     SITE_P39_ANNIV_Y, &num705);
            if (rc != TR_WG_OK)
                return rc;
            rc = pick_x_by_dungeon(sim, 0.89, 0.11, SITE_P39_ANNIV_X, &num706);
            if (rc != TR_WG_OK)
                return rc;
        } else if (num709 > TR_P39_RETRY_WIDE) {
            rc = conv_i32(sim->main_world_surface, &surf_i);
            if (rc != TR_WG_OK)
                return rc;
            rc = next_range_or_throw(&sim->gen_rand,
                                     cs_add(cs_add(surf_i, TR_P39_SURF_RETRY),
                                            TR_P39_SURF_RETRY_EXTRA),
                                     num704, SITE_P39_WIDE_Y, &num705);
            if (rc != TR_WG_OK)
                return rc;
            rc = pick_x_by_dungeon(sim, 0.8, 0.2, SITE_P39_WIDE_X, &num706);
            if (rc != TR_WG_OK)
                return rc;
        } else {
            rc = conv_i32(sim->main_world_surface + sim->main_rock_layer, &tmp);
            if (rc != TR_WG_OK)
                return rc;
            rc = next_range_or_throw(&sim->gen_rand,
                                     cs_add(tmp / 2, TR_P39_LAYER_RETRY),
                                     num704, SITE_P39_RETRY_Y, &num705);
            if (rc != TR_WG_OK)
                return rc;
            rc = pick_x_by_dungeon(sim, 0.89, 0.11, SITE_P39_RETRY_X, &num706);
            if (rc != TR_WG_OK)
                return rc;
        }
        rc = tr_worldgen_shimmer_make_biome(sim, num706, num705, &made);
        if (rc != TR_WG_OK)
            return rc;
    }

    sim->shimmer_position.x = (double)num706;
    sim->shimmer_position.y = (double)num705;
    num710 = TR_P39_PROTECT;
    area.x = cs_sub(num706, num710 / 2);
    area.y = cs_sub(num705, num710 / 2);
    area.width = num710;
    area.height = num710;
    return tr_worldgen_add_protected_structure(sim, area, 0);
}
