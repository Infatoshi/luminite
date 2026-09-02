#include "terraria/worldgen_pass_031_lakes.h"

#include <math.h>
#include <stdint.h>
#include <string.h>

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_cloud_islands.h"
#include "terraria/worldgen_spread_grass.h"
#include "terraria/worldgen_tile_core.h"

enum {
    TR_P31_MAX_LAKES_STOP = TR_WG_LAKE_CAP - 1,
    TR_P31_LAKE_SEP = 150,
    TR_P31_MCAVE_SEP = 100,
    TR_P31_TUNNEL_SEP = 100,
    TR_P31_RETRY_DIV = 4,
    TR_P31_SURF_SLACK = 20,
    TR_P31_SAND = 53,
    TR_P31_EBONSTONE = 25,
    TR_P31_CRIMSTONE = 203,
    TR_P31_EVIL_RAD = 50,
    TR_P31_SOLID_PAD = 20,
    TR_P31_DROP_MAX = 10,
    TR_P31_SKY_PAD = 20,
    TR_P31_SKY_RAD = 60,
    TR_P31_DESERT_PAD = 8,
    TR_P31_DESERT_SPAN = 16,
    TR_P31_CLOUD = 189,
    TR_P31_RAIN_CLOUD = 196,
    TR_P31_SNOW_CLOUD = 460,
    TR_LIQUID_FULL = 255,
    SITE_P31_COUNT = 3100,
    SITE_P31_X = 3101,
    SITE_P31_X_CENTER = 3102,
    SITE_P31_TENTH_X = 3103,
    SITE_P31_LAVA = 3104,
    SITE_P31_STR = 3105,
    SITE_P31_STEPS = 3106,
    SITE_P31_BOOST = 3107,
    SITE_P31_NUM3 = 3108,
    SITE_P31_DIR = 3109,
    SITE_P31_VEL_X = 3110,
    SITE_P31_VEL_X_WIDE = 3111,
    SITE_P31_NUM3_WIDE = 3112,
    SITE_P31_VEL_Y = 3113,
    SITE_P31_SHRINK = 3114,
    SITE_P31_ACCEL_X = 3115,
    SITE_P31_ACCEL_Y = 3116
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

static int next_max_or_throw(tr_rng_stream_t *rng, int32_t max_exclusive,
                             uint32_t site, int32_t *out)
{
    if (max_exclusive < 0)
        return TR_WG_ERR_RANGE;
    *out = tr_rng_next_max(rng, max_exclusive, site);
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

static int abs_i32(int32_t x, int32_t *out)
{
    if (x == INT32_MIN)
        return TR_WG_ERR_RANGE;
    if (x < 0)
        *out = (int32_t)(0u - (uint32_t)x);
    else
        *out = x;
    return TR_WG_OK;
}

static int preflight_tables(const tr_worldgen_sim_t *sim)
{
    if (sim->tile_solid == NULL || sim->tile_solid_top == NULL)
        return TR_WG_ERR_INVAL;
    if (sim->tile_solid_len <= 0 || sim->tile_solid_top_len <= 0)
        return TR_WG_ERR_RANGE;
    return TR_WG_OK;
}

static int tile_id_at(const tr_world_t *w, int32_t x, int32_t y, size_t *id)
{
    if (!tr_worldgen_tile_in_array(w, x, y))
        return TR_WG_ERR_RANGE;
    *id = tr_tile_id(w, x, y);
    return TR_WG_OK;
}

static int tile_is_active(const tr_world_t *w, size_t id)
{
    return (w->state[id].bits & TR_STATE_ACTIVE) != 0;
}

static void tile_set_active(tr_world_t *w, size_t id, int on)
{
    if (on)
        w->state[id].bits |= TR_STATE_ACTIVE;
    else
        w->state[id].bits &= ~TR_STATE_ACTIVE;
}

/* Tile.lava: true sets type to 1. False clears bit 0 only. */
static void liquid_lava(tr_liquid_t *liq, int on)
{
    if (on) {
        uint8_t rest = (uint8_t)(liq->flags & (uint8_t)~TR_LIQUID_TYPE_MASK);
        liq->flags = (uint8_t)(rest | (uint8_t)TR_LIQUID_LAVA);
    } else {
        liq->flags = (uint8_t)(liq->flags & (uint8_t)~UINT8_C(1));
    }
}

/* INTEGRATE: candidate shared helper tr_utils_lerp_f64
 * Utils.Lerp, Utils.cs:53. */
static double utils_lerp(double value1, double value2, double amount)
{
    return value1 + (value2 - value1) * amount;
}

/* TileID.Sets.Clouds, TileID.cs:196. Length is TileID.Count. */
static int tile_is_cloud(uint16_t type, int *out)
{
    if ((int32_t)type >= TR_TILE_ID_COUNT_QUERY)
        return TR_WG_ERR_RANGE;
    *out = type == (uint16_t)TR_P31_CLOUD || type == (uint16_t)TR_P31_RAIN_CLOUD
        || type == (uint16_t)TR_P31_SNOW_CLOUD;
    return TR_WG_OK;
}

/* XNA Rectangle.Intersects. */
static int rect_intersects(tr_rect_i32_t a, int32_t x, int32_t y, int32_t w,
                           int32_t h)
{
    return x < cs_add(a.x, a.width) && a.x < cs_add(x, w)
        && y < cs_add(a.y, a.height) && a.y < cs_add(y, h);
}

static int spread_mud_grass(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                            int32_t *grass_spread)
{
    tr_tile_color_cache_t color;
    int rc;

    /* WorldGen.SpreadGrass, WorldGen.cs:55453. Defaults repeat true. */
    memset(&color, 0, sizeof(color));
    rc = tr_worldgen_spread_grass(sim, x, y, TR_TILE_MUD, TR_TILE_JUNGLE_GRASS,
                                  1, color, grass_spread);
    return rc;
}

static int maybe_spread_from_mud(tr_worldgen_sim_t *sim, size_t id, int32_t k,
                                 int32_t l, int32_t *grass_spread)
{
    uint16_t type;
    int rc;

    type = sim->world->tile_type[id];
    if (type != (uint16_t)TR_TILE_MUD && type != (uint16_t)TR_TILE_JUNGLE_GRASS)
        return TR_WG_OK;
    rc = spread_mud_grass(sim, cs_sub(k, 1), l, grass_spread);
    if (rc != TR_WG_OK)
        return rc;
    rc = spread_mud_grass(sim, cs_add(k, 1), l, grass_spread);
    if (rc != TR_WG_OK)
        return rc;
    return spread_mud_grass(sim, k, cs_add(l, 1), grass_spread);
}

static int walls_enclose(tr_worldgen_sim_t *sim, int32_t k, int32_t l, int *out)
{
    const tr_world_t *w = sim->world;
    size_t id;
    int rc;

    rc = tile_id_at(w, k, l, &id);
    if (rc != TR_WG_OK)
        return rc;
    if (w->wall_type[id] == 0) {
        *out = 0;
        return TR_WG_OK;
    }
    rc = tile_id_at(w, cs_sub(k, 1), l, &id);
    if (rc != TR_WG_OK)
        return rc;
    if (w->wall_type[id] == 0) {
        *out = 0;
        return TR_WG_OK;
    }
    rc = tile_id_at(w, cs_add(k, 1), l, &id);
    if (rc != TR_WG_OK)
        return rc;
    if (w->wall_type[id] == 0) {
        *out = 0;
        return TR_WG_OK;
    }
    rc = tile_id_at(w, k, cs_add(l, 1), &id);
    if (rc != TR_WG_OK)
        return rc;
    *out = w->wall_type[id] > 0;
    return TR_WG_OK;
}

/* INTEGRATE: candidate shared helper tr_worldgen_son_of_lakinater
 * WorldGen.SonOfLakinater, WorldGen.cs:59006-59139. */
static int son_of_lakinater(tr_worldgen_sim_t *sim, int32_t i, int32_t j)
{
    tr_world_t *w = sim->world;
    tr_rng_stream_t *rng = &sim->gen_rand;
    int32_t max_x = sim->identity.max_tiles_x;
    int32_t max_y = sim->identity.max_tiles_y;
    int lava = 0;
    int32_t draw;
    int32_t grass_spread = 0;
    double num;
    double num2;
    double num3;
    double num4;
    double num5;
    tr_vec2d_t vector2d;
    tr_vec2d_t vector2d2;
    int rc;

    /* getGoodWorldGen short-circuits the Next(3) lava roll. */
    if (sim->identity.for_the_worthy) {
        rc = next_max_or_throw(rng, 3, SITE_P31_LAVA, &draw);
        if (rc != TR_WG_OK)
            return rc;
        if (draw == 0)
            lava = 1;
    }
    rc = next_range_or_throw(rng, 15, 31, SITE_P31_STR, &draw);
    if (rc != TR_WG_OK)
        return rc;
    num = (double)draw * 1.0;
    rc = next_range_or_throw(rng, 30, 61, SITE_P31_STEPS, &draw);
    if (rc != TR_WG_OK)
        return rc;
    num2 = (double)draw;
    rc = next_max_or_throw(rng, 5, SITE_P31_BOOST, &draw);
    if (rc != TR_WG_OK)
        return rc;
    if (draw == 0) {
        num *= 1.3;
        num2 *= 1.3;
    }
    if (sim->identity.drunk) {
        num *= 1.3;
        num2 *= 1.3;
    }
    vector2d.x = (double)i;
    vector2d.y = (double)j;
    num3 = tr_rng_next_double(rng, SITE_P31_NUM3) * 0.002;
    memset(&vector2d2, 0, sizeof(vector2d2));
    rc = next_max_or_throw(rng, 4, SITE_P31_DIR, &draw);
    if (rc != TR_WG_OK)
        return rc;
    if (draw != 0) {
        rc = next_range_or_throw(rng, -15, 16, SITE_P31_VEL_X, &draw);
        if (rc != TR_WG_OK)
            return rc;
        vector2d2.x = (double)draw * 0.01;
    } else {
        rc = next_range_or_throw(rng, -50, 51, SITE_P31_VEL_X_WIDE, &draw);
        if (rc != TR_WG_OK)
            return rc;
        vector2d2.x = (double)draw * 0.01;
        num3 = tr_rng_next_double(rng, SITE_P31_NUM3_WIDE) * 0.004 + 0.001;
    }
    rc = next_max_or_throw(rng, 101, SITE_P31_VEL_Y, &draw);
    if (rc != TR_WG_OK)
        return rc;
    vector2d2.y = (double)draw * 0.01;
    num4 = num;
    num5 = num2;
    while (num > 3.0 && num2 > 0.0) {
        int32_t num6;
        int32_t num7;
        int32_t num8;
        int32_t num9;
        int32_t k;
        int32_t j1;
        double num14;

        rc = next_max_or_throw(rng, 11, SITE_P31_SHRINK, &draw);
        if (rc != TR_WG_OK)
            return rc;
        num -= (double)draw * 0.1;
        num2 -= 1.0;
        num6 = tr_f64_to_i32(vector2d.x - num * 4.0);
        num7 = tr_f64_to_i32(vector2d.x + num * 4.0);
        num8 = tr_f64_to_i32(vector2d.y - num * 3.0);
        num9 = tr_f64_to_i32(vector2d.y + num * 2.0);
        if (num6 < 0)
            num6 = 0;
        if (num7 > max_x)
            num7 = max_x;
        if (num8 < 0)
            num8 = 0;
        if (num9 > max_y)
            num9 = max_y;
        num4 = num;
        j1 = cs_add(j, 1);
        for (k = num6; k < num7; k = cs_add(k, 1)) {
            int32_t l;

            for (l = num8; l < num9; l = cs_add(l, 1)) {
                double value;
                double value2;
                double value3;
                double value4;
                double num10;
                int32_t num11;
                size_t id;
                int stay;
                int enclose;
                int cloud;
                int32_t abs_ki;
                int32_t abs_ln;
                double num12;
                double num13;

                value = fabs((double)k - vector2d.x) * 0.6;
                value2 = fabs((double)l - vector2d.y) * 1.4;
                value3 = fabs((double)k - vector2d.x) * 0.3;
                value4 = fabs((double)l - vector2d.y) * 5.0;
                value = utils_lerp(value, value3, num2 / num5);
                value2 = utils_lerp(value2, value4, num2 / num5);
                num10 = sqrt(value * value + value2 * value2);
                num11 = cs_add(j, 5);
                rc = tile_id_at(w, k, l, &id);
                if (rc != TR_WG_OK)
                    return rc;
                if (num10 < num4 * 0.4) {
                    if (l >= j) {
                        if (l <= j1) {
                            /* WorldGen.WillWaterPlacedHereStayPut,
                             * WorldGen.cs:58079. */
                            stay = tr_worldgen_will_water_placed_here_stay_put(
                                sim, k, l);
                            if (stay < 0)
                                return stay;
                            if (stay) {
                                w->liquid[id].amount = (uint8_t)TR_LIQUID_FULL;
                                liquid_lava(&w->liquid[id], lava);
                            }
                        } else {
                            w->liquid[id].amount = (uint8_t)TR_LIQUID_FULL;
                            liquid_lava(&w->liquid[id], lava);
                        }
                    }
                    tile_set_active(w, id, 0);
                    if (!sim->gen) {
                        /* WorldGen.SquareTileFrame, WorldGen.cs:59379. */
                        rc = tr_worldgen_square_tile_frame(sim, k, l, 1);
                        if (rc != TR_WG_OK)
                            return rc;
                    }
                    rc = maybe_spread_from_mud(sim, id, k, l, &grass_spread);
                    if (rc != TR_WG_OK)
                        return rc;
                } else if (l > j1 && num10 < num4
                           && w->liquid[id].amount == 0) {
                    if (fabs((double)k - vector2d.x) * 0.8 < num4) {
                        rc = walls_enclose(sim, k, l, &enclose);
                        if (rc != TR_WG_OK)
                            return rc;
                        if (enclose)
                            tile_set_active(w, id, 1);
                    }
                } else {
                    if (l >= j || num2 != num5 - 1.0
                        || !((double)l > sim->gen_world_surface_low - 20.0))
                        continue;
                    rc = tile_is_cloud(w->tile_type[id], &cloud);
                    if (rc != TR_WG_OK)
                        return rc;
                    if (cloud)
                        continue;
                    rc = abs_i32(cs_sub(k, i), &abs_ki);
                    if (rc != TR_WG_OK)
                        return rc;
                    rc = abs_i32(cs_sub(l, num11), &abs_ln);
                    if (rc != TR_WG_OK)
                        return rc;
                    value = (double)abs_ki * 0.7;
                    value2 = (double)abs_ln * 1.35;
                    num12 = num4 * 0.4;
                    num13 = (double)abs_ki / (double)cs_sub(num7, i);
                    num13 = 1.0 - num13;
                    num13 *= 2.3;
                    num13 *= num13;
                    num13 *= num13;
                    if (l < num11
                        && value < num12 + (double)abs_ln * 0.5 * num13) {
                        tile_set_active(w, id, 0);
                        rc = maybe_spread_from_mud(sim, id, k, l,
                                                   &grass_spread);
                        if (rc != TR_WG_OK)
                            return rc;
                    }
                }
            }
        }
        vector2d.x += vector2d2.x;
        vector2d.y += vector2d2.y;
        rc = next_range_or_throw(rng, -100, 101, SITE_P31_ACCEL_X, &draw);
        if (rc != TR_WG_OK)
            return rc;
        vector2d2.x += (double)draw * num3;
        rc = next_range_or_throw(rng, -100, 101, SITE_P31_ACCEL_Y, &draw);
        if (rc != TR_WG_OK)
            return rc;
        vector2d2.y += (double)draw * 0.01;
        if (vector2d2.x > 1.0)
            vector2d2.x = 1.0;
        if (vector2d2.x < -1.0)
            vector2d2.x = -1.0;
        if (vector2d2.y > 1.0)
            vector2d2.y = 1.0;
        num14 = 0.5 * (1.0 - num2 / num5);
        if (vector2d2.y < num14)
            vector2d2.y = num14;
    }
    return TR_WG_OK;
}

static int near_column(int32_t x, int32_t other, int32_t sep, int *out)
{
    int32_t d;
    int rc;

    rc = abs_i32(cs_sub(x, other), &d);
    if (rc != TR_WG_OK)
        return rc;
    *out = d < sep;
    return TR_WG_OK;
}

int tr_worldgen_pass_031_lakes(tr_worldgen_sim_t *sim,
                               tr_worldgen_lakes_workspace_t *workspace)
{
    const tr_world_t *w;
    int32_t max_x;
    int32_t lo;
    int32_t hi;
    int32_t n_min;
    int32_t n_max;
    int32_t num760;
    int32_t num761;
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
    w = sim->world;
    max_x = sim->identity.max_tiles_x;
    if (max_x > w->width || sim->identity.max_tiles_y > w->height)
        return TR_WG_ERR_RANGE;
    if (sim->num_lakes < 0 || sim->num_lakes > TR_WG_LAKE_CAP)
        return TR_WG_ERR_OVERFLOW;
    if (sim->m_cave_x == NULL || sim->m_cave_y == NULL)
        return TR_WG_ERR_INVAL;
    if (sim->tunnel_x == NULL)
        return TR_WG_ERR_INVAL;
    if (sim->num_mcaves < 0 || sim->num_mcaves > sim->m_cave_cap)
        return TR_WG_ERR_OVERFLOW;
    if (sim->num_tunnels < 0 || sim->num_tunnels > sim->tunnel_cap)
        return TR_WG_ERR_OVERFLOW;

    rc = conv_i32((double)max_x / 4200.0 * 3.0, &n_min);
    if (rc != TR_WG_OK)
        return rc;
    rc = conv_i32((double)max_x / 4200.0 * 6.0, &n_max);
    if (rc != TR_WG_OK)
        return rc;
    rc = next_range_or_throw(&sim->gen_rand, n_min, n_max, SITE_P31_COUNT,
                             &num760);
    if (rc != TR_WG_OK)
        return rc;

    lo = sim->lakes_beach_avoidance;
    hi = cs_sub(max_x, sim->lakes_beach_avoidance);

    for (num761 = 0; num761 < num760; num761 = cs_add(num761, 1)) {
        int32_t num762;

        if (sim->num_lakes >= TR_P31_MAX_LAKES_STOP)
            break;
        num762 = max_x / TR_P31_RETRY_DIV;
        while (num762 > 0) {
            int flag48 = 0;
            int32_t num763;
            int32_t num764;

            num762 = cs_sub(num762, 1);
            rc = next_range_or_throw(&sim->gen_rand, lo, hi, SITE_P31_X,
                                     &num763);
            if (rc != TR_WG_OK)
                return rc;
            if (sim->identity.tenth_anniversary && !sim->identity.remix) {
                int32_t tlo;
                int32_t thi;

                rc = conv_i32((double)max_x * 0.15, &tlo);
                if (rc != TR_WG_OK)
                    return rc;
                rc = conv_i32((double)max_x * 0.85, &thi);
                if (rc != TR_WG_OK)
                    return rc;
                rc = next_range_or_throw(&sim->gen_rand, tlo, thi,
                                         SITE_P31_TENTH_X, &num763);
                if (rc != TR_WG_OK)
                    return rc;
            } else {
                while ((double)num763 > (double)max_x * 0.45
                       && (double)num763 < (double)max_x * 0.55) {
                    rc = next_range_or_throw(&sim->gen_rand, lo, hi,
                                             SITE_P31_X_CENTER, &num763);
                    if (rc != TR_WG_OK)
                        return rc;
                }
            }

            for (num764 = 0; num764 < sim->num_lakes;
                 num764 = cs_add(num764, 1)) {
                int near;

                if (num764 < 0 || num764 >= TR_WG_LAKE_CAP)
                    return TR_WG_ERR_OVERFLOW;
                rc = near_column(num763, workspace->lake_x[num764],
                                 TR_P31_LAKE_SEP, &near);
                if (rc != TR_WG_OK)
                    return rc;
                if (near) {
                    flag48 = 1;
                    break;
                }
            }
            if (!flag48) {
                int32_t num765;

                for (num765 = 0; num765 < sim->num_mcaves;
                     num765 = cs_add(num765, 1)) {
                    int near;

                    if (num765 < 0 || num765 >= sim->m_cave_cap)
                        return TR_WG_ERR_OVERFLOW;
                    rc = near_column(num763, sim->m_cave_x[num765],
                                     TR_P31_MCAVE_SEP, &near);
                    if (rc != TR_WG_OK)
                        return rc;
                    if (near) {
                        flag48 = 1;
                        break;
                    }
                }
            }
            if (!flag48) {
                int32_t num766;

                for (num766 = 0; num766 < sim->num_tunnels;
                     num766 = cs_add(num766, 1)) {
                    int near;

                    if (num766 < 0 || num766 >= sim->tunnel_cap)
                        return TR_WG_ERR_OVERFLOW;
                    rc = near_column(num763, sim->tunnel_x[num766],
                                     TR_P31_TUNNEL_SEP, &near);
                    if (rc != TR_WG_OK)
                        return rc;
                    if (near) {
                        flag48 = 1;
                        break;
                    }
                }
            }

            if (!flag48) {
                int32_t num767;
                size_t id;

                rc = conv_i32(sim->gen_world_surface_low, &num767);
                if (rc != TR_WG_OK)
                    return rc;
                num767 = cs_sub(num767, TR_P31_SURF_SLACK);
                while (1) {
                    rc = tile_id_at(w, num763, num767, &id);
                    if (rc != TR_WG_OK)
                        return rc;
                    if (tile_is_active(w, id))
                        break;
                    if (num767 == INT32_MAX)
                        return TR_WG_ERR_RANGE;
                    num767 = cs_add(num767, 1);
                    if ((double)num767 >= sim->main_world_surface) {
                        flag48 = 1;
                        break;
                    }
                    rc = tile_id_at(w, num763, num767, &id);
                    if (rc != TR_WG_OK)
                        return rc;
                    if (w->wall_type[id] > 0) {
                        flag48 = 1;
                        break;
                    }
                }
                rc = tile_id_at(w, num763, num767, &id);
                if (rc != TR_WG_OK)
                    return rc;
                if (w->tile_type[id] == (uint16_t)TR_P31_SAND)
                    flag48 = 1;
                if (!flag48) {
                    int32_t num768 = TR_P31_EVIL_RAD;
                    int32_t num769;

                    for (num769 = cs_sub(num763, num768);
                         num769 <= cs_add(num763, num768);
                         num769 = cs_add(num769, 1)) {
                        int32_t num770;

                        for (num770 = cs_sub(num767, num768);
                             num770 <= cs_add(num767, num768);
                             num770 = cs_add(num770, 1)) {
                            uint16_t t;

                            rc = tile_id_at(w, num769, num770, &id);
                            if (rc != TR_WG_OK)
                                return rc;
                            t = w->tile_type[id];
                            if (t == (uint16_t)TR_P31_CRIMSTONE
                                || t == (uint16_t)TR_P31_EBONSTONE) {
                                flag48 = 1;
                                break;
                            }
                        }
                    }
                    if (!flag48) {
                        int32_t num771 = num767;
                        int sl;
                        int sr;

                        num768 = TR_P31_SOLID_PAD;
                        sl = tr_worldgen_solid_tile(sim, cs_sub(num763, num768),
                                                    num767, 0);
                        sr = tr_worldgen_solid_tile(sim, cs_add(num763, num768),
                                                    num767, 0);
                        if (sl < 0)
                            return sl;
                        if (sr < 0)
                            return sr;
                        while (!sl || !sr) {
                            if (num767 == INT32_MAX)
                                return TR_WG_ERR_RANGE;
                            num767 = cs_add(num767, 1);
                            if ((double)num767 > sim->main_world_surface - 50.0)
                                flag48 = 1;
                            sl = tr_worldgen_solid_tile(
                                sim, cs_sub(num763, num768), num767, 0);
                            sr = tr_worldgen_solid_tile(
                                sim, cs_add(num763, num768), num767, 0);
                            if (sl < 0)
                                return sl;
                            if (sr < 0)
                                return sr;
                        }
                        if (cs_sub(num767, num771) <= TR_P31_DROP_MAX) {
                            int32_t num772;

                            num768 = TR_P31_SKY_RAD;
                            for (num772 = cs_sub(num763, num768);
                                 num772 <= cs_add(num763, num768);
                                 num772 = cs_add(num772, 1)) {
                                int32_t num773 = cs_sub(num767, TR_P31_SKY_PAD);

                                rc = tile_id_at(w, num772, num773, &id);
                                if (rc != TR_WG_OK)
                                    return rc;
                                if (tile_is_active(w, id)
                                    || w->wall_type[id] > 0)
                                    flag48 = 1;
                            }
                            if (!flag48) {
                                int32_t num774 = 0;
                                int32_t num775;
                                int32_t num777;
                                int32_t y_hi;

                                y_hi = cs_add(num767, cs_mul(num768, 2));
                                for (num775 = cs_sub(num763, num768);
                                     num775 <= cs_add(num763, num768);
                                     num775 = cs_add(num775, 1)) {
                                    int32_t num776;

                                    for (num776 = num767; num776 <= y_hi;
                                         num776 = cs_add(num776, 1)) {
                                        int solid;

                                        solid = tr_worldgen_solid_tile(
                                            sim, num775, num776, 0);
                                        if (solid < 0)
                                            return solid;
                                        if (solid)
                                            num774 = cs_add(num774, 1);
                                    }
                                }
                                num777 = cs_mul(cs_add(cs_mul(num768, 2), 1),
                                                cs_add(cs_mul(num768, 2), 1));
                                if (!((double)num774 < (double)num777 * 0.8)
                                    && !rect_intersects(
                                        sim->underground_desert_location,
                                        cs_sub(num763, TR_P31_DESERT_PAD),
                                        cs_sub(num767, TR_P31_DESERT_PAD),
                                        TR_P31_DESERT_SPAN,
                                        TR_P31_DESERT_SPAN)) {
                                    rc = son_of_lakinater(sim, num763, num767);
                                    if (rc != TR_WG_OK)
                                        return rc;
                                    if (sim->num_lakes < 0
                                        || sim->num_lakes >= TR_WG_LAKE_CAP)
                                        return TR_WG_ERR_OVERFLOW;
                                    workspace->lake_x[sim->num_lakes] = num763;
                                    sim->num_lakes = cs_add(sim->num_lakes, 1);
                                    break;
                                }
                            }
                        }
                    }
                }
            }
        }
    }
    return TR_WG_OK;
}
