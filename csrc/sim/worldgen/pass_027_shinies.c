#include "terraria/worldgen_pass_027_shinies.h"

#include <math.h>
#include <stdint.h>

#include "terraria/numeric.h"
#include "terraria/worldgen_terrain_runners.h"

enum {
    TR_TILE_COPPER = 7,
    TR_TILE_TIN = 166,
    TR_TILE_IRON = 6,
    TR_TILE_LEAD = 167,
    TR_TILE_SILVER = 9,
    TR_TILE_TUNGSTEN = 168,
    TR_TILE_GOLD = 8,
    TR_TILE_PLATINUM = 169,
    TR_TILE_DEMONITE = 22,
    TR_TILE_CRIMTANE = 204,
    SITE_P27_DRUNK = 27000,
    SITE_P27_X = 27001,
    SITE_P27_Y_CU1 = 27002,
    SITE_P27_STR_CU1 = 27003,
    SITE_P27_STEPS_CU1 = 27004,
    SITE_P27_Y_CU2 = 27005,
    SITE_P27_STR_CU2 = 27006,
    SITE_P27_STEPS_CU2 = 27007,
    SITE_P27_Y_CU3 = 27008,
    SITE_P27_STR_CU3 = 27009,
    SITE_P27_STEPS_CU3 = 27010,
    SITE_P27_Y_FE1 = 27011,
    SITE_P27_STR_FE1 = 27012,
    SITE_P27_STEPS_FE1 = 27013,
    SITE_P27_Y_FE2 = 27014,
    SITE_P27_STR_FE2 = 27015,
    SITE_P27_STEPS_FE2 = 27016,
    SITE_P27_Y_FE3 = 27017,
    SITE_P27_STR_FE3 = 27018,
    SITE_P27_STEPS_FE3 = 27019,
    SITE_P27_Y_AG1 = 27020,
    SITE_P27_STR_AG1 = 27021,
    SITE_P27_STEPS_AG1 = 27022,
    SITE_P27_Y_AG2 = 27023,
    SITE_P27_STR_AG2 = 27024,
    SITE_P27_STEPS_AG2 = 27025,
    SITE_P27_Y_AG3 = 27026,
    SITE_P27_STR_AG3 = 27027,
    SITE_P27_STEPS_AG3 = 27028,
    SITE_P27_Y_AU1 = 27029,
    SITE_P27_STR_AU1 = 27030,
    SITE_P27_STEPS_AU1 = 27031,
    SITE_P27_Y_AU2 = 27032,
    SITE_P27_STR_AU2 = 27033,
    SITE_P27_STEPS_AU2 = 27034,
    SITE_P27_Y_DRUNK_EVIL = 27035,
    SITE_P27_STR_DRUNK_EVIL = 27036,
    SITE_P27_STEPS_DRUNK_EVIL = 27037,
    SITE_P27_Y_EVIL = 27038,
    SITE_P27_STR_EVIL = 27039,
    SITE_P27_STEPS_EVIL = 27040
};

static int32_t i32_add(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a + (uint32_t)b);
}

static int32_t i32_mul(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a * (uint32_t)b);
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

static int conv_i32(double x, int32_t *out)
{
    if (out == NULL || !isfinite(x))
        return 0;
    if (x >= 2147483648.0 || x < -2147483648.0)
        return 0;
    *out = tr_f64_to_i32(x);
    return 1;
}

static int range_ok(int32_t min_inclusive, int32_t max_exclusive)
{
    int64_t span;

    if (min_inclusive > max_exclusive)
        return 0;
    span = (int64_t)max_exclusive - (int64_t)min_inclusive;
    if (span > (int64_t)INT32_MAX)
        return 0;
    return 1;
}

static int need_range(int32_t count, int32_t lo, int32_t hi)
{
    if (count <= 0)
        return TR_WG_OK;
    if (!range_ok(lo, hi))
        return TR_WG_ERR_RANGE;
    return TR_WG_OK;
}

static int32_t count_mul(int32_t area, double factor)
{
    return tr_f64_to_i32((double)area * factor);
}

static int ore_patches(tr_worldgen_sim_t *sim, int32_t count, int32_t y_lo,
                       int32_t y_hi, int32_t str_lo, int32_t str_hi,
                       int32_t steps_lo, int32_t steps_hi, int32_t *ore,
                       int32_t ore_a, int32_t ore_b, uint32_t site_y,
                       uint32_t site_str, uint32_t site_steps)
{
    tr_rng_stream_t *rng = &sim->gen_rand;
    int32_t max_x = sim->world->width;
    int32_t n;
    int drunk = sim->identity.drunk ? 1 : 0;

    for (n = 0; n < count; n++) {
        int32_t x;
        int32_t y;
        int32_t str;
        int32_t steps;
        int32_t type;
        int rc;

        if (ore != NULL && drunk) {
            if (tr_rng_next_max(rng, 2, SITE_P27_DRUNK) == 0)
                *ore = ore_a;
            else
                *ore = ore_b;
        }

        x = tr_rng_next_range(rng, 0, max_x, SITE_P27_X);
        y = tr_rng_next_range(rng, y_lo, y_hi, site_y);
        str = tr_rng_next_range(rng, str_lo, str_hi, site_str);
        steps = tr_rng_next_range(rng, steps_lo, steps_hi, site_steps);
        type = (ore != NULL) ? *ore : ore_a;
        rc = tr_worldgen_tile_runner(sim, x, y, (double)str, steps, type, false,
                                     0.0, 0.0, false, true, -1);
        if (rc != TR_WG_OK)
            return rc;
    }
    return TR_WG_OK;
}

int tr_worldgen_pass_shinies(tr_worldgen_sim_t *sim)
{
    int32_t max_x;
    int32_t max_y;
    int32_t area;
    int32_t n_cu1;
    int32_t n_cu2;
    int32_t n_cu3;
    int32_t n_fe1;
    int32_t n_fe2;
    int32_t n_fe3;
    int32_t n_ag1;
    int32_t n_ag2;
    int32_t n_ag3;
    int32_t n_au1;
    int32_t n_au2;
    int32_t n_drunk;
    int32_t n_evil;
    int32_t surf_lo = 0;
    int32_t surf_hi = 0;
    int32_t rock_hi = 0;
    int32_t rock_lo = 0;
    int32_t main_rock = 0;
    int32_t main_surf = 0;
    int32_t au2_hi = 0;
    int remix;
    int drunk;
    int rc;

    if (require_world(sim) != TR_WG_OK)
        return TR_WG_ERR_INVAL;

    max_x = sim->world->width;
    max_y = sim->world->height;
    remix = sim->identity.remix ? 1 : 0;
    drunk = sim->identity.drunk ? 1 : 0;
    area = i32_mul(max_x, max_y);

    n_cu1 = count_mul(area, 6E-05);
    n_cu2 = count_mul(area, 8E-05);
    n_cu3 = count_mul(area, 0.0002);
    n_fe1 = count_mul(area, 3E-05);
    n_fe2 = count_mul(area, 8E-05);
    n_fe3 = count_mul(area, 0.0002);
    n_ag1 = count_mul(area, 2.6E-05);
    n_ag2 = count_mul(area, 0.00015);
    n_ag3 = count_mul(area, 0.00017);
    n_au1 = count_mul(area, 0.00012);
    n_au2 = count_mul(area, 0.00012);
    n_drunk = tr_f64_to_i32((double)area * 2.25E-05 / 2.0);
    if (remix)
        n_evil = count_mul(area, 4.25E-05);
    else
        n_evil = count_mul(area, 2.25E-05);

    if (n_cu1 > 0 || n_fe1 > 0 || n_ag3 > 0 || n_au2 > 0) {
        if (!conv_i32(sim->gen_world_surface_low, &surf_lo))
            return TR_WG_ERR_RANGE;
    }
    if (n_cu1 > 0 || n_cu2 > 0 || n_fe1 > 0 || n_fe2 > 0
        || (!remix && n_ag1 > 0)) {
        if (!conv_i32(sim->gen_world_surface_high, &surf_hi))
            return TR_WG_ERR_RANGE;
    }
    if (n_cu2 > 0 || n_fe2 > 0 || (!remix && n_ag1 > 0)) {
        if (!conv_i32(sim->gen_rock_layer_high, &rock_hi))
            return TR_WG_ERR_RANGE;
    }
    if (n_cu3 > 0 || n_fe3 > 0 || (!remix && (n_ag2 > 0 || n_au1 > 0))) {
        if (!conv_i32(sim->gen_rock_layer_low, &rock_lo))
            return TR_WG_ERR_RANGE;
    }
    if ((remix && (n_ag1 > 0 || n_ag2 > 0 || n_au1 > 0 || n_evil > 0))
        || (drunk && n_drunk > 0) || (!remix && n_evil > 0)) {
        if (!conv_i32(sim->main_rock_layer, &main_rock))
            return TR_WG_ERR_RANGE;
    }
    if (remix && (n_ag2 > 0 || n_au1 > 0 || n_evil > 0)) {
        if (!conv_i32(sim->main_world_surface, &main_surf))
            return TR_WG_ERR_RANGE;
    }
    if (n_au2 > 0)
        au2_hi = i32_add(surf_lo, -20);

    if (need_range(n_cu1, surf_lo, surf_hi) != TR_WG_OK)
        return TR_WG_ERR_RANGE;
    if (need_range(n_cu2, surf_hi, rock_hi) != TR_WG_OK)
        return TR_WG_ERR_RANGE;
    if (need_range(n_cu3, rock_lo, max_y) != TR_WG_OK)
        return TR_WG_ERR_RANGE;
    if (need_range(n_fe1, surf_lo, surf_hi) != TR_WG_OK)
        return TR_WG_ERR_RANGE;
    if (need_range(n_fe2, surf_hi, rock_hi) != TR_WG_OK)
        return TR_WG_ERR_RANGE;
    if (need_range(n_fe3, rock_lo, max_y) != TR_WG_OK)
        return TR_WG_ERR_RANGE;
    if (need_range(n_ag3, 0, surf_lo) != TR_WG_OK)
        return TR_WG_ERR_RANGE;
    if (need_range(n_au2, 0, au2_hi) != TR_WG_OK)
        return TR_WG_ERR_RANGE;
    if (remix) {
        if (need_range(n_ag1, i32_add(main_rock, -100), i32_add(max_y, -250))
            != TR_WG_OK)
            return TR_WG_ERR_RANGE;
        if (need_range(n_ag2, main_surf, main_rock) != TR_WG_OK)
            return TR_WG_ERR_RANGE;
        if (need_range(n_au1, main_surf, main_rock) != TR_WG_OK)
            return TR_WG_ERR_RANGE;
        if (need_range(n_evil, main_surf, main_rock) != TR_WG_OK)
            return TR_WG_ERR_RANGE;
    } else {
        if (need_range(n_ag1, surf_hi, rock_hi) != TR_WG_OK)
            return TR_WG_ERR_RANGE;
        if (need_range(n_ag2, rock_lo, max_y) != TR_WG_OK)
            return TR_WG_ERR_RANGE;
        if (need_range(n_au1, rock_lo, max_y) != TR_WG_OK)
            return TR_WG_ERR_RANGE;
        if (need_range(n_evil, main_rock, max_y) != TR_WG_OK)
            return TR_WG_ERR_RANGE;
    }
    if (drunk && need_range(n_drunk, main_rock, max_y) != TR_WG_OK)
        return TR_WG_ERR_RANGE;

    rc = ore_patches(sim, n_cu1, surf_lo, surf_hi, 3, 6, 2, 6, &sim->copper,
                     TR_TILE_COPPER, TR_TILE_TIN, SITE_P27_Y_CU1,
                     SITE_P27_STR_CU1, SITE_P27_STEPS_CU1);
    if (rc != TR_WG_OK)
        return rc;
    rc = ore_patches(sim, n_cu2, surf_hi, rock_hi, 3, 7, 3, 7, &sim->copper,
                     TR_TILE_COPPER, TR_TILE_TIN, SITE_P27_Y_CU2,
                     SITE_P27_STR_CU2, SITE_P27_STEPS_CU2);
    if (rc != TR_WG_OK)
        return rc;
    rc = ore_patches(sim, n_cu3, rock_lo, max_y, 4, 9, 4, 8, &sim->copper,
                     TR_TILE_COPPER, TR_TILE_TIN, SITE_P27_Y_CU3,
                     SITE_P27_STR_CU3, SITE_P27_STEPS_CU3);
    if (rc != TR_WG_OK)
        return rc;
    rc = ore_patches(sim, n_fe1, surf_lo, surf_hi, 3, 7, 2, 5, &sim->iron,
                     TR_TILE_IRON, TR_TILE_LEAD, SITE_P27_Y_FE1,
                     SITE_P27_STR_FE1, SITE_P27_STEPS_FE1);
    if (rc != TR_WG_OK)
        return rc;
    rc = ore_patches(sim, n_fe2, surf_hi, rock_hi, 3, 6, 3, 6, &sim->iron,
                     TR_TILE_IRON, TR_TILE_LEAD, SITE_P27_Y_FE2,
                     SITE_P27_STR_FE2, SITE_P27_STEPS_FE2);
    if (rc != TR_WG_OK)
        return rc;
    rc = ore_patches(sim, n_fe3, rock_lo, max_y, 4, 9, 4, 8, &sim->iron,
                     TR_TILE_IRON, TR_TILE_LEAD, SITE_P27_Y_FE3,
                     SITE_P27_STR_FE3, SITE_P27_STEPS_FE3);
    if (rc != TR_WG_OK)
        return rc;

    if (remix) {
        rc = ore_patches(sim, n_ag1, i32_add(main_rock, -100),
                         i32_add(max_y, -250), 3, 6, 3, 6, &sim->silver,
                         TR_TILE_SILVER, TR_TILE_TUNGSTEN, SITE_P27_Y_AG1,
                         SITE_P27_STR_AG1, SITE_P27_STEPS_AG1);
        if (rc != TR_WG_OK)
            return rc;
        rc = ore_patches(sim, n_ag2, main_surf, main_rock, 4, 9, 4, 8,
                         &sim->silver, TR_TILE_SILVER, TR_TILE_TUNGSTEN,
                         SITE_P27_Y_AG2, SITE_P27_STR_AG2, SITE_P27_STEPS_AG2);
        if (rc != TR_WG_OK)
            return rc;
        rc = ore_patches(sim, n_ag3, 0, surf_lo, 4, 9, 4, 8, &sim->silver,
                         TR_TILE_SILVER, TR_TILE_TUNGSTEN, SITE_P27_Y_AG3,
                         SITE_P27_STR_AG3, SITE_P27_STEPS_AG3);
        if (rc != TR_WG_OK)
            return rc;
        rc = ore_patches(sim, n_au1, main_surf, main_rock, 4, 8, 4, 8,
                         &sim->gold, TR_TILE_GOLD, TR_TILE_PLATINUM,
                         SITE_P27_Y_AU1, SITE_P27_STR_AU1, SITE_P27_STEPS_AU1);
        if (rc != TR_WG_OK)
            return rc;
        rc = ore_patches(sim, n_au2, 0, au2_hi, 4, 8, 4, 8, &sim->gold,
                         TR_TILE_GOLD, TR_TILE_PLATINUM, SITE_P27_Y_AU2,
                         SITE_P27_STR_AU2, SITE_P27_STEPS_AU2);
        if (rc != TR_WG_OK)
            return rc;
        if (drunk) {
            rc = ore_patches(sim, n_drunk, main_rock, max_y, 3, 6, 4, 8, NULL,
                             TR_TILE_CRIMTANE, 0, SITE_P27_Y_DRUNK_EVIL,
                             SITE_P27_STR_DRUNK_EVIL,
                             SITE_P27_STEPS_DRUNK_EVIL);
            if (rc != TR_WG_OK)
                return rc;
            rc = ore_patches(sim, n_drunk, main_rock, max_y, 3, 6, 4, 8, NULL,
                             TR_TILE_DEMONITE, 0, SITE_P27_Y_DRUNK_EVIL,
                             SITE_P27_STR_DRUNK_EVIL,
                             SITE_P27_STEPS_DRUNK_EVIL);
            if (rc != TR_WG_OK)
                return rc;
        }
        if (sim->crimson)
            rc = ore_patches(sim, n_evil, main_surf, main_rock, 3, 6, 4, 8,
                             NULL, TR_TILE_CRIMTANE, 0, SITE_P27_Y_EVIL,
                             SITE_P27_STR_EVIL, SITE_P27_STEPS_EVIL);
        else
            rc = ore_patches(sim, n_evil, main_surf, main_rock, 3, 6, 4, 8,
                             NULL, TR_TILE_DEMONITE, 0, SITE_P27_Y_EVIL,
                             SITE_P27_STR_EVIL, SITE_P27_STEPS_EVIL);
        if (rc != TR_WG_OK)
            return rc;
    } else {
        rc = ore_patches(sim, n_ag1, surf_hi, rock_hi, 3, 6, 3, 6, &sim->silver,
                         TR_TILE_SILVER, TR_TILE_TUNGSTEN, SITE_P27_Y_AG1,
                         SITE_P27_STR_AG1, SITE_P27_STEPS_AG1);
        if (rc != TR_WG_OK)
            return rc;
        rc = ore_patches(sim, n_ag2, rock_lo, max_y, 4, 9, 4, 8, &sim->silver,
                         TR_TILE_SILVER, TR_TILE_TUNGSTEN, SITE_P27_Y_AG2,
                         SITE_P27_STR_AG2, SITE_P27_STEPS_AG2);
        if (rc != TR_WG_OK)
            return rc;
        rc = ore_patches(sim, n_ag3, 0, surf_lo, 4, 9, 4, 8, &sim->silver,
                         TR_TILE_SILVER, TR_TILE_TUNGSTEN, SITE_P27_Y_AG3,
                         SITE_P27_STR_AG3, SITE_P27_STEPS_AG3);
        if (rc != TR_WG_OK)
            return rc;
        rc = ore_patches(sim, n_au1, rock_lo, max_y, 4, 8, 4, 8, &sim->gold,
                         TR_TILE_GOLD, TR_TILE_PLATINUM, SITE_P27_Y_AU1,
                         SITE_P27_STR_AU1, SITE_P27_STEPS_AU1);
        if (rc != TR_WG_OK)
            return rc;
        rc = ore_patches(sim, n_au2, 0, au2_hi, 4, 8, 4, 8, &sim->gold,
                         TR_TILE_GOLD, TR_TILE_PLATINUM, SITE_P27_Y_AU2,
                         SITE_P27_STR_AU2, SITE_P27_STEPS_AU2);
        if (rc != TR_WG_OK)
            return rc;
        if (drunk) {
            rc = ore_patches(sim, n_drunk, main_rock, max_y, 3, 6, 4, 8, NULL,
                             TR_TILE_CRIMTANE, 0, SITE_P27_Y_DRUNK_EVIL,
                             SITE_P27_STR_DRUNK_EVIL,
                             SITE_P27_STEPS_DRUNK_EVIL);
            if (rc != TR_WG_OK)
                return rc;
            rc = ore_patches(sim, n_drunk, main_rock, max_y, 3, 6, 4, 8, NULL,
                             TR_TILE_DEMONITE, 0, SITE_P27_Y_DRUNK_EVIL,
                             SITE_P27_STR_DRUNK_EVIL,
                             SITE_P27_STEPS_DRUNK_EVIL);
            if (rc != TR_WG_OK)
                return rc;
        }
        if (sim->crimson)
            rc = ore_patches(sim, n_evil, main_rock, max_y, 3, 6, 4, 8, NULL,
                             TR_TILE_CRIMTANE, 0, SITE_P27_Y_EVIL,
                             SITE_P27_STR_EVIL, SITE_P27_STEPS_EVIL);
        else
            rc = ore_patches(sim, n_evil, main_rock, max_y, 3, 6, 4, 8, NULL,
                             TR_TILE_DEMONITE, 0, SITE_P27_Y_EVIL,
                             SITE_P27_STR_EVIL, SITE_P27_STEPS_EVIL);
        if (rc != TR_WG_OK)
            return rc;
    }

    return TR_WG_OK;
}
