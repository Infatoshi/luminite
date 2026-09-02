#include "terraria/worldgen_pass_035_beaches.h"

#include <stdint.h>

#include "terraria/tile_query.h"
#include "terraria/world.h"

enum {
    TR_TILE_SAND = 53,
    TR_P35_PAD = 50,
    TR_P35_EDGE = 30,
    TR_LIQUID_SURFACE = 127,
    TR_LIQUID_FULL = 255,
    SITE_P35_FLORIDA = 3500,
    SITE_P35_FLORIDA_SIDE = 3501,
    SITE_P35_LEFT_WATER = 3502,
    SITE_P35_LEFT_Y_JITTER = 3503,
    SITE_P35_TUNE = 3504,
    SITE_P35_SAND = 3505,
    SITE_P35_RIGHT_WATER = 3506,
    SITE_P35_RIGHT_Y_JITTER = 3507
};

static int32_t cs_add(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a + (uint32_t)b);
}

static int32_t cs_sub(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a - (uint32_t)b);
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
        || sim->identity.tenth_anniversary || sim->identity.not_the_bees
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

static int next_max_or_throw(tr_rng_stream_t *rng, int32_t max_exclusive,
                             uint32_t site, int32_t *out)
{
    if (max_exclusive < 0)
        return TR_WG_ERR_RANGE;
    *out = tr_rng_next_max(rng, max_exclusive, site);
    return TR_WG_OK;
}

/*
 * INTEGRATE: candidate shared helper tr_worldgen_tile_set_lava
 * Tile.cs 402-408: lava(true) sets type lava; lava(false) clears bTileHeader
 * bit 5 only (bTileHeader &= 223).
 */
static void tile_set_lava(tr_world_t *w, size_t id, int lava)
{
    uint8_t flags;

    flags = w->liquid[id].flags;
    if (lava)
        flags = (uint8_t)((flags & (uint8_t)~3u) | (uint8_t)TR_LIQUID_LAVA);
    else
        flags = (uint8_t)(flags & (uint8_t)~1u);
    w->liquid[id].flags = flags;
}

/* Tile.cs 525-533: active() / active(bool). */
static void tile_set_active(tr_world_t *w, size_t id, int on)
{
    if (on)
        w->state[id].bits |= TR_STATE_ACTIVE;
    else
        w->state[id].bits &= ~TR_STATE_ACTIVE;
}

static int tile_active(const tr_world_t *w, int32_t x, int32_t y)
{
    return (w->state[tr_tile_id(w, x, y)].bits & TR_STATE_ACTIVE) != 0;
}

/*
 * WorldGen.cs 8866-8867 / 8916-8917: for (y = 0; !tile.active(); y++).
 * The condition indexes Main.tile before the body. OOB is RANGE.
 */
static int scan_first_active(const tr_world_t *w, int32_t x, int32_t *out_y)
{
    int32_t y;

    y = 0;
    for (;;) {
        if (!tr_worldgen_tile_in_array(w, x, y))
            return TR_WG_ERR_RANGE;
        if (tile_active(w, x, y)) {
            *out_y = y;
            return TR_WG_OK;
        }
        y = cs_add(y, 1);
    }
}

/*
 * INTEGRATE: candidate shared helper tr_worldgen_tune_ocean_depth
 * WorldGen.cs 15523-15608. Each taken bucket draws genRand.Next(10, 20).
 * count >= 255 draws nothing.
 */
static int tune_ocean_depth(tr_rng_stream_t *rng, int32_t count, double depth,
                            int florida_style, double *out)
{
    int32_t n;
    int rc;

    if (!florida_style) {
        if (count < 3) {
            rc = next_range_or_throw(rng, 10, 20, SITE_P35_TUNE, &n);
            if (rc != TR_WG_OK)
                return rc;
            depth += (double)n * 0.2;
        } else if (count < 6) {
            rc = next_range_or_throw(rng, 10, 20, SITE_P35_TUNE, &n);
            if (rc != TR_WG_OK)
                return rc;
            depth += (double)n * 0.15;
        } else if (count < 9) {
            rc = next_range_or_throw(rng, 10, 20, SITE_P35_TUNE, &n);
            if (rc != TR_WG_OK)
                return rc;
            depth += (double)n * 0.1;
        } else if (count < 15) {
            rc = next_range_or_throw(rng, 10, 20, SITE_P35_TUNE, &n);
            if (rc != TR_WG_OK)
                return rc;
            depth += (double)n * 0.07;
        } else if (count < 50) {
            rc = next_range_or_throw(rng, 10, 20, SITE_P35_TUNE, &n);
            if (rc != TR_WG_OK)
                return rc;
            depth += (double)n * 0.05;
        } else if (count < 75) {
            rc = next_range_or_throw(rng, 10, 20, SITE_P35_TUNE, &n);
            if (rc != TR_WG_OK)
                return rc;
            depth += (double)n * 0.04;
        } else if (count < 100) {
            rc = next_range_or_throw(rng, 10, 20, SITE_P35_TUNE, &n);
            if (rc != TR_WG_OK)
                return rc;
            depth += (double)n * 0.03;
        } else if (count < 125) {
            rc = next_range_or_throw(rng, 10, 20, SITE_P35_TUNE, &n);
            if (rc != TR_WG_OK)
                return rc;
            depth += (double)n * 0.02;
        } else if (count < 150) {
            rc = next_range_or_throw(rng, 10, 20, SITE_P35_TUNE, &n);
            if (rc != TR_WG_OK)
                return rc;
            depth += (double)n * 0.01;
        } else if (count < 175) {
            rc = next_range_or_throw(rng, 10, 20, SITE_P35_TUNE, &n);
            if (rc != TR_WG_OK)
                return rc;
            depth += (double)n * 0.005;
        } else if (count < 200) {
            rc = next_range_or_throw(rng, 10, 20, SITE_P35_TUNE, &n);
            if (rc != TR_WG_OK)
                return rc;
            depth += (double)n * 0.001;
        } else if (count < 230) {
            rc = next_range_or_throw(rng, 10, 20, SITE_P35_TUNE, &n);
            if (rc != TR_WG_OK)
                return rc;
            depth += (double)n * 0.01;
        } else if (count < 235) {
            rc = next_range_or_throw(rng, 10, 20, SITE_P35_TUNE, &n);
            if (rc != TR_WG_OK)
                return rc;
            depth += (double)n * 0.05;
        } else if (count < 240) {
            rc = next_range_or_throw(rng, 10, 20, SITE_P35_TUNE, &n);
            if (rc != TR_WG_OK)
                return rc;
            depth += (double)n * 0.1;
        } else if (count < 245) {
            rc = next_range_or_throw(rng, 10, 20, SITE_P35_TUNE, &n);
            if (rc != TR_WG_OK)
                return rc;
            depth += (double)n * 0.05;
        } else if (count < 255) {
            rc = next_range_or_throw(rng, 10, 20, SITE_P35_TUNE, &n);
            if (rc != TR_WG_OK)
                return rc;
            depth += (double)n * 0.01;
        }
    } else if (count < 3) {
        rc = next_range_or_throw(rng, 10, 20, SITE_P35_TUNE, &n);
        if (rc != TR_WG_OK)
            return rc;
        depth += (double)n * 0.001;
    } else if (count < 6) {
        rc = next_range_or_throw(rng, 10, 20, SITE_P35_TUNE, &n);
        if (rc != TR_WG_OK)
            return rc;
        depth += (double)n * 0.002;
    } else if (count < 9) {
        rc = next_range_or_throw(rng, 10, 20, SITE_P35_TUNE, &n);
        if (rc != TR_WG_OK)
            return rc;
        depth += (double)n * 0.004;
    } else if (count < 15) {
        rc = next_range_or_throw(rng, 10, 20, SITE_P35_TUNE, &n);
        if (rc != TR_WG_OK)
            return rc;
        depth += (double)n * 0.007;
    } else if (count < 50) {
        rc = next_range_or_throw(rng, 10, 20, SITE_P35_TUNE, &n);
        if (rc != TR_WG_OK)
            return rc;
        depth += (double)n * 0.01;
    } else if (count < 75) {
        rc = next_range_or_throw(rng, 10, 20, SITE_P35_TUNE, &n);
        if (rc != TR_WG_OK)
            return rc;
        depth += (double)n * 0.014;
    } else if (count < 100) {
        rc = next_range_or_throw(rng, 10, 20, SITE_P35_TUNE, &n);
        if (rc != TR_WG_OK)
            return rc;
        depth += (double)n * 0.019;
    } else if (count < 125) {
        rc = next_range_or_throw(rng, 10, 20, SITE_P35_TUNE, &n);
        if (rc != TR_WG_OK)
            return rc;
        depth += (double)n * 0.027;
    } else if (count < 150) {
        rc = next_range_or_throw(rng, 10, 20, SITE_P35_TUNE, &n);
        if (rc != TR_WG_OK)
            return rc;
        depth += (double)n * 0.038;
    } else if (count < 175) {
        rc = next_range_or_throw(rng, 10, 20, SITE_P35_TUNE, &n);
        if (rc != TR_WG_OK)
            return rc;
        depth += (double)n * 0.052;
    } else if (count < 200) {
        rc = next_range_or_throw(rng, 10, 20, SITE_P35_TUNE, &n);
        if (rc != TR_WG_OK)
            return rc;
        depth += (double)n * 0.08;
    } else if (count < 230) {
        rc = next_range_or_throw(rng, 10, 20, SITE_P35_TUNE, &n);
        if (rc != TR_WG_OK)
            return rc;
        depth += (double)n * 0.12;
    } else if (count < 235) {
        rc = next_range_or_throw(rng, 10, 20, SITE_P35_TUNE, &n);
        if (rc != TR_WG_OK)
            return rc;
        depth += (double)n * 0.16;
    } else if (count < 240) {
        rc = next_range_or_throw(rng, 10, 20, SITE_P35_TUNE, &n);
        if (rc != TR_WG_OK)
            return rc;
        depth += (double)n * 0.27;
    } else if (count < 245) {
        rc = next_range_or_throw(rng, 10, 20, SITE_P35_TUNE, &n);
        if (rc != TR_WG_OK)
            return rc;
        depth += (double)n * 0.43;
    } else if (count < 255) {
        rc = next_range_or_throw(rng, 10, 20, SITE_P35_TUNE, &n);
        if (rc != TR_WG_OK)
            return rc;
        depth += (double)n * 0.6;
    }
    *out = depth;
    return TR_WG_OK;
}

/*
 * WorldGen.cs 8881-8900 / 8932-8951. One column, y from 0 while
 * (double)y < surface + depth + sand_extra. Wall is always cleared.
 */
static int paint_ocean_column(tr_world_t *w, int32_t x, int32_t surface_y,
                              double depth, int32_t sand_extra,
                              int32_t *shell_x)
{
    double y_lim;
    int32_t y;

    y_lim = (double)surface_y + depth + (double)sand_extra;
    for (y = 0; (double)y < y_lim; y = cs_add(y, 1)) {
        size_t id;

        if (!tr_worldgen_tile_in_array(w, x, y))
            return TR_WG_ERR_RANGE;
        id = tr_tile_id(w, x, y);
        if ((double)y < (double)surface_y + depth * 0.75 - 3.0) {
            tile_set_active(w, id, 0);
            if (y > surface_y) {
                w->liquid[id].amount = (uint8_t)TR_LIQUID_FULL;
                tile_set_lava(w, id, 0);
            } else if (y == surface_y) {
                w->liquid[id].amount = (uint8_t)TR_LIQUID_SURFACE;
                if (*shell_x == 0)
                    *shell_x = x;
            }
        } else if (y > surface_y) {
            w->tile_type[id] = (uint16_t)TR_TILE_SAND;
            tile_set_active(w, id, 1);
        }
        w->wall_type[id] = 0;
    }
    return TR_WG_OK;
}

int tr_worldgen_pass_035_beaches(tr_worldgen_sim_t *sim)
{
    tr_world_t *w;
    tr_rng_stream_t *rng;
    int32_t max_x;
    int32_t num731;
    int32_t florida_draw;
    int32_t florida_side;
    int florida_style;
    int florida_style2;
    int32_t num732;
    int rc;

    rc = require_pass(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = require_standard_secret_flags(sim);
    if (rc != TR_WG_OK)
        return rc;
    w = sim->world;
    rng = &sim->gen_rand;
    max_x = sim->identity.max_tiles_x;
    if (max_x > w->width || sim->identity.max_tiles_y > w->height)
        return TR_WG_ERR_RANGE;

    num731 = TR_P35_PAD;
    florida_style = 0;
    florida_style2 = 0;
    /* WorldGen.cs 8843-8848. Next(4) always. Next(2) only on the taken arm. */
    rc = next_max_or_throw(rng, 4, SITE_P35_FLORIDA, &florida_draw);
    if (rc != TR_WG_OK)
        return rc;
    if (florida_draw == 0) {
        rc = next_max_or_throw(rng, 2, SITE_P35_FLORIDA_SIDE, &florida_side);
        if (rc != TR_WG_OK)
            return rc;
        if (florida_side == 0)
            florida_style = 1;
        else
            florida_style2 = 1;
    }

    for (num732 = 0; num732 < 2; num732 = cs_add(num732, 1)) {
        int32_t num733;
        int32_t num734;

        if (num732 == 0) {
            int32_t num735;
            int32_t num736;
            double num737;
            int32_t num738;
            int32_t num739;

            num733 = 0;
            rc = next_range_or_throw(rng, sim->ocean_water_start_random_min,
                                     sim->ocean_water_start_random_max,
                                     SITE_P35_LEFT_WATER, &num734);
            if (rc != TR_WG_OK)
                return rc;
            if (sim->dungeon_side == 1)
                num734 = sim->ocean_water_forced_jungle_length;
            num735 = cs_sub(sim->left_beach_end, num731);
            if (num734 > num735)
                num734 = num735;
            num736 = 0;
            num737 = 1.0;
            rc = scan_first_active(w, cs_sub(num734, 1), &num738);
            if (rc != TR_WG_OK)
                return rc;
            sim->shell_start_y_left = num738;
            {
                int32_t jitter;

                rc = next_range_or_throw(rng, 1, 5, SITE_P35_LEFT_Y_JITTER,
                                         &jitter);
                if (rc != TR_WG_OK)
                    return rc;
                num738 = cs_add(num738, jitter);
            }
            for (num739 = cs_sub(num734, 1); num739 >= num733;
                 num739 = cs_sub(num739, 1)) {
                int32_t num740;

                if (num739 > TR_P35_EDGE) {
                    num736 = cs_add(num736, 1);
                    rc = tune_ocean_depth(rng, num736, num737, florida_style,
                                          &num737);
                    if (rc != TR_WG_OK)
                        return rc;
                } else {
                    num737 += 1.0;
                }
                rc = next_range_or_throw(rng, 15, 20, SITE_P35_SAND, &num740);
                if (rc != TR_WG_OK)
                    return rc;
                rc = paint_ocean_column(w, num739, num738, num737, num740,
                                        &sim->shell_start_x_left);
                if (rc != TR_WG_OK)
                    return rc;
            }
        } else {
            int32_t water;
            int32_t num742;
            double num743;
            int32_t num744;
            int32_t num745;
            int32_t num746;

            rc = next_range_or_throw(rng, sim->ocean_water_start_random_min,
                                     sim->ocean_water_start_random_max,
                                     SITE_P35_RIGHT_WATER, &water);
            if (rc != TR_WG_OK)
                return rc;
            num733 = cs_sub(max_x, water);
            num734 = max_x;
            if (sim->dungeon_side == -1)
                num733 = cs_sub(max_x, sim->ocean_water_forced_jungle_length);
            num742 = cs_add(sim->right_beach_start, num731);
            if (num733 < num742)
                num733 = num742;
            num743 = 1.0;
            num744 = 0;
            rc = scan_first_active(w, num733, &num745);
            if (rc != TR_WG_OK)
                return rc;
            sim->shell_start_x_right = 0;
            sim->shell_start_y_right = num745;
            {
                int32_t jitter;

                rc = next_range_or_throw(rng, 1, 5, SITE_P35_RIGHT_Y_JITTER,
                                         &jitter);
                if (rc != TR_WG_OK)
                    return rc;
                num745 = cs_add(num745, jitter);
            }
            for (num746 = num733; num746 < num734; num746 = cs_add(num746, 1)) {
                int32_t num747;

                if (num746 < cs_sub(num734, TR_P35_EDGE)) {
                    num744 = cs_add(num744, 1);
                    rc = tune_ocean_depth(rng, num744, num743, florida_style2,
                                          &num743);
                    if (rc != TR_WG_OK)
                        return rc;
                } else {
                    num743 += 1.0;
                }
                rc = next_range_or_throw(rng, 15, 20, SITE_P35_SAND, &num747);
                if (rc != TR_WG_OK)
                    return rc;
                rc = paint_ocean_column(w, num746, num745, num743, num747,
                                        &sim->shell_start_x_right);
                if (rc != TR_WG_OK)
                    return rc;
            }
        }
    }
    return TR_WG_OK;
}
