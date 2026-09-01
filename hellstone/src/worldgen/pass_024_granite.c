#include "terraria/worldgen_pass_024_granite.h"

#include <stdint.h>

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/world.h"

enum {
    TR_P24_COUNT_MIN = 4,
    TR_P24_COUNT_MAX = 8,
    TR_P24_BEACH_DISTANCE = 380,
    TR_P24_RETRY_MUL = 10,
    TR_P24_EDGE = 200,
    TR_P24_X_PAD = 100,
    SITE_P24_COUNT = 2400,
    SITE_P24_RECT_X = 2401,
    SITE_P24_RECT_Y = 2402,
    SITE_P24_CENTER_X = 2403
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

static int conv_i32(double x, int32_t *out)
{
    if (!(x >= -2147483648.0 && x < 2147483648.0))
        return TR_WG_ERR_RANGE;
    *out = tr_f64_to_i32(x);
    return TR_WG_OK;
}

static int scale_count_value(int32_t max_x, int32_t value, int32_t *out)
{
    double scaled;

    scaled = (double)max_x / 4200.0 * (double)value;
    return conv_i32(scaled, out);
}

static int preflight_tables(const tr_worldgen_sim_t *sim)
{
    if (sim->tile_solid == NULL || sim->tile_solid_top == NULL)
        return TR_WG_ERR_INVAL;
    if (sim->tile_solid_len <= 368 || sim->tile_solid_top_len <= 368)
        return TR_WG_ERR_RANGE;
    return TR_WG_OK;
}

static int preflight_structures(const tr_worldgen_sim_t *sim)
{
    if (sim->structures == NULL || sim->structure_cap <= 0)
        return TR_WG_ERR_INVAL;
    if (sim->structure_count < 0)
        return TR_WG_ERR_INVAL;
    return TR_WG_OK;
}

static int random_rectangle_point(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                                  int32_t width, int32_t height, int32_t *ox,
                                  int32_t *oy)
{
    int rc;

    rc = next_range_or_throw(&sim->gen_rand, x, cs_add(x, width), SITE_P24_RECT_X,
                             ox);
    if (rc != TR_WG_OK)
        return rc;
    return next_range_or_throw(&sim->gen_rand, y, cs_add(y, height),
                               SITE_P24_RECT_Y, oy);
}

int tr_worldgen_pass_024_granite(tr_worldgen_sim_t *sim,
                                 tr_worldgen_granite_workspace_t *workspace)
{
    const tr_world_t *w;
    int32_t max_x;
    int32_t max_y;
    int32_t scaled_min;
    int32_t scaled_max;
    int32_t num916;
    int32_t num918;
    int32_t num919;
    int32_t rock;
    int32_t rect_y;
    int32_t rect_h;
    int32_t retry_lim;
    int32_t beach_hi;
    int32_t k;
    double num917;
    int rc;

    rc = require_pass(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = require_standard_secret_flags(sim);
    if (rc != TR_WG_OK)
        return rc;
    if (workspace == NULL)
        return TR_WG_ERR_INVAL;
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
    rc = scale_count_value(max_x, TR_P24_COUNT_MIN, &scaled_min);
    if (rc != TR_WG_OK)
        return rc;
    rc = scale_count_value(max_x, TR_P24_COUNT_MAX, &scaled_max);
    if (rc != TR_WG_OK)
        return rc;
    rc = next_range_or_throw(&sim->gen_rand, scaled_min, cs_add(scaled_max, 1),
                             SITE_P24_COUNT, &num916);
    if (rc != TR_WG_OK)
        return rc;
    if (num916 > TR_GRANITE_ORIGIN_CAP)
        return TR_WG_ERR_OVERFLOW;
    num917 = (double)cs_sub(max_x, TR_P24_EDGE) / (double)num916;
    rc = conv_i32(sim->gen_rock_layer, &rock);
    if (rc != TR_WG_OK)
        return rc;
    rect_y = cs_add(rock, 20);
    rect_h = cs_sub(cs_sub(max_y, cs_add(rock, 40)), 200);
    retry_lim = cs_mul(max_x, TR_P24_RETRY_MUL);
    beach_hi = cs_sub(max_x, TR_P24_BEACH_DISTANCE);
    if (num916 > 0) {
        int32_t width_i;

        rc = conv_i32(num917, &width_i);
        if (rc != TR_WG_OK)
            return rc;
        if (width_i < 0 || rect_h < 0)
            return TR_WG_ERR_RANGE;
        if (TR_P24_BEACH_DISTANCE > beach_hi)
            return TR_WG_ERR_RANGE;
    }

    num918 = 0;
    num919 = 0;
    while (num919 < num916) {
        double num920;
        int32_t origin_x;
        int32_t origin_y;
        int32_t width_i;
        int can;

        num920 = (double)num919 / (double)num916;
        rc = conv_i32(num920 * (double)cs_sub(max_x, TR_P24_EDGE), &origin_x);
        if (rc != TR_WG_OK)
            return rc;
        origin_x = cs_add(origin_x, TR_P24_X_PAD);
        rc = conv_i32(num917, &width_i);
        if (rc != TR_WG_OK)
            return rc;
        rc = random_rectangle_point(sim, origin_x, rect_y, width_i, rect_h,
                                    &origin_x, &origin_y);
        if (rc != TR_WG_OK)
            return rc;
        while ((double)origin_x > (double)max_x * 0.45
               && (double)origin_x < (double)max_x * 0.55) {
            rc = next_range_or_throw(&sim->gen_rand, TR_P24_BEACH_DISTANCE,
                                     beach_hi, SITE_P24_CENTER_X, &origin_x);
            if (rc != TR_WG_OK)
                return rc;
        }
        num918 = cs_add(num918, 1);
        rc = tr_worldgen_granite_can_place(sim, origin_x, origin_y, &can);
        if (rc != TR_WG_OK)
            return rc;
        if (can) {
            if (num919 >= TR_GRANITE_ORIGIN_CAP)
                return TR_WG_ERR_OVERFLOW;
            workspace->origin_x[num919] = origin_x;
            workspace->origin_y[num919] = origin_y;
            num919 = cs_add(num919, 1);
        } else if (num918 > retry_lim) {
            num916 = num919;
            num919 = cs_add(num919, 1);
            num918 = 0;
        }
    }

    for (k = 0; k < num916; k = cs_add(k, 1)) {
        int placed;

        rc = tr_worldgen_granite_place(sim, workspace->origin_x[k],
                                       workspace->origin_y[k], workspace,
                                       &placed);
        if (rc != TR_WG_OK)
            return rc;
    }
    return TR_WG_OK;
}
