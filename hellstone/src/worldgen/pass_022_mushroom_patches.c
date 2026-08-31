#include "terraria/worldgen_pass_022_mushroom_patches.h"

#include <math.h>
#include <stdint.h>

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"
#include "terraria/worldgen_pass_015_support.h"
#include "terraria/worldgen_shroom_patch.h"
#include "terraria/worldgen_spread_grass.h"
#include "terraria/worldgen_tile_core.h"

enum {
    TR_P22_BIOME_CAP = 50,
    TR_P22_SCAN_HALF = 100,
    TR_P22_SCAN_STEP = 3,
    TR_P22_SPACING = 500,
    TR_P22_Y_ROCK_SLACK = 50,
    TR_P22_Y_BOTTOM_SLACK = 300,
    TR_P22_SPREAD_FLUFF = 50,
    TR_P22_PATCH_OFF = 5,
    TR_P22_TILE_SNOW = 147,
    TR_P22_TILE_ICE = 161,
    TR_P22_TILE_THIN_ICE = 162,
    TR_P22_TILE_JUNGLE_GRASS = 60,
    TR_P22_TILE_GRANITE = 368,
    TR_P22_TILE_MARBLE = 367,
    SITE_P22_X = 2200,
    SITE_P22_X_WIDE = 2201,
    SITE_P22_Y = 2202,
    SITE_P22_PATCH_X = 2203,
    SITE_P22_PATCH_Y = 2204,
    SITE_P22_CLEAN_CHANCE = 2205,
    SITE_P22_CLEAN_X = 2206,
    SITE_P22_CLEAN_Y = 2207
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

static int conv_mul(int32_t max_x, double scale, int32_t *out)
{
    return conv_i32((double)max_x * scale, out);
}

static int tile_id_at(const tr_world_t *w, int32_t x, int32_t y, size_t *id)
{
    if (!tr_worldgen_tile_in_array(w, x, y))
        return TR_WG_ERR_RANGE;
    *id = tr_tile_id(w, x, y);
    return TR_WG_OK;
}

static int tile_active_at(const tr_world_t *w, int32_t x, int32_t y, int *out)
{
    size_t id;
    int rc;

    rc = tile_id_at(w, x, y, &id);
    if (rc != TR_WG_OK)
        return rc;
    *out = (w->state[id].bits & TR_STATE_ACTIVE) != 0;
    return TR_WG_OK;
}

static int tile_type_at(const tr_world_t *w, int32_t x, int32_t y, int32_t *out)
{
    size_t id;
    int rc;

    rc = tile_id_at(w, x, y, &id);
    if (rc != TR_WG_OK)
        return rc;
    *out = (int32_t)w->tile_type[id];
    return TR_WG_OK;
}

static int tile_set_type(tr_world_t *w, int32_t x, int32_t y, int32_t type)
{
    size_t id;
    int rc;

    rc = tile_id_at(w, x, y, &id);
    if (rc != TR_WG_OK)
        return rc;
    w->tile_type[id] = (uint16_t)((uint32_t)type);
    return TR_WG_OK;
}

static int blocked_type(int32_t type)
{
    return type == TR_P22_TILE_SNOW || type == TR_P22_TILE_ICE
        || type == TR_P22_TILE_THIN_ICE || type == TR_P22_TILE_JUNGLE_GRASS
        || type == TR_P22_TILE_GRANITE || type == TR_P22_TILE_MARBLE;
}

static int rect_contains(tr_rect_i32_t r, int32_t x, int32_t y)
{
    int32_t x1;
    int32_t y1;

    x1 = cs_add(r.x, r.width);
    y1 = cs_add(r.y, r.height);
    return x >= r.x && x < x1 && y >= r.y && y < y1;
}

static int preflight_capacity(const tr_worldgen_sim_t *sim)
{
    if (sim->num_mushroom_biomes < 0
        || sim->num_mushroom_biomes > TR_P22_BIOME_CAP)
        return TR_WG_ERR_OVERFLOW;
    return TR_WG_OK;
}

static int preflight_tables(const tr_worldgen_sim_t *sim)
{
    if (sim->tile_solid == NULL || sim->tile_solid_top == NULL)
        return TR_WG_ERR_INVAL;
    if (sim->tile_solid_len <= TR_TILE_CORE_MUSHROOM_GRASS
        || sim->tile_solid_top_len <= TR_TILE_CORE_MUSHROOM_GRASS)
        return TR_WG_ERR_RANGE;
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

static int x_next_bounds(int32_t max_x, double lo_s, double hi_s, int32_t *lo,
                         int32_t *hi)
{
    int rc;

    rc = conv_mul(max_x, lo_s, lo);
    if (rc != TR_WG_OK)
        return rc;
    return conv_mul(max_x, hi_s, hi);
}

static int preflight_next_ranges(const tr_worldgen_sim_t *sim, int32_t *y_lo,
                                 int32_t *y_hi)
{
    int32_t max_x;
    int32_t max_y;
    int32_t lo;
    int32_t hi;
    int32_t rock;
    int rc;

    max_x = sim->identity.max_tiles_x;
    max_y = sim->identity.max_tiles_y;
    rc = x_next_bounds(max_x, 0.2, 0.8, &lo, &hi);
    if (rc != TR_WG_OK)
        return rc;
    if (lo > hi)
        return TR_WG_ERR_RANGE;
    rc = x_next_bounds(max_x, 0.25, 0.975, &lo, &hi);
    if (rc != TR_WG_OK)
        return rc;
    if (lo > hi)
        return TR_WG_ERR_RANGE;
    rc = conv_i32(sim->main_rock_layer, &rock);
    if (rc != TR_WG_OK)
        return rc;
    *y_lo = cs_add(rock, TR_P22_Y_ROCK_SLACK);
    *y_hi = cs_sub(max_y, TR_P22_Y_BOTTOM_SLACK);
    if (*y_lo > *y_hi)
        return TR_WG_ERR_RANGE;
    return TR_WG_OK;
}

static int preflight_scan_margins(int32_t max_x, int32_t max_y, int32_t y_lo,
                                  int32_t y_hi)
{
    int32_t x_lo;
    int32_t x_hi;
    int32_t scan_x0;
    int32_t scan_x1;
    int32_t scan_y0;
    int32_t scan_y1;
    int rc;

    rc = x_next_bounds(max_x, 0.2, 0.8, &x_lo, &x_hi);
    if (rc != TR_WG_OK)
        return rc;
    scan_x0 = cs_sub(x_lo, TR_P22_SCAN_HALF);
    scan_x1 = cs_add(cs_sub(x_hi, 1), TR_P22_SCAN_HALF);
    (void)scan_x0;
    (void)scan_x1;
    rc = x_next_bounds(max_x, 0.25, 0.975, &x_lo, &x_hi);
    if (rc != TR_WG_OK)
        return rc;
    scan_x0 = cs_sub(x_lo, TR_P22_SCAN_HALF);
    scan_x1 = cs_add(cs_sub(x_hi, 1), TR_P22_SCAN_HALF);
    (void)scan_x0;
    (void)scan_x1;
    scan_y0 = cs_sub(y_lo, TR_P22_SCAN_HALF);
    scan_y1 = cs_add(cs_sub(y_hi, 1), TR_P22_SCAN_HALF);
    (void)scan_y0;
    (void)scan_y1;
    (void)max_y;
    return TR_WG_OK;
}

static int preflight_full_scans(const tr_world_t *w, int32_t max_x,
                                int32_t max_y, int32_t y0)
{
    int32_t last_x;
    int32_t last_y;

    if (max_x > w->width || max_y > w->height)
        return TR_WG_ERR_RANGE;
    if (y0 >= max_y)
        return TR_WG_OK;
    if (y0 < 0)
        return TR_WG_ERR_RANGE;
    last_x = cs_sub(max_x, 1);
    last_y = cs_sub(max_y, 1);
    if (!tr_worldgen_tile_in_array(w, 0, y0)
        || !tr_worldgen_tile_in_array(w, last_x, last_y))
        return TR_WG_ERR_RANGE;
    return TR_WG_OK;
}

static int preflight_tile_neighbors(const tr_world_t *w, int32_t max_x,
                                    int32_t max_y, int32_t y0)
{
    int32_t halo;
    int32_t x0;
    int32_t x1;
    int32_t ny0;
    int32_t ny1;
    int32_t spread_y0;

    /* 3x3 plus KillTile/PlaceTile neighbor reads are ±2 around a type-70
     * cell. Spread uses InWorld fluff 50; random cleanup conversion is ±20.
     * Combined halo stays inside the store when identity fits the world. */
    halo = 22;
    if (max_x <= cs_add(TR_P22_SPREAD_FLUFF, TR_P22_SPREAD_FLUFF)
        || max_y <= cs_add(TR_P22_SPREAD_FLUFF, TR_P22_SPREAD_FLUFF))
        return TR_WG_OK;
    x0 = cs_sub(TR_P22_SPREAD_FLUFF, halo);
    x1 = cs_add(cs_sub(cs_sub(max_x, TR_P22_SPREAD_FLUFF), 1), halo);
    spread_y0 = y0;
    if (spread_y0 < TR_P22_SPREAD_FLUFF)
        spread_y0 = TR_P22_SPREAD_FLUFF;
    ny0 = cs_sub(spread_y0, halo);
    ny1 = cs_add(cs_sub(cs_sub(max_y, TR_P22_SPREAD_FLUFF), 1), halo);
    if (x0 < 0 || ny0 < 0)
        return TR_WG_ERR_RANGE;
    if (x1 >= w->width || ny1 >= w->height)
        return TR_WG_ERR_RANGE;
    if (x1 >= max_x || ny1 >= max_y)
        return TR_WG_ERR_RANGE;
    return TR_WG_OK;
}

static int scan_blocked(tr_worldgen_sim_t *sim, int32_t num932, int32_t num933,
                        int *blocked)
{
    const tr_world_t *w;
    int32_t num936;
    int32_t x1;
    int32_t y1;
    int rc;

    w = sim->world;
    *blocked = 0;
    x1 = cs_add(num932, TR_P22_SCAN_HALF);
    y1 = cs_add(num933, TR_P22_SCAN_HALF);
    for (num936 = cs_sub(num932, TR_P22_SCAN_HALF); num936 < x1;
         num936 = cs_add(num936, TR_P22_SCAN_STEP)) {
        int32_t num937;

        for (num937 = cs_sub(num933, TR_P22_SCAN_HALF); num937 < y1;
             num937 = cs_add(num937, TR_P22_SCAN_STEP)) {
            int32_t type;

            if (tr_worldgen_in_world_sim(sim, num936, num937, 0)) {
                rc = tile_type_at(w, num936, num937, &type);
                if (rc != TR_WG_OK)
                    return rc;
                if (blocked_type(type)) {
                    *blocked = 1;
                    break;
                }
                if (rect_contains(sim->underground_desert_location, num936,
                                  num937)) {
                    *blocked = 1;
                    break;
                }
            } else {
                *blocked = 1;
            }
        }
    }
    return TR_WG_OK;
}

static int spacing_blocked(const tr_worldgen_sim_t *sim, int32_t num932,
                           int32_t num933, int *blocked)
{
    int32_t num938;

    *blocked = 0;
    for (num938 = 0; num938 < sim->num_mushroom_biomes;
         num938 = cs_add(num938, 1)) {
        double dx;
        double dy;
        double dist;

        if (num938 < 0 || num938 >= TR_P22_BIOME_CAP)
            return TR_WG_ERR_OVERFLOW;
        dx = (double)sim->mushroom_biome_x[num938] - (double)num932;
        dy = (double)sim->mushroom_biome_y[num938] - (double)num933;
        dist = sqrt(dx * dx + dy * dy);
        if (dist < (double)TR_P22_SPACING)
            *blocked = 1;
    }
    return TR_WG_OK;
}

static int place_patches(tr_worldgen_sim_t *sim, int32_t num932, int32_t num933)
{
    int32_t num939;
    int rc;

    rc = tr_worldgen_shroom_patch(sim, num932, num933);
    if (rc != TR_WG_OK)
        return rc;
    for (num939 = 0; num939 < TR_P22_PATCH_OFF; num939 = cs_add(num939, 1)) {
        int32_t i4;
        int32_t j6;
        int32_t draw;

        rc = next_range_or_throw(&sim->gen_rand, -40, 41, SITE_P22_PATCH_X,
                                 &draw);
        if (rc != TR_WG_OK)
            return rc;
        i4 = cs_add(num932, draw);
        rc = next_range_or_throw(&sim->gen_rand, -40, 41, SITE_P22_PATCH_Y,
                                 &draw);
        if (rc != TR_WG_OK)
            return rc;
        j6 = cs_add(num933, draw);
        rc = tr_worldgen_shroom_patch(sim, i4, j6);
        if (rc != TR_WG_OK)
            return rc;
    }
    if (sim->num_mushroom_biomes < 0
        || sim->num_mushroom_biomes >= TR_P22_BIOME_CAP)
        return TR_WG_ERR_OVERFLOW;
    sim->mushroom_biome_x[sim->num_mushroom_biomes] = num932;
    sim->mushroom_biome_y[sim->num_mushroom_biomes] = num933;
    sim->num_mushroom_biomes = cs_add(sim->num_mushroom_biomes, 1);
    return TR_WG_OK;
}

static int rewrite_if_70(tr_world_t *w, int32_t x, int32_t y)
{
    int32_t type;
    int rc;

    rc = tile_type_at(w, x, y, &type);
    if (rc != TR_WG_OK)
        return rc;
    if (type == TR_TILE_CORE_MUSHROOM_GRASS)
        return tile_set_type(w, x, y, TR_TILE_CORE_MUD);
    return TR_WG_OK;
}

static int cleanup_cell(tr_worldgen_sim_t *sim, int32_t num944, int32_t num945,
                        int32_t num943)
{
    tr_world_t *w;
    int active;
    int a;
    int b;
    int rc;

    w = sim->world;
    rc = tile_active_at(w, num944, num945, &active);
    if (rc != TR_WG_OK)
        return rc;
    if (active) {
        rc = tile_active_at(w, cs_sub(num944, 1), num945, &a);
        if (rc != TR_WG_OK)
            return rc;
        rc = tile_active_at(w, cs_add(num944, 1), num945, &b);
        if (rc != TR_WG_OK)
            return rc;
        if (!a && !b) {
            rc = tr_worldgen_kill_tile_basic(sim, num944, num945);
            if (rc != TR_WG_OK)
                return rc;
        } else {
            rc = tile_active_at(w, num944, cs_sub(num945, 1), &a);
            if (rc != TR_WG_OK)
                return rc;
            rc = tile_active_at(w, num944, cs_add(num945, 1), &b);
            if (rc != TR_WG_OK)
                return rc;
            if (!a && !b) {
                rc = tr_worldgen_kill_tile_basic(sim, num944, num945);
                if (rc != TR_WG_OK)
                    return rc;
            }
        }
    } else {
        rc = tile_active_at(w, cs_sub(num944, 1), num945, &a);
        if (rc != TR_WG_OK)
            return rc;
        rc = tile_active_at(w, cs_add(num944, 1), num945, &b);
        if (rc != TR_WG_OK)
            return rc;
        if (a && b) {
            rc = tr_worldgen_place_tile(sim, num944, num945, TR_TILE_CORE_MUD,
                                        0, 0, -1, 0);
            if (rc < 0)
                return rc;
            rc = rewrite_if_70(w, cs_sub(num944, 1), num943);
            if (rc != TR_WG_OK)
                return rc;
            rc = rewrite_if_70(w, cs_add(num944, 1), num943);
            if (rc != TR_WG_OK)
                return rc;
        } else {
            rc = tile_active_at(w, num944, cs_sub(num945, 1), &a);
            if (rc != TR_WG_OK)
                return rc;
            rc = tile_active_at(w, num944, cs_add(num945, 1), &b);
            if (rc != TR_WG_OK)
                return rc;
            if (a && b) {
                rc = tr_worldgen_place_tile(sim, num944, num945,
                                            TR_TILE_CORE_MUD, 0, 0, -1, 0);
                if (rc < 0)
                    return rc;
                rc = rewrite_if_70(w, num944, cs_sub(num943, 1));
                if (rc != TR_WG_OK)
                    return rc;
                rc = rewrite_if_70(w, num944, cs_add(num943, 1));
                if (rc != TR_WG_OK)
                    return rc;
            }
        }
    }
    return TR_WG_OK;
}

static int cleanup_type70(tr_worldgen_sim_t *sim, int32_t num942, int32_t num943)
{
    tr_world_t *w;
    int32_t num944;
    int32_t draw;
    int32_t num946;
    int32_t num947;
    int32_t type;
    int rc;

    w = sim->world;
    for (num944 = cs_sub(num942, 1); num944 <= cs_add(num942, 1);
         num944 = cs_add(num944, 1)) {
        int32_t num945;

        for (num945 = cs_sub(num943, 1); num945 <= cs_add(num943, 1);
             num945 = cs_add(num945, 1)) {
            rc = cleanup_cell(sim, num944, num945, num943);
            if (rc != TR_WG_OK)
                return rc;
        }
    }
    rc = next_max_or_throw(&sim->gen_rand, 4, SITE_P22_CLEAN_CHANCE, &draw);
    if (rc != TR_WG_OK)
        return rc;
    if (draw == 0) {
        rc = next_range_or_throw(&sim->gen_rand, -20, 21, SITE_P22_CLEAN_X,
                                 &draw);
        if (rc != TR_WG_OK)
            return rc;
        num946 = cs_add(num942, draw);
        rc = next_range_or_throw(&sim->gen_rand, -20, 21, SITE_P22_CLEAN_Y,
                                 &draw);
        if (rc != TR_WG_OK)
            return rc;
        num947 = cs_add(num943, draw);
        if (tr_worldgen_in_world_sim(sim, num946, num947, 0)) {
            rc = tile_type_at(w, num946, num947, &type);
            if (rc != TR_WG_OK)
                return rc;
            if (type == TR_TILE_CORE_MUD) {
                rc = tile_set_type(w, num946, num947,
                                   TR_TILE_CORE_MUSHROOM_GRASS);
                if (rc != TR_WG_OK)
                    return rc;
            }
        }
    }
    return TR_WG_OK;
}

int tr_worldgen_pass_022_mushroom_patches(tr_worldgen_sim_t *sim)
{
    const tr_world_t *w;
    int32_t max_x;
    int32_t max_y;
    int32_t y_lo;
    int32_t y_hi;
    int32_t y0;
    int32_t num930;
    int32_t num940;
    int32_t num942;
    double num929;
    tr_tile_color_cache_t color;
    int32_t grass_spread;
    int rc;

    rc = require_pass(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = require_standard_secret_flags(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = preflight_capacity(sim);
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
    max_y = sim->identity.max_tiles_y;
    if (max_x > w->width || max_y > w->height)
        return TR_WG_ERR_RANGE;
    rc = preflight_next_ranges(sim, &y_lo, &y_hi);
    if (rc != TR_WG_OK)
        return rc;
    rc = preflight_scan_margins(max_x, max_y, y_lo, y_hi);
    if (rc != TR_WG_OK)
        return rc;
    rc = conv_i32(sim->main_world_surface, &y0);
    if (rc != TR_WG_OK)
        return rc;
    rc = preflight_full_scans(w, max_x, max_y, y0);
    if (rc != TR_WG_OK)
        return rc;
    rc = preflight_tile_neighbors(w, max_x, max_y, y0);
    if (rc != TR_WG_OK)
        return rc;

    num929 = (double)max_x / 700.0;
    if (num929 > (double)TR_P22_BIOME_CAP)
        num929 = (double)TR_P22_BIOME_CAP;

    for (num930 = 0; (double)num930 < num929; num930 = cs_add(num930, 1)) {
        int32_t num931;
        int flag56;

        num931 = 0;
        flag56 = 1;
        while (flag56) {
            int32_t num932;
            int32_t num933;
            int32_t lo;
            int32_t hi;
            int blocked;

            rc = x_next_bounds(max_x, 0.2, 0.8, &lo, &hi);
            if (rc != TR_WG_OK)
                return rc;
            rc = next_range_or_throw(&sim->gen_rand, lo, hi, SITE_P22_X,
                                     &num932);
            if (rc != TR_WG_OK)
                return rc;
            if (num931 > max_x / 4) {
                rc = x_next_bounds(max_x, 0.25, 0.975, &lo, &hi);
                if (rc != TR_WG_OK)
                    return rc;
                rc = next_range_or_throw(&sim->gen_rand, lo, hi,
                                         SITE_P22_X_WIDE, &num932);
                if (rc != TR_WG_OK)
                    return rc;
            }
            rc = next_range_or_throw(&sim->gen_rand, y_lo, y_hi, SITE_P22_Y,
                                     &num933);
            if (rc != TR_WG_OK)
                return rc;
            flag56 = 0;
            rc = scan_blocked(sim, num932, num933, &blocked);
            if (rc != TR_WG_OK)
                return rc;
            if (blocked)
                flag56 = 1;
            if (!flag56) {
                rc = spacing_blocked(sim, num932, num933, &blocked);
                if (rc != TR_WG_OK)
                    return rc;
                if (blocked)
                    flag56 = 1;
            }
            if (!flag56 && sim->num_mushroom_biomes < TR_P22_BIOME_CAP) {
                rc = place_patches(sim, num932, num933);
                if (rc != TR_WG_OK)
                    return rc;
            }
            num931 = cs_add(num931, 1);
            if (num931 > max_x / 2)
                break;
        }
    }

    color.color = 0;
    color.fullbright = 0;
    color.invisible = 0;
    grass_spread = 0;
    for (num940 = 0; num940 < max_x; num940 = cs_add(num940, 1)) {
        int32_t num941;

        for (num941 = y0; num941 < max_y; num941 = cs_add(num941, 1)) {
            int active;

            if (!tr_worldgen_in_world_sim(sim, num940, num941,
                                          TR_P22_SPREAD_FLUFF))
                continue;
            rc = tile_active_at(w, num940, num941, &active);
            if (rc != TR_WG_OK)
                return rc;
            if (!active)
                continue;
            grass_spread = 0;
            rc = tr_worldgen_spread_grass(sim, num940, num941, TR_TILE_CORE_MUD,
                                          TR_TILE_CORE_MUSHROOM_GRASS, 0, color,
                                          &grass_spread);
            if (rc != TR_WG_OK)
                return rc;
        }
    }

    for (num942 = 0; num942 < max_x; num942 = cs_add(num942, 1)) {
        int32_t num943;

        for (num943 = y0; num943 < max_y; num943 = cs_add(num943, 1)) {
            int active;
            int32_t type;

            rc = tile_active_at(w, num942, num943, &active);
            if (rc != TR_WG_OK)
                return rc;
            if (!active)
                continue;
            rc = tile_type_at(w, num942, num943, &type);
            if (rc != TR_WG_OK)
                return rc;
            if (type != TR_TILE_CORE_MUSHROOM_GRASS)
                continue;
            rc = cleanup_type70(sim, num942, num943);
            if (rc != TR_WG_OK)
                return rc;
        }
    }
    return TR_WG_OK;
}
