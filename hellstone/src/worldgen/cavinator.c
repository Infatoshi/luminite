#include "terraria/worldgen_cavinator.h"

#include <math.h>
#include <stdint.h>

#include "terraria/numeric.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_tile_rules.h"

enum {
    TR_TILE_SAND = 53,
    SITE_P34_OPEN_SIZE = 3400,
    SITE_P34_OPEN_DIR = 3401,
    SITE_P34_OPEN_KEEP = 3402,
    SITE_P34_OPEN_STR = 3403,
    SITE_P34_OPEN_ACCEL_X = 3404,
    SITE_P34_OPEN_ACCEL_Y = 3405,
    SITE_P34_CAV_SIZE = 3406,
    SITE_P34_CAV_DIR = 3407,
    SITE_P34_CAV_LEN = 3408,
    SITE_P34_CAV_VEL_Y = 3409,
    SITE_P34_CAV_STR = 3410,
    SITE_P34_CAV_ACCEL_X = 3411,
    SITE_P34_CAV_ACCEL_Y = 3412
};

_Static_assert(TR_TILE_SAND == 53, "Cavinator skips TileID.Sand 53");

static int32_t cs_add(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a + (uint32_t)b);
}

static int32_t cs_sub(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a - (uint32_t)b);
}

static int require_sim(const tr_worldgen_sim_t *sim)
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

static int tile_active(const tr_world_t *w, size_t id)
{
    return (w->state[id].bits & TR_STATE_ACTIVE) != 0;
}

static void tile_set_active_false(tr_world_t *w, size_t id)
{
    w->state[id].bits &= ~TR_STATE_ACTIVE;
}

static int in_main_tile(const tr_worldgen_sim_t *sim, int32_t x, int32_t y)
{
    if (!tr_worldgen_tile_in_array(sim->world, x, y))
        return 0;
    if (x < 0 || y < 0)
        return 0;
    if (x >= sim->identity.max_tiles_x || y >= sim->identity.max_tiles_y)
        return 0;
    return 1;
}

static int can_clear_or_throw(int32_t type, int *ok)
{
    if (type < 0 || type >= TR_TILE_ID_COUNT)
        return TR_WG_ERR_RANGE;
    *ok = tr_tile_can_be_cleared_during_generation(type);
    return TR_WG_OK;
}

/* WorldGen.cs 59258-59282 / 59328-59351: clamp the AABB, draw strength,
 * then the k,l ellipse. skip_sand is Cavinator's type != 53. */
static int carve_ellipse(tr_worldgen_sim_t *sim, double cx, double cy,
                         double num, uint32_t str_site, int skip_sand)
{
    tr_world_t *w;
    int32_t max_x;
    int32_t max_y;
    int32_t num5;
    int32_t num6;
    int32_t num7;
    int32_t num8;
    int32_t str;
    int32_t k;
    double num2;
    int rc;

    w = sim->world;
    max_x = sim->identity.max_tiles_x;
    max_y = sim->identity.max_tiles_y;
    num5 = tr_f64_to_i32(cx - num * 0.5);
    num6 = tr_f64_to_i32(cx + num * 0.5);
    num7 = tr_f64_to_i32(cy - num * 0.5);
    num8 = tr_f64_to_i32(cy + num * 0.5);
    if (num5 < 0)
        num5 = 0;
    if (num6 > max_x)
        num6 = max_x;
    if (num7 < 0)
        num7 = 0;
    if (num8 > max_y)
        num8 = max_y;
    rc = next_range_or_throw(&sim->gen_rand, 80, 120, str_site, &str);
    if (rc != TR_WG_OK)
        return rc;
    num2 = num * (double)str * 0.01;
    for (k = num5; k < num6; k = cs_add(k, 1)) {
        int32_t l;

        for (l = num7; l < num8; l = cs_add(l, 1)) {
            double num9;
            double num10;
            size_t id;
            int32_t type;
            int can;

            num9 = fabs((double)k - cx);
            num10 = fabs((double)l - cy);
            if (!(sqrt(num9 * num9 + num10 * num10) < num2 * 0.4))
                continue;
            if (!in_main_tile(sim, k, l))
                return TR_WG_ERR_RANGE;
            id = tr_tile_id(w, k, l);
            type = (int32_t)w->tile_type[id];
            rc = can_clear_or_throw(type, &can);
            if (rc != TR_WG_OK)
                return rc;
            if (!can)
                continue;
            if (skip_sand && type == TR_TILE_SAND)
                continue;
            tile_set_active_false(w, id);
        }
    }
    return TR_WG_OK;
}

int tr_worldgen_cavinator(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                          int32_t steps)
{
    tr_rng_stream_t *rng;
    int32_t size_i;
    int32_t dir_draw;
    int32_t num3;
    int32_t num4;
    int32_t vel_y_i;
    double num;
    double pos_x;
    double pos_y;
    double vel_x;
    double vel_y;
    int rc;

    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = require_standard_secret_flags(sim);
    if (rc != TR_WG_OK)
        return rc;
    rng = &sim->gen_rand;
    rc = next_range_or_throw(rng, 7, 15, SITE_P34_CAV_SIZE, &size_i);
    if (rc != TR_WG_OK)
        return rc;
    num = (double)size_i;
    num3 = 1;
    rc = next_max_or_throw(rng, 2, SITE_P34_CAV_DIR, &dir_draw);
    if (rc != TR_WG_OK)
        return rc;
    if (dir_draw == 0)
        num3 = -1;
    pos_x = (double)i;
    pos_y = (double)j;
    rc = next_range_or_throw(rng, 20, 40, SITE_P34_CAV_LEN, &num4);
    if (rc != TR_WG_OK)
        return rc;
    rc = next_range_or_throw(rng, 10, 20, SITE_P34_CAV_VEL_Y, &vel_y_i);
    if (rc != TR_WG_OK)
        return rc;
    vel_y = (double)vel_y_i * 0.01;
    vel_x = (double)num3;
    while (num4 > 0) {
        int32_t ax;
        int32_t ay;

        num4 = cs_sub(num4, 1);
        rc = carve_ellipse(sim, pos_x, pos_y, num, SITE_P34_CAV_STR, 1);
        if (rc != TR_WG_OK)
            return rc;
        pos_x += vel_x;
        pos_y += vel_y;
        rc = next_range_or_throw(rng, -10, 11, SITE_P34_CAV_ACCEL_X, &ax);
        if (rc != TR_WG_OK)
            return rc;
        rc = next_range_or_throw(rng, -10, 11, SITE_P34_CAV_ACCEL_Y, &ay);
        if (rc != TR_WG_OK)
            return rc;
        vel_x += (double)ax * 0.05;
        vel_y += (double)ay * 0.05;
        if (vel_x > (double)num3 + 0.5)
            vel_x = (double)num3 + 0.5;
        if (vel_x < (double)num3 - 0.5)
            vel_x = (double)num3 - 0.5;
        if (vel_y > 2.0)
            vel_y = 2.0;
        if (vel_y < 0.0)
            vel_y = 0.0;
    }
    if (steps > 0
        && (double)tr_f64_to_i32(pos_y) < sim->main_rock_layer + 50.0) {
        int32_t nx;
        int32_t ny;

        nx = tr_f64_to_i32(pos_x);
        ny = tr_f64_to_i32(pos_y);
        return tr_worldgen_cavinator(sim, nx, ny, cs_sub(steps, 1));
    }
    return TR_WG_OK;
}

int tr_worldgen_cave_openater(tr_worldgen_sim_t *sim, int32_t i, int32_t j)
{
    tr_world_t *w;
    tr_rng_stream_t *rng;
    int32_t size_i;
    int32_t dir_draw;
    int32_t keep_draw;
    int32_t num3;
    int32_t num4;
    double num;
    double pos_x;
    double pos_y;
    double vel_x;
    double vel_y;
    int rc;

    rc = require_sim(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = require_standard_secret_flags(sim);
    if (rc != TR_WG_OK)
        return rc;
    w = sim->world;
    rng = &sim->gen_rand;
    rc = next_range_or_throw(rng, 7, 12, SITE_P34_OPEN_SIZE, &size_i);
    if (rc != TR_WG_OK)
        return rc;
    num = (double)size_i;
    num3 = 1;
    rc = next_max_or_throw(rng, 2, SITE_P34_OPEN_DIR, &dir_draw);
    if (rc != TR_WG_OK)
        return rc;
    if (dir_draw == 0)
        num3 = -1;
    rc = next_max_or_throw(rng, 10, SITE_P34_OPEN_KEEP, &keep_draw);
    if (rc != TR_WG_OK)
        return rc;
    if (keep_draw != 0)
        num3 = (i < sim->identity.max_tiles_x / 2) ? 1 : -1;
    pos_x = (double)i;
    pos_y = (double)j;
    num4 = 100;
    vel_y = 0.0;
    vel_x = (double)num3;
    while (num4 > 0) {
        int32_t tx;
        int32_t ty;
        int32_t ax;
        int32_t ay;
        size_t id;

        tx = tr_f64_to_i32(pos_x);
        ty = tr_f64_to_i32(pos_y);
        if (!in_main_tile(sim, tx, ty))
            return TR_WG_ERR_RANGE;
        id = tr_tile_id(w, tx, ty);
        if (w->wall_type[id] == 0)
            num4 = 0;
        else if (tile_active(w, id)) {
            int can;

            rc = can_clear_or_throw((int32_t)w->tile_type[id], &can);
            if (rc != TR_WG_OK)
                return rc;
            if (!can)
                num4 = 0;
        }
        num4 = cs_sub(num4, 1);
        rc = carve_ellipse(sim, pos_x, pos_y, num, SITE_P34_OPEN_STR, 0);
        if (rc != TR_WG_OK)
            return rc;
        pos_x += vel_x;
        pos_y += vel_y;
        rc = next_range_or_throw(rng, -10, 11, SITE_P34_OPEN_ACCEL_X, &ax);
        if (rc != TR_WG_OK)
            return rc;
        rc = next_range_or_throw(rng, -10, 11, SITE_P34_OPEN_ACCEL_Y, &ay);
        if (rc != TR_WG_OK)
            return rc;
        vel_x += (double)ax * 0.05;
        vel_y += (double)ay * 0.05;
        if (vel_x > (double)num3 + 0.5)
            vel_x = (double)num3 + 0.5;
        if (vel_x < (double)num3 - 0.5)
            vel_x = (double)num3 - 0.5;
        if (vel_y > 0.0)
            vel_y = 0.0;
        if (vel_y < -0.5)
            vel_y = -0.5;
    }
    return TR_WG_OK;
}
