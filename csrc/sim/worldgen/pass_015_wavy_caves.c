#include "terraria/worldgen_pass_015_wavy_caves.h"

#include <math.h>
#include <stdint.h>

#include "terraria/numeric.h"

enum {
    SITE_P15_Y = 1500,
    SITE_P15_STR = 1501,
    SITE_P15_PCT = 1502,
    SITE_P15_STEPS = 1503,
    SITE_P15_WMIN = 1504,
    SITE_P15_WMAX = 1505,
    SITE_P15_WRAMP = 1506,
    SITE_P15_SLOPE = 1507,
    SITE_P15_AMP = 1508,
    SITE_P15_FREQ = 1509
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

static int32_t cs_imin(int32_t a, int32_t b)
{
    return a <= b ? a : b;
}

static int32_t cs_imax(int32_t a, int32_t b)
{
    return a >= b ? a : b;
}

/* C# System.Math.Min/Max(double, double): NaN in the first argument wins. */
static double cs_dmin(double a, double b)
{
    if (a < b)
        return a;
    if (isnan(a))
        return a;
    return b;
}

static double cs_dmax(double a, double b)
{
    if (a > b)
        return a;
    if (isnan(a))
        return a;
    return b;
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

/* UnifiedRandom.Next throws only when min > max. Large spans stay valid. */
static int next_range_or_throw(tr_rng_stream_t *rng, int32_t min_inclusive,
                               int32_t max_exclusive, uint32_t site,
                               int32_t *out)
{
    if (min_inclusive > max_exclusive)
        return TR_WG_ERR_RANGE;
    *out = tr_rng_next_range(rng, min_inclusive, max_exclusive, site);
    return TR_WG_OK;
}

/* C# Math.Abs(int) throws OverflowException on Int32.MinValue. */
static int math_abs_i32(int32_t x, int32_t *out)
{
    if (x == INT32_MIN)
        return TR_WG_ERR_OVERFLOW;
    *out = x < 0 ? -x : x;
    return TR_WG_OK;
}

/* WorldGen.InWorld(x, y, 20). */
static int in_world_margin20(const tr_world_t *w, int32_t x, int32_t y)
{
    int32_t fluff = 20;

    if (x < fluff || y < fluff)
        return 0;
    if (x >= cs_sub(w->width, fluff) || y >= cs_sub(w->height, fluff))
        return 0;
    return 1;
}

static int32_t y_lo_from_surface(const tr_worldgen_sim_t *sim)
{
    return cs_add(tr_f64_to_i32(sim->main_world_surface), 100);
}

/* Main.UnderworldLayer is maxTilesY - 200; the pass subtracts 100. */
static int32_t y_hi_from_underworld(int32_t max_y)
{
    return cs_sub(cs_sub(max_y, 200), 100);
}

int tr_worldgen_wavy_caverer(tr_worldgen_sim_t *sim, int32_t start_x, int32_t start_y,
                             double wave_strength_scalar, double wave_percent_scalar,
                             int32_t steps, int32_t type)
{
    tr_world_t *world;
    tr_rng_stream_t *rng;
    int32_t max_x;
    int flag;
    int32_t num;
    int32_t num2;
    int32_t num3;
    int32_t num4;
    double num5;
    double num6;
    int32_t num7;
    int32_t num8;
    int32_t num9;
    double pos_x;
    int32_t i;

    if (require_world(sim) != TR_WG_OK)
        return TR_WG_ERR_INVAL;

    world = sim->world;
    rng = &sim->gen_rand;
    max_x = world->width;
    pos_x = (double)start_x;
    flag = start_x > max_x / 2 ? 1 : 0;
    num = cs_add(2, tr_rng_next_max(rng, 2, SITE_P15_WMIN));
    num2 = cs_add(15, tr_rng_next_max(rng, 11, SITE_P15_WMAX));
    num3 = cs_add(1, tr_rng_next_max(rng, 2, SITE_P15_WRAMP));
    num4 = tr_f64_to_i32(ceil((double)num2 / (double)num3));
    num5 = 1.0;
    num6 = 1.0;
    num7 = tr_f64_to_i32(-1.0 + tr_rng_next_double(rng, SITE_P15_SLOPE) * 3.0);
    num8 = num;
    num9 = 0;

    for (i = 0; i < steps; i++) {
        int flag2 = i < num4;
        int flag3 = i >= cs_sub(steps, num4);
        int32_t num11;
        double num10;
        double pos_y;
        int32_t j;
        int rc;

        pos_x += flag ? -1.0 : 1.0;
        if (!flag2 && !flag3) {
            num9 = cs_add(num9, 1);
            num5 = cs_dmin(2.0, cs_dmax(0.5,
                num5 + (-0.5 + tr_rng_next_double(rng, SITE_P15_AMP)) * 0.25));
            num6 = cs_dmin(1.1, cs_dmax(0.9,
                num6 + (-0.5 + tr_rng_next_double(rng, SITE_P15_FREQ)) * 0.02));
        }

        num10 = sin((double)num9 * 0.1 * num6 * wave_percent_scalar)
            * num5 * wave_strength_scalar;
        pos_y = (double)start_y + num10 + (double)cs_mul(num9, num7);
        num11 = num8;
        if (flag2)
            num8 = cs_imin(num2, cs_add(num8, num3));
        else if (flag3)
            num8 = cs_imax(num, cs_sub(num8, num3));
        pos_y -= (double)(cs_add(num11, num8) / 4);

        for (j = 0; j < num8; j++) {
            int32_t num12 = tr_f64_to_i32(pos_x);
            int32_t num13 = cs_add(tr_f64_to_i32(pos_y), j);

            if (!in_world_margin20(world, num12, num13))
                continue;
            /* Pass 15 always passes type -1. PlaceTile is not implemented. */
            if (type >= 0)
                return TR_WG_ERR_UNIMPLEMENTED;
            rc = tr_worldgen_kill_tile_basic(sim, num12, num13);
            if (rc != TR_WG15_OK)
                return rc;
        }
    }
    return TR_WG15_OK;
}

int tr_worldgen_pass_wavy_caves(tr_worldgen_sim_t *sim)
{
    tr_world_t *world;
    tr_rng_stream_t *rng;
    int32_t max_x;
    int32_t max_y;
    double scale;
    int32_t num984;
    int32_t num985;
    int32_t num987;

    if (sim == NULL)
        return TR_WG_ERR_INVAL;
    if (!sim->identity.dont_starve)
        return TR_WG15_OK;
    if (require_world(sim) != TR_WG_OK)
        return TR_WG_ERR_INVAL;

    world = sim->world;
    rng = &sim->gen_rand;
    max_x = world->width;
    max_y = world->height;
    scale = (double)max_x / 4200.0;
    scale *= scale;
    num984 = tr_f64_to_i32(35.0 * scale);
    if (sim->identity.remix)
        num984 /= 3;

    num985 = 0;
    for (num987 = 0; num987 < num984; num987++) {
        double num988;
        int32_t num989;
        int32_t num990;
        int32_t num991;
        int32_t start_x;
        int32_t y_lo;
        int32_t y_hi;
        int32_t adiff;
        int32_t strength_add;
        double pct;
        int32_t steps;
        int rc;

        num988 = (double)num987 / (double)cs_sub(num984, 1);

        y_lo = y_lo_from_surface(sim);
        y_hi = y_hi_from_underworld(max_y);
        rc = next_range_or_throw(rng, y_lo, y_hi, SITE_P15_Y, &num989);
        if (rc != TR_WG_OK)
            return rc;

        num990 = 0;
        rc = math_abs_i32(cs_sub(num989, num985), &adiff);
        if (rc != TR_WG_OK)
            return rc;
        while (adiff < 80) {
            num990 = cs_add(num990, 1);
            if (num990 > 100)
                break;
            y_lo = y_lo_from_surface(sim);
            y_hi = y_hi_from_underworld(max_y);
            rc = next_range_or_throw(rng, y_lo, y_hi, SITE_P15_Y, &num989);
            if (rc != TR_WG_OK)
                return rc;
            rc = math_abs_i32(cs_sub(num989, num985), &adiff);
            if (rc != TR_WG_OK)
                return rc;
        }

        num985 = num989;
        num991 = 80;
        start_x = cs_add(num991,
                         tr_f64_to_i32((double)cs_sub(max_x, cs_mul(num991, 2))
                                       * num988));

        /* C# try { WavyCaverer(startX, y, 12+Next(3,6), 0.25+NextDouble(),
         * Next(300,500), -1); } catch { }  Argument draws are inside the try
         * and do not throw for these constant ranges. Catch only the exact
         * positive CS exception around this one invocation. */
        strength_add = tr_rng_next_range(rng, 3, 6, SITE_P15_STR);
        pct = tr_rng_next_double(rng, SITE_P15_PCT);
        steps = tr_rng_next_range(rng, 300, 500, SITE_P15_STEPS);
        rc = tr_worldgen_wavy_caverer(sim, start_x, num989,
                                      (double)cs_add(12, strength_add),
                                      0.25 + pct, steps, -1);
        if (rc == TR_WG15_CS_EXCEPTION)
            continue;
        if (rc != TR_WG15_OK)
            return rc;
    }
    return TR_WG15_OK;
}
