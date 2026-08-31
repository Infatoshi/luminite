#include "terraria/worldgen_pass_018_jungle.h"

#include <math.h>
#include <stdint.h>

#include "terraria/numeric.h"
#include "terraria/world.h"
#include "terraria/worldgen_mud_wall_runner.h"
#include "terraria/worldgen_pass_015_support.h"
#include "terraria/worldgen_terrain_runners.h"

enum {
    TR_TILE_STONE = 1,
    TR_TILE_MUD = 59,
    TR_WALL_MUD_UNSAFE = 15,
    TR_WALL_JUNGLE_UNSAFE = 64,
    SITE_P18_MOVE_X = 1800,
    SITE_P18_MOVE_Y = 1801,
    SITE_P18_MUD_STR = 1802,
    SITE_P18_MUD_STEPS = 1803,
    SITE_P18_GEM_DX = 1804,
    SITE_P18_GEM_DY = 1805,
    SITE_P18_GEM_STR = 1806,
    SITE_P18_GEM_STEPS = 1807,
    SITE_P18_GEM_TYPE = 1808,
    SITE_P18_CENTER_STR = 1809,
    SITE_P18_TUN_WIDTH = 1810,
    SITE_P18_TUN_VX = 1811,
    SITE_P18_TUN_VY = 1812,
    SITE_P18_TUN_WJIT = 1813,
    SITE_P18_TUN_THRESH = 1814,
    SITE_P18_TUN_BRANCH = 1815,
    SITE_P18_TUN_DIR = 1816,
    SITE_P18_TUN_BR_STR = 1817,
    SITE_P18_TUN_BR_STEPS = 1818,
    SITE_P18_TUN_AY = 1819,
    SITE_P18_TUN_AX = 1820,
    SITE_P18_TUN_AX_L = 1821,
    SITE_P18_TUN_AX_R = 1822,
    SITE_P18_HOLE_X = 1823,
    SITE_P18_HOLE_Y = 1824,
    SITE_P18_HOLE_XR = 1825,
    SITE_P18_HOLE_YR = 1826,
    SITE_P18_FIN_DX = 1827,
    SITE_P18_FIN_DY = 1828,
    SITE_P18_FIN_STR = 1829,
    SITE_P18_FIN_STEPS = 1830,
    SITE_P18_NEG_X = 1831,
    SITE_P18_NEG_Y = 1832,
    SITE_P18_NEG_XR = 1833,
    SITE_P18_NEG_YR = 1834,
    SITE_P18_NEG_DX = 1835,
    SITE_P18_NEG_DY = 1836,
    SITE_P18_NEG_TYPE = 1837,
    SITE_P18_NEG_STR = 1838,
    SITE_P18_NEG_STEPS = 1839,
    SITE_P18_STN_X = 1840,
    SITE_P18_STN_Y = 1841,
    SITE_P18_STN_XR = 1842,
    SITE_P18_STN_YR = 1843,
    SITE_P18_STN_STR = 1844,
    SITE_P18_STN_STEPS = 1845,
    SITE_P18_STN_GEM_GATE = 1846,
    SITE_P18_STN_GEM_TYPE = 1847,
    SITE_P18_STN_GEM_DX = 1848,
    SITE_P18_STN_GEM_DY = 1849,
    SITE_P18_STN_GEM_STR = 1860,
    SITE_P18_STN_GEM_STEPS = 1861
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

/* Utils.Clamp<int>: compare to max first, then min. min > max is not swapped. */
static int32_t cs_clamp_i32(int32_t value, int32_t min_v, int32_t max_v)
{
    if (value > max_v)
        return max_v;
    if (value < min_v)
        return min_v;
    return value;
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
    if (sim->identity.max_tiles_x <= 0 || sim->identity.max_tiles_y <= 0)
        return TR_WG_ERR_INVAL;
    return TR_WG_OK;
}

/* UnifiedRandom.Next(min, max) throws only when min > max. */
static int next_range_or_throw(tr_rng_stream_t *rng, int32_t min_inclusive,
                               int32_t max_exclusive, uint32_t site,
                               int32_t *out)
{
    if (min_inclusive > max_exclusive)
        return TR_WG_ERR_RANGE;
    *out = tr_rng_next_range(rng, min_inclusive, max_exclusive, site);
    return TR_WG_OK;
}

/* UnifiedRandom.Next(max) throws when maxValue < 0. */
static int next_max_or_throw(tr_rng_stream_t *rng, int32_t max_exclusive,
                             uint32_t site, int32_t *out)
{
    if (max_exclusive < 0)
        return TR_WG_ERR_RANGE;
    *out = tr_rng_next_max(rng, max_exclusive, site);
    return TR_WG_OK;
}

static int in_world(const tr_world_t *w, int32_t x, int32_t y)
{
    return x >= 0 && y >= 0 && x < w->width && y < w->height;
}

static int call_tile_runner(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                            double strength, int32_t steps, int32_t type,
                            int add_tile, double speed_x, double speed_y,
                            int no_y_change)
{
    return tr_worldgen_tile_runner(sim, i, j, strength, steps, type,
                                   add_tile ? true : false, speed_x, speed_y,
                                   no_y_change ? true : false, true, -1);
}

static int apply_random_movement(tr_worldgen_sim_t *sim, int32_t *x, int32_t *y,
                                 int32_t x_range, int32_t y_range,
                                 double world_scale)
{
    tr_rng_stream_t *rng = &sim->gen_rand;
    int32_t dx;
    int32_t dy;
    int32_t lo;
    int32_t hi;
    int rc;

    lo = tr_f64_to_i32((double)cs_sub(0, x_range) * world_scale);
    hi = cs_add(1, tr_f64_to_i32((double)x_range * world_scale));
    rc = next_range_or_throw(rng, lo, hi, SITE_P18_MOVE_X, &dx);
    if (rc != TR_WG_OK)
        return rc;
    *x = cs_add(*x, dx);

    lo = tr_f64_to_i32((double)cs_sub(0, y_range) * world_scale);
    hi = cs_add(1, tr_f64_to_i32((double)y_range * world_scale));
    rc = next_range_or_throw(rng, lo, hi, SITE_P18_MOVE_Y, &dy);
    if (rc != TR_WG_OK)
        return rc;
    *y = cs_add(*y, dy);
    *y = cs_clamp_i32(*y, tr_f64_to_i32(sim->main_rock_layer),
                      sim->identity.max_tiles_y);
    return TR_WG_OK;
}

static int place_first_pass_mud(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                                int32_t x_speed_scale, double world_scale)
{
    tr_rng_stream_t *rng = &sim->gen_rand;
    int32_t str;
    int32_t steps;
    int32_t lo;
    int32_t hi;
    double speed_x;
    int rc;

    lo = tr_f64_to_i32(250.0 * world_scale);
    hi = tr_f64_to_i32(500.0 * world_scale);
    rc = next_range_or_throw(rng, lo, hi, SITE_P18_MUD_STR, &str);
    if (rc != TR_WG_OK)
        return rc;
    rc = next_range_or_throw(rng, 50, 150, SITE_P18_MUD_STEPS, &steps);
    if (rc != TR_WG_OK)
        return rc;
    speed_x = (double)cs_mul(sim->dungeon_side, x_speed_scale);
    sim->mud_wall = true;
    rc = call_tile_runner(sim, x, y, (double)str, steps, TR_TILE_MUD, 0,
                          speed_x, 0.0, 0);
    if (rc != TR_WG_OK)
        return rc;
    sim->mud_wall = false;
    return TR_WG_OK;
}

static int place_gems_at(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                         int32_t base_gem, int32_t gem_variants,
                         double world_scale)
{
    tr_rng_stream_t *rng = &sim->gen_rand;
    int32_t i;
    int32_t rad;
    int32_t lo;
    int32_t hi;

    rad = tr_f64_to_i32(125.0 * world_scale);
    lo = cs_sub(0, rad);
    hi = rad;
    for (i = 0; (double)i < 6.0 * world_scale; i++) {
        int32_t dx;
        int32_t dy;
        int32_t str;
        int32_t steps;
        int32_t type;
        int32_t gx;
        int32_t gy;
        int rc;

        rc = next_range_or_throw(rng, lo, hi, SITE_P18_GEM_DX, &dx);
        if (rc != TR_WG_OK)
            return rc;
        gx = cs_add(x, dx);
        rc = next_range_or_throw(rng, lo, hi, SITE_P18_GEM_DY, &dy);
        if (rc != TR_WG_OK)
            return rc;
        gy = cs_add(y, dy);
        rc = next_range_or_throw(rng, 3, 7, SITE_P18_GEM_STR, &str);
        if (rc != TR_WG_OK)
            return rc;
        rc = next_range_or_throw(rng, 3, 8, SITE_P18_GEM_STEPS, &steps);
        if (rc != TR_WG_OK)
            return rc;
        rc = next_range_or_throw(rng, base_gem, cs_add(base_gem, gem_variants),
                                 SITE_P18_GEM_TYPE, &type);
        if (rc != TR_WG_OK)
            return rc;
        rc = call_tile_runner(sim, gx, gy, (double)str, steps, type, 0, 0.0,
                              0.0, 0);
        if (rc != TR_WG_OK)
            return rc;
    }
    return TR_WG_OK;
}

/*
 * One position of the C# && chain:
 *   Main.tile[x, y].wall == 0 && !Main.tile[x, y].active()
 * Wall is read first. active() runs only when wall == 0. Tilemap throws on
 * OOB, so this returns RANGE without reading further positions.
 */
static int tunnel_pos_open(const tr_world_t *w, int32_t x, int32_t y, int *open)
{
    size_t id;

    if (!in_world(w, x, y))
        return TR_WG_ERR_RANGE;
    id = tr_tile_id(w, x, y);
    if (w->wall_type[id] != 0) {
        *open = 0;
        return TR_WG_OK;
    }
    if ((w->state[id].bits & TR_STATE_ACTIVE) != 0) {
        *open = 0;
        return TR_WG_OK;
    }
    *open = 1;
    return TR_WG_OK;
}

static int generate_tunnel_to_surface(tr_worldgen_sim_t *sim, int32_t i,
                                      int32_t j)
{
    tr_world_t *world = sim->world;
    tr_rng_stream_t *rng = &sim->gen_rand;
    int32_t max_x = sim->identity.max_tiles_x;
    int32_t max_y = sim->identity.max_tiles_y;
    int32_t clamp_x_hi;
    int32_t clamp_y_hi;
    double width;
    double pos_x;
    double pos_y;
    double vel_x;
    double vel_y;
    int32_t spin;
    int flag;
    int32_t n;
    int32_t iters;
    int rc;

    rc = next_range_or_throw(rng, 5, 11, SITE_P18_TUN_WIDTH, &n);
    if (rc != TR_WG_OK)
        return rc;
    width = (double)n;
    pos_x = (double)i;
    pos_y = (double)j;
    rc = next_range_or_throw(rng, -10, 11, SITE_P18_TUN_VX, &n);
    if (rc != TR_WG_OK)
        return rc;
    vel_x = (double)n * 0.1;
    rc = next_range_or_throw(rng, 10, 20, SITE_P18_TUN_VY, &n);
    if (rc != TR_WG_OK)
        return rc;
    vel_y = (double)n * 0.1;
    spin = 0;
    flag = 1;
    iters = 0;
    clamp_x_hi = cs_sub(max_x, 10);
    clamp_y_hi = cs_sub(max_y, 10);

    while (flag) {
        int32_t k;
        int32_t x0;
        int32_t x1;
        int32_t y0;
        int32_t y1;

        iters = cs_add(iters, 1);
        /* C# is unbounded. Native fail-closed if surface air never appears. */
        if (iters > 10000)
            return TR_WG_ERR_OVERFLOW;

        if (pos_y < sim->main_world_surface) {
            int32_t tx;
            int32_t ty;
            int open;

            if (sim->identity.drunk)
                flag = 0;
            tx = cs_clamp_i32(tr_f64_to_i32(pos_x), 10, clamp_x_hi);
            ty = cs_clamp_i32(tr_f64_to_i32(pos_y), 10, clamp_y_hi);
            if (ty < 5)
                ty = 5;
            open = 1;
            rc = tunnel_pos_open(world, tx, ty, &open);
            if (rc != TR_WG_OK)
                return rc;
            if (open) {
                rc = tunnel_pos_open(world, tx, cs_sub(ty, 3), &open);
                if (rc != TR_WG_OK)
                    return rc;
            }
            if (open) {
                rc = tunnel_pos_open(world, tx, cs_sub(ty, 1), &open);
                if (rc != TR_WG_OK)
                    return rc;
            }
            if (open) {
                rc = tunnel_pos_open(world, tx, cs_sub(ty, 4), &open);
                if (rc != TR_WG_OK)
                    return rc;
            }
            if (open) {
                rc = tunnel_pos_open(world, tx, cs_sub(ty, 2), &open);
                if (rc != TR_WG_OK)
                    return rc;
            }
            if (open) {
                rc = tunnel_pos_open(world, tx, cs_sub(ty, 5), &open);
                if (rc != TR_WG_OK)
                    return rc;
            }
            if (open)
                flag = 0;
        }

        sim->jungle_x = tr_f64_to_i32(pos_x);

        rc = next_range_or_throw(rng, -20, 21, SITE_P18_TUN_WJIT, &n);
        if (rc != TR_WG_OK)
            return rc;
        width += (double)n * 0.1;
        if (width < 5.0)
            width = 5.0;
        if (width > 10.0)
            width = 10.0;

        x0 = cs_clamp_i32(tr_f64_to_i32(pos_x - width * 0.5), 10, clamp_x_hi);
        x1 = cs_clamp_i32(tr_f64_to_i32(pos_x + width * 0.5), 10, clamp_x_hi);
        y0 = cs_clamp_i32(tr_f64_to_i32(pos_y - width * 0.5), 10, clamp_y_hi);
        y1 = cs_clamp_i32(tr_f64_to_i32(pos_y + width * 0.5), 10, clamp_y_hi);
        for (k = x0; k < x1; k++) {
            int32_t l;

            for (l = y0; l < y1; l++) {
                double manhattan;
                double thresh;

                rc = next_range_or_throw(rng, -10, 11, SITE_P18_TUN_THRESH, &n);
                if (rc != TR_WG_OK)
                    return rc;
                manhattan = fabs((double)k - pos_x) + fabs((double)l - pos_y);
                thresh = width * 0.5 * (1.0 + (double)n * 0.015);
                if (manhattan < thresh) {
                    rc = tr_worldgen_kill_tile_basic(sim, k, l);
                    if (rc != TR_WG_OK)
                        return rc;
                }
            }
        }

        spin = cs_add(spin, 1);
        if (spin > 10) {
            rc = next_max_or_throw(rng, 50, SITE_P18_TUN_BRANCH, &n);
            if (rc != TR_WG_OK)
                return rc;
            if (n < spin) {
                int32_t dir = -2;
                int32_t br_str;
                int32_t br_steps;
                int32_t bx;
                int32_t by;

                spin = 0;
                rc = next_max_or_throw(rng, 2, SITE_P18_TUN_DIR, &n);
                if (rc != TR_WG_OK)
                    return rc;
                if (n == 0)
                    dir = 2;
                bx = tr_f64_to_i32(pos_x);
                by = tr_f64_to_i32(pos_y);
                rc = next_range_or_throw(rng, 3, 20, SITE_P18_TUN_BR_STR,
                                         &br_str);
                if (rc != TR_WG_OK)
                    return rc;
                rc = next_range_or_throw(rng, 10, 100, SITE_P18_TUN_BR_STEPS,
                                         &br_steps);
                if (rc != TR_WG_OK)
                    return rc;
                rc = call_tile_runner(sim, bx, by, (double)br_str, br_steps, -1,
                                      0, (double)dir, 0.0, 0);
                if (rc != TR_WG_OK)
                    return rc;
            }
        }

        pos_x += vel_x;
        pos_y += vel_y;

        rc = next_range_or_throw(rng, -10, 11, SITE_P18_TUN_AY, &n);
        if (rc != TR_WG_OK)
            return rc;
        vel_y += (double)n * 0.01;
        if (vel_y > 0.0)
            vel_y = 0.0;
        if (vel_y < -2.0)
            vel_y = -2.0;

        rc = next_range_or_throw(rng, -10, 11, SITE_P18_TUN_AX, &n);
        if (rc != TR_WG_OK)
            return rc;
        vel_x += (double)n * 0.1;
        if (pos_x < (double)cs_sub(i, 200)) {
            rc = next_range_or_throw(rng, 5, 21, SITE_P18_TUN_AX_L, &n);
            if (rc != TR_WG_OK)
                return rc;
            vel_x += (double)n * 0.1;
        }
        if (pos_x > (double)cs_add(i, 200)) {
            rc = next_range_or_throw(rng, 5, 21, SITE_P18_TUN_AX_R, &n);
            if (rc != TR_WG_OK)
                return rc;
            vel_x -= (double)n * 0.1;
        }
        if (vel_x > 1.5)
            vel_x = 1.5;
        if (vel_x < -1.5)
            vel_x = -1.5;
    }
    return TR_WG_OK;
}

static int wall_eligible(const tr_world_t *w, int32_t x, int32_t y)
{
    uint16_t wall;

    if (!in_world(w, x, y))
        return 0;
    wall = w->wall_type[tr_tile_id(w, x, y)];
    return wall == (uint16_t)TR_WALL_JUNGLE_UNSAFE
        || wall == (uint16_t)TR_WALL_MUD_UNSAFE;
}

static int scan_eligible_wall(const tr_world_t *w)
{
    int32_t x;
    int32_t y;

    for (x = 0; x < w->width; x++) {
        for (y = 0; y < w->height; y++) {
            if (wall_eligible(w, x, y))
                return 1;
        }
    }
    return 0;
}

static int generate_holes_in_mud_walls(tr_worldgen_sim_t *sim)
{
    tr_world_t *world = sim->world;
    tr_rng_stream_t *rng = &sim->gen_rand;
    int32_t max_x = sim->identity.max_tiles_x;
    int32_t max_y = sim->identity.max_tiles_y;
    int32_t count;
    int32_t x_hi;
    int32_t y_lo;
    int32_t y_hi;
    int32_t i;
    int rc;

    count = max_x / 4;
    if (count <= 0)
        return TR_WG_OK;
    if (!scan_eligible_wall(world))
        return TR_WG_ERR_RANGE;

    x_hi = cs_sub(max_x, 20);
    y_lo = cs_add(tr_f64_to_i32(sim->gen_world_surface), 10);
    y_hi = cs_sub(max_y, 200);
    for (i = 0; i < count; i++) {
        int32_t hx;
        int32_t hy;
        int first = 1;
        int32_t tries = 0;

        for (;;) {
            uint32_t sx = first ? (uint32_t)SITE_P18_HOLE_X
                                : (uint32_t)SITE_P18_HOLE_XR;
            uint32_t sy = first ? (uint32_t)SITE_P18_HOLE_Y
                                : (uint32_t)SITE_P18_HOLE_YR;

            tries = cs_add(tries, 1);
            if (tries > 20000)
                return TR_WG_ERR_OVERFLOW;
            rc = next_range_or_throw(rng, 20, x_hi, sx, &hx);
            if (rc != TR_WG_OK)
                return rc;
            rc = next_range_or_throw(rng, y_lo, y_hi, sy, &hy);
            if (rc != TR_WG_OK)
                return rc;
            first = 0;
            /* C# while indexes Main.tile[num, num2] before resampling. */
            if (!in_world(world, hx, hy))
                return TR_WG_ERR_RANGE;
            if (wall_eligible(world, hx, hy))
                break;
        }
        rc = tr_worldgen_mud_wall_runner(sim, hx, hy);
        if (rc != TR_WG_OK)
            return rc;
    }
    return TR_WG_OK;
}

static int scan_type59(const tr_world_t *w)
{
    int32_t x;
    int32_t y;

    for (x = 0; x < w->width; x++) {
        for (y = 0; y < w->height; y++) {
            if (w->tile_type[tr_tile_id(w, x, y)] == (uint16_t)TR_TILE_MUD)
                return 1;
        }
    }
    return 0;
}

static int mud_search_in_range(const tr_worldgen_sim_t *sim, int32_t x,
                               int32_t y)
{
    int32_t max_x = sim->identity.max_tiles_x;
    int32_t max_y = sim->identity.max_tiles_y;
    const tr_world_t *w = sim->world;

    if (x < 1 || x >= cs_sub(max_x, 1) || y < 1 || y >= cs_sub(max_y, 1))
        return 0;
    if (!in_world(w, x, y))
        return 0;
    return w->tile_type[tr_tile_id(w, x, y)] == (uint16_t)TR_TILE_MUD;
}

static int resample_mud(tr_worldgen_sim_t *sim, int32_t old_x, int32_t old_y,
                        double world_scale, uint32_t site_x, uint32_t site_y,
                        uint32_t site_xr, uint32_t site_yr, int32_t *x,
                        int32_t *y)
{
    tr_rng_stream_t *rng = &sim->gen_rand;
    int32_t x_lo = tr_f64_to_i32(-600.0 * world_scale);
    int32_t x_hi = tr_f64_to_i32(600.0 * world_scale);
    int32_t y_lo = tr_f64_to_i32(-200.0 * world_scale);
    int32_t y_hi = tr_f64_to_i32(200.0 * world_scale);
    int32_t dx;
    int32_t dy;
    int first = 1;
    int32_t tries = 0;
    int rc;

    for (;;) {
        uint32_t sx = first ? site_x : site_xr;
        uint32_t sy = first ? site_y : site_yr;

        tries = cs_add(tries, 1);
        if (tries > 20000)
            return TR_WG_ERR_OVERFLOW;

        rc = next_range_or_throw(rng, x_lo, x_hi, sx, &dx);
        if (rc != TR_WG_OK)
            return rc;
        *x = cs_add(old_x, dx);
        rc = next_range_or_throw(rng, y_lo, y_hi, sy, &dy);
        if (rc != TR_WG_OK)
            return rc;
        *y = cs_add(old_y, dy);
        first = 0;
        if (mud_search_in_range(sim, *x, *y))
            return TR_WG_OK;
        if (*x >= 1 && *x < cs_sub(sim->identity.max_tiles_x, 1) && *y >= 1
            && *y < cs_sub(sim->identity.max_tiles_y, 1)
            && !in_world(sim->world, *x, *y))
            return TR_WG_ERR_RANGE;
    }
}

static int generate_finishing_touches(tr_worldgen_sim_t *sim, int32_t old_x,
                                      int32_t old_y, double world_scale)
{
    tr_rng_stream_t *rng = &sim->gen_rand;
    int32_t num = old_x;
    int32_t num2 = old_y;
    int32_t i;
    int32_t dx_lo;
    int32_t dx_hi;
    int rc;

    dx_lo = tr_f64_to_i32(-5.0 * world_scale);
    dx_hi = tr_f64_to_i32(6.0 * world_scale);
    for (i = 0; (double)i <= 20.0 * world_scale; i++) {
        int32_t d;
        int32_t str;
        int32_t steps;

        rc = next_range_or_throw(rng, dx_lo, dx_hi, SITE_P18_FIN_DX, &d);
        if (rc != TR_WG_OK)
            return rc;
        num = cs_add(num, d);
        rc = next_range_or_throw(rng, dx_lo, dx_hi, SITE_P18_FIN_DY, &d);
        if (rc != TR_WG_OK)
            return rc;
        num2 = cs_add(num2, d);
        rc = next_range_or_throw(rng, 40, 100, SITE_P18_FIN_STR, &str);
        if (rc != TR_WG_OK)
            return rc;
        rc = next_range_or_throw(rng, 300, 500, SITE_P18_FIN_STEPS, &steps);
        if (rc != TR_WG_OK)
            return rc;
        rc = call_tile_runner(sim, num, num2, (double)str, steps, TR_TILE_MUD, 0,
                              0.0, 0.0, 0);
        if (rc != TR_WG_OK)
            return rc;
    }

    if (!scan_type59(sim->world))
        return TR_WG_ERR_RANGE;

    for (i = 0; (double)i <= 10.0 * world_scale; i++) {
        int32_t k;

        rc = resample_mud(sim, old_x, old_y, world_scale, SITE_P18_NEG_X,
                          SITE_P18_NEG_Y, SITE_P18_NEG_XR, SITE_P18_NEG_YR,
                          &num, &num2);
        if (rc != TR_WG_OK)
            return rc;
        for (k = 0; (double)k < 8.0 * world_scale; k++) {
            int32_t d;
            int32_t type = -1;
            int32_t str;
            int32_t steps;
            int32_t gate;

            rc = next_range_or_throw(rng, -30, 31, SITE_P18_NEG_DX, &d);
            if (rc != TR_WG_OK)
                return rc;
            num = cs_add(num, d);
            rc = next_range_or_throw(rng, -30, 31, SITE_P18_NEG_DY, &d);
            if (rc != TR_WG_OK)
                return rc;
            num2 = cs_add(num2, d);
            rc = next_max_or_throw(rng, 7, SITE_P18_NEG_TYPE, &gate);
            if (rc != TR_WG_OK)
                return rc;
            if (gate == 0)
                type = -2;
            rc = next_range_or_throw(rng, 10, 20, SITE_P18_NEG_STR, &str);
            if (rc != TR_WG_OK)
                return rc;
            rc = next_range_or_throw(rng, 30, 70, SITE_P18_NEG_STEPS, &steps);
            if (rc != TR_WG_OK)
                return rc;
            rc = call_tile_runner(sim, num, num2, (double)str, steps, type, 0,
                                  0.0, 0.0, 0);
            if (rc != TR_WG_OK)
                return rc;
        }
    }

    for (i = 0; (double)i <= 300.0 * world_scale; i++) {
        int32_t str;
        int32_t steps;
        int32_t gate;

        rc = resample_mud(sim, old_x, old_y, world_scale, SITE_P18_STN_X,
                          SITE_P18_STN_Y, SITE_P18_STN_XR, SITE_P18_STN_YR,
                          &num, &num2);
        if (rc != TR_WG_OK)
            return rc;
        rc = next_range_or_throw(rng, 4, 10, SITE_P18_STN_STR, &str);
        if (rc != TR_WG_OK)
            return rc;
        rc = next_range_or_throw(rng, 5, 30, SITE_P18_STN_STEPS, &steps);
        if (rc != TR_WG_OK)
            return rc;
        rc = call_tile_runner(sim, num, num2, (double)str, steps, TR_TILE_STONE,
                              0, 0.0, 0.0, 0);
        if (rc != TR_WG_OK)
            return rc;
        rc = next_max_or_throw(rng, 4, SITE_P18_STN_GEM_GATE, &gate);
        if (rc != TR_WG_OK)
            return rc;
        if (gate == 0) {
            int32_t type2;
            int32_t dx;
            int32_t dy;
            int32_t gx;
            int32_t gy;
            int32_t gstr;
            int32_t gsteps;

            rc = next_range_or_throw(rng, 63, 69, SITE_P18_STN_GEM_TYPE, &type2);
            if (rc != TR_WG_OK)
                return rc;
            rc = next_range_or_throw(rng, -1, 2, SITE_P18_STN_GEM_DX, &dx);
            if (rc != TR_WG_OK)
                return rc;
            gx = cs_add(num, dx);
            rc = next_range_or_throw(rng, -1, 2, SITE_P18_STN_GEM_DY, &dy);
            if (rc != TR_WG_OK)
                return rc;
            gy = cs_add(num2, dy);
            rc = next_range_or_throw(rng, 3, 7, SITE_P18_STN_GEM_STR, &gstr);
            if (rc != TR_WG_OK)
                return rc;
            rc = next_range_or_throw(rng, 4, 8, SITE_P18_STN_GEM_STEPS, &gsteps);
            if (rc != TR_WG_OK)
                return rc;
            rc = call_tile_runner(sim, gx, gy, (double)gstr, gsteps, type2, 0,
                                  0.0, 0.0, 0);
            if (rc != TR_WG_OK)
                return rc;
        }
    }
    return TR_WG_OK;
}

int tr_worldgen_pass_jungle(tr_worldgen_sim_t *sim)
{
    double world_scale;
    int32_t x;
    int32_t y;
    int32_t zero_x;
    int32_t zero_y;
    int32_t old_x;
    int32_t old_y;
    int32_t num;
    int32_t num2;
    int32_t lo;
    int32_t hi;
    int32_t clamp_lo;
    int32_t clamp_hi;
    int rc;

    rc = require_world(sim);
    if (rc != TR_WG_OK)
        return rc;

    world_scale = (double)sim->identity.max_tiles_x / 4200.0 * 1.5;
    x = sim->jungle_origin_x;
    y = tr_f64_to_i32((double)sim->identity.max_tiles_y + sim->main_rock_layer)
        / 2;
    zero_x = 0;
    zero_y = 0;

    rc = apply_random_movement(sim, &x, &y, 100, 100, world_scale);
    if (rc != TR_WG_OK)
        return rc;
    zero_x = cs_add(zero_x, x);
    zero_y = cs_add(zero_y, y);
    rc = place_first_pass_mud(sim, x, y, 3, world_scale);
    if (rc != TR_WG_OK)
        return rc;
    rc = place_gems_at(sim, x, y, 63, 2, world_scale);
    if (rc != TR_WG_OK)
        return rc;

    rc = apply_random_movement(sim, &x, &y, 250, 150, world_scale);
    if (rc != TR_WG_OK)
        return rc;
    zero_x = cs_add(zero_x, x);
    zero_y = cs_add(zero_y, y);
    rc = place_first_pass_mud(sim, x, y, 0, world_scale);
    if (rc != TR_WG_OK)
        return rc;
    rc = place_gems_at(sim, x, y, 65, 2, world_scale);
    if (rc != TR_WG_OK)
        return rc;

    old_x = x;
    old_y = y;
    rc = apply_random_movement(sim, &x, &y, 400, 150, world_scale);
    if (rc != TR_WG_OK)
        return rc;
    zero_x = cs_add(zero_x, x);
    zero_y = cs_add(zero_y, y);
    rc = place_first_pass_mud(sim, x, y, -3, world_scale);
    if (rc != TR_WG_OK)
        return rc;
    rc = place_gems_at(sim, x, y, 67, 2, world_scale);
    if (rc != TR_WG_OK)
        return rc;

    x = zero_x / 3;
    y = zero_y / 3;
    lo = tr_f64_to_i32(400.0 * world_scale);
    hi = tr_f64_to_i32(600.0 * world_scale);
    rc = next_range_or_throw(&sim->gen_rand, lo, hi, SITE_P18_CENTER_STR, &num);
    if (rc != TR_WG_OK)
        return rc;
    num2 = tr_f64_to_i32(25.0 * world_scale);
    clamp_lo = cs_add(sim->left_beach_end, cs_add(num / 2, num2));
    clamp_hi = cs_sub(sim->right_beach_start, cs_add(num / 2, num2));
    x = cs_clamp_i32(x, clamp_lo, clamp_hi);

    sim->mud_wall = true;
    rc = call_tile_runner(sim, x, y, (double)num, 10000, TR_TILE_MUD, 0, 0.0,
                          -20.0, 1);
    if (rc != TR_WG_OK)
        return rc;
    rc = generate_tunnel_to_surface(sim, x, y);
    if (rc != TR_WG_OK)
        return rc;
    sim->mud_wall = false;

    rc = generate_holes_in_mud_walls(sim);
    if (rc != TR_WG_OK)
        return rc;
    return generate_finishing_touches(sim, old_x, old_y, world_scale);
}
