#include "terraria/worldgen_cave_tunnels.h"

#include <math.h>
#include <stdint.h>

#include "terraria/numeric.h"
#include "terraria/world.h"
#include "terraria/worldgen_terrain_runners.h"

enum {
    SITE_CV_KIND = 1450,
    SITE_CV_COUNT0 = 1451,
    SITE_CV_DIR = 1452,
    SITE_CV_SIGN_X = 1453,
    SITE_CV_SIGN_Y = 1454,
    SITE_CV_STEPS0 = 1455,
    SITE_CV_SIZE0 = 1456,
    SITE_CV_JITTER_X = 1457,
    SITE_CV_JITTER_Y = 1458,
    SITE_CV_DIR2 = 1459,
    SITE_CV_SIGN2_X = 1460,
    SITE_CV_SIGN2_Y = 1461,
    SITE_CV_STEPS2 = 1462,
    SITE_CV_SIZE2 = 1463,
    SITE_CV_TR_STR = 1464,
    SITE_CV_TR_STEPS = 1465,
    SITE_CV_COUNT1 = 1466,
    SITE_CV_STEPS1 = 1467,
    SITE_CV_SIZE1 = 1468,
    SITE_DT_MANHATTAN = 1470,
    SITE_DT_SIZE = 1471,
    SITE_DT_ACCEL_X = 1472,
    SITE_DT_ACCEL_Y = 1473
};

enum { DT_CELL_CAP = 1048576 };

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

static int32_t cs_mul(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a * (uint32_t)b);
}

/* Terraria.Utils.Clamp via IComparable.CompareTo. */
static double utils_clamp(double value, double min, double max)
{
    if (value > max || (isnan(max) && !isnan(value)))
        return max;
    if (value < min || (isnan(value) && !isnan(min)))
        return min;
    return value;
}

static void clamp_dir(double *x, double *y)
{
    if (*x < -1.5)
        *x = -1.5;
    if (*x > 1.5)
        *x = 1.5;
    if (*y < -1.5)
        *y = -1.5;
    if (*y > 1.5)
        *y = 1.5;
}

static void signed_unit_dir(tr_rng_stream_t *rng, uint32_t dir_site,
                            uint32_t sign_x_site, uint32_t sign_y_site,
                            double *out_x, double *out_y)
{
    double ax;
    double ay;

    ax = (double)tr_rng_next_max(rng, 100, dir_site) * 0.01;
    ay = 1.0 - ax;
    if (tr_rng_next_max(rng, 2, sign_x_site) == 0)
        ax = 0.0 - ax;
    if (tr_rng_next_max(rng, 2, sign_y_site) == 0)
        ay = 0.0 - ay;
    *out_x = ax;
    *out_y = ay;
}

int tr_worldgen_dig_tunnel(tr_worldgen_sim_t *sim, double x, double y,
                           double x_dir, double y_dir, int32_t steps,
                           int32_t size, bool wet, tr_vec2d_t *out_pos)
{
    tr_world_t *world;
    tr_rng_stream_t *rng;
    int32_t max_x;
    int32_t max_y;
    int32_t i;
    double num;
    double num2;
    double num3;
    double num4;
    double num5;
    int32_t size2;

    if (require_world(sim) != TR_WG_OK)
        return TR_WG_ERR_INVAL;
    if (out_pos == NULL)
        return TR_WG_ERR_INVAL;

    world = sim->world;
    rng = &sim->gen_rand;
    max_x = world->width;
    max_y = world->height;
    num = x;
    num2 = y;
    num3 = 0.0;
    num4 = 0.0;
    num5 = (double)size;
    num = utils_clamp(num, num5 + 1.0, (double)max_x - num5 - 1.0);
    num2 = utils_clamp(num2, num5 + 1.0, (double)max_y - num5 - 1.0);
    size2 = cs_mul(size, 2);

    for (i = 0; i < steps; i++) {
        int32_t j;
        uint32_t seen = 0;

        j = tr_f64_to_i32(num - num5);
        for (; (double)j <= num + num5; ) {
            int32_t k;

            k = tr_f64_to_i32(num2 - num5);
            for (; (double)k <= num2 + num5; ) {
                double dist;
                double limit;
                int32_t jitter;

                if (seen >= (uint32_t)DT_CELL_CAP)
                    return TR_WG_ERR_RANGE;
                seen++;
                dist = fabs((double)j - num) + fabs((double)k - num2);
                jitter = tr_rng_next_range(rng, -10, 11, SITE_DT_MANHATTAN);
                limit = num5 * (1.0 + (double)jitter * 0.005);
                if (dist < limit && j >= 0 && j < max_x && k >= 0
                    && k < max_y) {
                    size_t id = tr_tile_id(world, j, k);

                    world->state[id].bits &= ~TR_STATE_ACTIVE;
                    if (wet)
                        world->liquid[id].amount = (uint8_t)255;
                }
                if (k == INT32_MAX)
                    return TR_WG_ERR_RANGE;
                k = (int32_t)((uint32_t)k + 1u);
            }
            if (j == INT32_MAX)
                return TR_WG_ERR_RANGE;
            j = (int32_t)((uint32_t)j + 1u);
        }

        num5 += (double)tr_rng_next_range(rng, -50, 51, SITE_DT_SIZE) * 0.03;
        if (num5 < (double)size * 0.6)
            num5 = (double)size * 0.6;
        if (num5 > (double)size2)
            num5 = (double)size2;

        num3 += (double)tr_rng_next_range(rng, -20, 21, SITE_DT_ACCEL_X) * 0.01;
        num4 += (double)tr_rng_next_range(rng, -20, 21, SITE_DT_ACCEL_Y) * 0.01;
        if (num3 < -1.0)
            num3 = -1.0;
        if (num3 > 1.0)
            num3 = 1.0;
        if (num4 < -1.0)
            num4 = -1.0;
        if (num4 > 1.0)
            num4 = 1.0;
        num += (x_dir + num3) * 0.6;
        num2 += (y_dir + num4) * 0.6;
    }

    out_pos->x = num;
    out_pos->y = num2;
    return TR_WG_OK;
}

int tr_worldgen_caverer(tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    tr_rng_stream_t *rng;
    int kind;
    int32_t n;
    int32_t i;
    double dir_x;
    double dir_y;
    tr_vec2d_t pos;
    int rc;

    if (require_world(sim) != TR_WG_OK)
        return TR_WG_ERR_INVAL;

    rng = &sim->gen_rand;
    kind = tr_rng_next_max(rng, 2, SITE_CV_KIND);
    pos.x = (double)x;
    pos.y = (double)y;

    if (kind == 0) {
        n = tr_rng_next_range(rng, 7, 9, SITE_CV_COUNT0);
        signed_unit_dir(rng, SITE_CV_DIR, SITE_CV_SIGN_X, SITE_CV_SIGN_Y,
                        &dir_x, &dir_y);
        for (i = 0; i < n; i++) {
            int32_t steps;
            int32_t size;
            double branch_x;
            double branch_y;
            tr_vec2d_t branch;
            int32_t tx;
            int32_t ty;
            int32_t str;
            int32_t tr_steps;

            steps = tr_rng_next_range(rng, 6, 20, SITE_CV_STEPS0);
            size = tr_rng_next_range(rng, 4, 9, SITE_CV_SIZE0);
            rc = tr_worldgen_dig_tunnel(sim, pos.x, pos.y, dir_x, dir_y, steps,
                                        size, false, &pos);
            if (rc != TR_WG_OK)
                return rc;
            dir_x += (double)tr_rng_next_range(rng, -20, 21, SITE_CV_JITTER_X)
                * 0.1;
            dir_y += (double)tr_rng_next_range(rng, -20, 21, SITE_CV_JITTER_Y)
                * 0.1;
            clamp_dir(&dir_x, &dir_y);
            signed_unit_dir(rng, SITE_CV_DIR2, SITE_CV_SIGN2_X, SITE_CV_SIGN2_Y,
                            &branch_x, &branch_y);
            steps = tr_rng_next_range(rng, 30, 50, SITE_CV_STEPS2);
            size = tr_rng_next_range(rng, 3, 6, SITE_CV_SIZE2);
            rc = tr_worldgen_dig_tunnel(sim, pos.x, pos.y, branch_x, branch_y,
                                        steps, size, false, &branch);
            if (rc != TR_WG_OK)
                return rc;
            tx = tr_f64_to_i32(branch.x);
            ty = tr_f64_to_i32(branch.y);
            str = tr_rng_next_range(rng, 10, 20, SITE_CV_TR_STR);
            tr_steps = tr_rng_next_range(rng, 5, 10, SITE_CV_TR_STEPS);
            rc = tr_worldgen_tile_runner(sim, tx, ty, (double)str, tr_steps, -1,
                                         false, 0.0, 0.0, false, true, -1);
            if (rc != TR_WG_OK)
                return rc;
        }
        return TR_WG_OK;
    }

    if (kind == 1) {
        n = tr_rng_next_range(rng, 15, 30, SITE_CV_COUNT1);
        signed_unit_dir(rng, SITE_CV_DIR, SITE_CV_SIGN_X, SITE_CV_SIGN_Y,
                        &dir_x, &dir_y);
        for (i = 0; i < n; i++) {
            int32_t steps;
            int32_t size;

            steps = tr_rng_next_range(rng, 5, 15, SITE_CV_STEPS1);
            size = tr_rng_next_range(rng, 2, 6, SITE_CV_SIZE1);
            rc = tr_worldgen_dig_tunnel(sim, pos.x, pos.y, dir_x, dir_y, steps,
                                        size, true, &pos);
            if (rc != TR_WG_OK)
                return rc;
            dir_x += (double)tr_rng_next_range(rng, -20, 21, SITE_CV_JITTER_X)
                * 0.1;
            dir_y += (double)tr_rng_next_range(rng, -20, 21, SITE_CV_JITTER_Y)
                * 0.1;
            clamp_dir(&dir_x, &dir_y);
        }
        return TR_WG_OK;
    }

    return TR_WG_OK;
}
