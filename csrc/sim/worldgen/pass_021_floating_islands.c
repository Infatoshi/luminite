#include "terraria/worldgen_pass_021_floating_islands.h"

#include <math.h>
#include <stdint.h>

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"
#include "terraria/worldgen_cloud_islands.h"
#include "terraria/worldgen_tile_core.h"

enum {
    TR_P21_ISLAND_CAP = 30,
    TR_P21_SCAN_Y0 = 200,
    TR_P21_CENTER_HALF = 150,
    TR_P21_PRIOR_HALF = 180,
    TR_P21_Y_NEXT_MIN = 90,
    TR_P21_Y_SCAN_SLACK = 100,
    TR_P21_SURF_LOW_SLACK = 50,
    SITE_P21_X = 2150,
    SITE_P21_Y = 2151,
    SITE_P21_DRUNK_KIND = 2152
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
    if (sim->identity.remix || sim->identity.dont_starve
        || sim->identity.not_the_bees
        || sim->identity.no_traps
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

static int conv_i32(double x, int32_t *out)
{
    if (!(x >= -2147483648.0 && x < 2147483648.0))
        return TR_WG_ERR_RANGE;
    *out = tr_f64_to_i32(x);
    return TR_WG_OK;
}

static int conv_mul(int32_t max_x, double scale, int32_t *out)
{
    return conv_i32((double)max_x * scale, out);
}

static int x_next_bounds(int32_t max_x, int32_t *lo, int32_t *hi)
{
    int rc;

    rc = conv_mul(max_x, 0.1, lo);
    if (rc != TR_WG_OK)
        return rc;
    return conv_mul(max_x, 0.9, hi);
}

static int x_range_escapes_center(int32_t max_x, int32_t lo, int32_t hi)
{
    int32_t center_lo;
    int32_t center_hi;

    center_lo = cs_sub(max_x / 2, TR_P21_CENTER_HALF);
    center_hi = cs_add(max_x / 2, TR_P21_CENTER_HALF);
    if (lo == hi)
        return !(lo > center_lo && lo < center_hi);
    if (lo < hi)
        return lo <= center_lo || hi > center_hi;
    return 0;
}

static int preflight_x_next(const tr_world_t *w, int32_t max_x)
{
    int32_t lo;
    int32_t hi;
    int rc;

    rc = x_next_bounds(max_x, &lo, &hi);
    if (rc != TR_WG_OK)
        return rc;
    if (lo > hi)
        return TR_WG_ERR_RANGE;
    if (!x_range_escapes_center(max_x, lo, hi))
        return TR_WG_ERR_RANGE;
    if (lo < 0)
        return TR_WG_ERR_RANGE;
    if (lo == hi) {
        if (lo >= w->width || lo >= max_x)
            return TR_WG_ERR_RANGE;
    } else if (hi > w->width || hi > max_x) {
        return TR_WG_ERR_RANGE;
    }
    return TR_WG_OK;
}

static int preflight_y_scan(const tr_world_t *w, int32_t max_y, double surface)
{
    if (isfinite(surface)) {
        if (surface > (double)TR_P21_SCAN_Y0) {
            if (TR_P21_SCAN_Y0 >= w->height || TR_P21_SCAN_Y0 >= max_y)
                return TR_WG_ERR_RANGE;
            if (surface > (double)w->height || surface > (double)max_y)
                return TR_WG_ERR_RANGE;
        }
        return TR_WG_OK;
    }
    if (surface > (double)TR_P21_SCAN_Y0)
        return TR_WG_ERR_RANGE;
    return TR_WG_OK;
}

static int preflight_surface_low(double surface_low)
{
    int32_t converted;
    int rc;

    rc = conv_i32(surface_low, &converted);
    (void)converted;
    return rc;
}

static int preflight_capacity(int32_t num948, int32_t sky_lakes, int32_t *want)
{
    *want = cs_add(num948, sky_lakes);
    if (*want > TR_P21_ISLAND_CAP)
        return TR_WG_ERR_OVERFLOW;
    if (*want < 0)
        return TR_WG_ERR_OVERFLOW;
    return TR_WG_OK;
}

static int preflight_liquid(const tr_worldgen_sim_t *sim)
{
    if (sim->liquids == NULL || sim->liquid_buffer == NULL)
        return TR_WG_ERR_INVAL;
    if (sim->liquid_cap <= 0 || sim->liquid_buffer_cap <= 0)
        return TR_WG_ERR_OVERFLOW;
    return TR_WG_OK;
}

static int preflight_tables(const tr_worldgen_sim_t *sim)
{
    if (sim->tile_solid == NULL || sim->tile_solid_top == NULL)
        return TR_WG_ERR_INVAL;
    if (sim->tile_solid_len <= TR_TILE_CORE_RAIN_CLOUD
        || sim->tile_solid_top_len <= TR_TILE_CORE_RAIN_CLOUD)
        return TR_WG_ERR_RANGE;
    return TR_WG_OK;
}

static int tile_active_at(const tr_world_t *w, int32_t x, int32_t y, int *out)
{
    size_t id;

    if (!tr_worldgen_tile_in_array(w, x, y))
        return TR_WG_ERR_RANGE;
    id = tr_tile_id(w, x, y);
    *out = (w->state[id].bits & TR_STATE_ACTIVE) != 0;
    return TR_WG_OK;
}

static int prior_x_blocked(const tr_worldgen_sim_t *sim, int32_t x, int *blocked)
{
    int32_t i;

    *blocked = 0;
    for (i = 0; i < sim->num_island_houses; i = cs_add(i, 1)) {
        int32_t house_x;

        if (i < 0 || i >= TR_P21_ISLAND_CAP)
            return TR_WG_ERR_OVERFLOW;
        house_x = sim->floating_island_house_x[i];
        if (x > cs_sub(house_x, TR_P21_PRIOR_HALF)
            && x < cs_add(house_x, TR_P21_PRIOR_HALF)) {
            *blocked = 1;
            break;
        }
    }
    return TR_WG_OK;
}

static int in_center_band(int32_t max_x, int32_t x)
{
    return x > cs_sub(max_x / 2, TR_P21_CENTER_HALF)
        && x < cs_add(max_x / 2, TR_P21_CENTER_HALF);
}

static int draw_x(tr_worldgen_sim_t *sim, int32_t max_x, int32_t *out)
{
    int32_t lo;
    int32_t hi;
    int32_t x;
    int rc;

    rc = x_next_bounds(max_x, &lo, &hi);
    if (rc != TR_WG_OK)
        return rc;
    rc = next_range_or_throw(&sim->gen_rand, lo, hi, SITE_P21_X, &x);
    if (rc != TR_WG_OK)
        return rc;
    while (in_center_band(max_x, x)) {
        rc = x_next_bounds(max_x, &lo, &hi);
        if (rc != TR_WG_OK)
            return rc;
        rc = next_range_or_throw(&sim->gen_rand, lo, hi, SITE_P21_X, &x);
        if (rc != TR_WG_OK)
            return rc;
    }
    *out = x;
    return TR_WG_OK;
}

static int scan_surface_y(const tr_world_t *w, int32_t x, double surface,
                          int32_t *found_y, int *found)
{
    int32_t y;
    int rc;
    int active;

    *found = 0;
    *found_y = 0;
    for (y = TR_P21_SCAN_Y0; (double)y < surface; y = cs_add(y, 1)) {
        rc = tile_active_at(w, x, y, &active);
        if (rc != TR_WG_OK)
            return rc;
        if (active) {
            *found_y = y;
            *found = 1;
            break;
        }
    }
    return TR_WG_OK;
}

static int place_one(tr_worldgen_sim_t *sim, int32_t num948, int32_t num949,
                     int32_t x, int32_t y)
{
    int32_t num957;
    int rc;

    if (sim->num_island_houses < 0
        || sim->num_island_houses >= TR_P21_ISLAND_CAP)
        return TR_WG_ERR_OVERFLOW;
    num957 = 0;
    if (num949 >= num948) {
        sim->sky_lake[sim->num_island_houses] = true;
        rc = tr_worldgen_cloud_lake(sim, x, y);
        if (rc != TR_WG_OK)
            return rc;
    } else {
        int32_t draw;

        sim->sky_lake[sim->num_island_houses] = false;
        /* WorldGen.cs 7423-7441: drunk without remix picks Snow or Desert.
         * else getGood/remix style 4/5, else tenth style 6, then CloudIsland. */
        if (sim->identity.drunk && !sim->identity.remix) {
            rc = next_max_or_throw(&sim->gen_rand, 2, SITE_P21_DRUNK_KIND,
                                   &draw);
            if (rc != TR_WG_OK)
                return rc;
            if (draw == 0) {
                num957 = 3;
                rc = tr_worldgen_snow_cloud_island(sim, x, y);
            } else {
                num957 = 1;
                rc = tr_worldgen_desert_cloud_island(sim, x, y);
            }
        } else {
            if (sim->identity.for_the_worthy || sim->identity.remix)
                num957 = sim->crimson ? 5 : 4;
            else if (sim->identity.tenth_anniversary)
                num957 = 6;
            rc = tr_worldgen_cloud_island(sim, x, y);
        }
        if (rc != TR_WG_OK)
            return rc;
    }
    sim->floating_island_house_x[sim->num_island_houses] = x;
    sim->floating_island_house_y[sim->num_island_houses] = y;
    sim->floating_island_style[sim->num_island_houses] = num957;
    sim->num_island_houses = cs_add(sim->num_island_houses, 1);
    return TR_WG_OK;
}

int tr_worldgen_pass_021_floating_islands(tr_worldgen_sim_t *sim)
{
    const tr_world_t *w;
    int32_t max_x;
    int32_t num948;
    int32_t num949;
    int32_t num951;
    int32_t want;
    double num950;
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
    rc = preflight_liquid(sim);
    if (rc != TR_WG_OK)
        return rc;
    w = sim->world;
    max_x = sim->identity.max_tiles_x;
    if (max_x > w->width || sim->identity.max_tiles_y > w->height)
        return TR_WG_ERR_RANGE;
    rc = conv_mul(max_x, 0.0008, &num948);
    if (rc != TR_WG_OK)
        return rc;
    rc = preflight_capacity(num948, sim->sky_lakes, &want);
    if (rc != TR_WG_OK)
        return rc;
    rc = preflight_x_next(w, max_x);
    if (rc != TR_WG_OK)
        return rc;
    rc = preflight_y_scan(w, sim->identity.max_tiles_y,
                          sim->main_world_surface);
    if (rc != TR_WG_OK)
        return rc;
    rc = preflight_surface_low(sim->gen_world_surface_low);
    if (rc != TR_WG_OK)
        return rc;

    sim->num_island_houses = 0;
    sim->sky_island_house_count = 0;
    num949 = 0;
    num950 = (double)want;
    for (num951 = 0; (double)num951 < num950; num951 = cs_add(num951, 1)) {
        int32_t num952;

        num952 = max_x;
        for (;;) {
            int32_t num953;
            int32_t num955;
            int32_t val;
            int32_t cap;
            int blocked;
            int found;

            num952 = cs_sub(num952, 1);
            if (num952 <= 0)
                break;
            rc = draw_x(sim, max_x, &num953);
            if (rc != TR_WG_OK)
                return rc;
            rc = prior_x_blocked(sim, num953, &blocked);
            if (rc != TR_WG_OK)
                return rc;
            if (blocked)
                continue;
            rc = scan_surface_y(w, num953, sim->main_world_surface, &num955,
                                &found);
            if (rc != TR_WG_OK)
                return rc;
            if (!found)
                continue;
            num952 = -1;
            rc = next_range_or_throw(&sim->gen_rand, TR_P21_Y_NEXT_MIN,
                                     cs_sub(num955, TR_P21_Y_SCAN_SLACK),
                                     SITE_P21_Y, &val);
            if (rc != TR_WG_OK)
                return rc;
            /* Math.Min(val, (int)worldSurfaceLow - 50): conv.i4 then sub. */
            rc = conv_i32(sim->gen_world_surface_low, &cap);
            if (rc != TR_WG_OK)
                return rc;
            cap = cs_sub(cap, TR_P21_SURF_LOW_SLACK);
            if (val > cap)
                val = cap;
            rc = place_one(sim, num948, num949, num953, val);
            if (rc != TR_WG_OK)
                return rc;
            num949 = cs_add(num949, 1);
        }
    }
    return TR_WG_OK;
}
