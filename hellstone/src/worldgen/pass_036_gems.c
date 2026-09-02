#include "terraria/worldgen_pass_036_gems.h"

#include <math.h>
#include <stdint.h>

#include "terraria/numeric.h"
#include "terraria/world.h"
#include "terraria/worldgen_terrain_runners.h"

enum {
    TR_TILE_STONE = 1,
    TR_TILE_SAND = 53,
    TR_TILE_EBONSAND = 112,
    TR_TILE_PEARLSAND = 116,
    TR_TILE_CRIMSAND = 234,
    TR_TILE_ROLLING_CACTUS = 484,
    TR_TILE_ID_COUNT_GEMS = 693,
    SITE_P36_X = 36000,
    SITE_P36_Y = 36001,
    SITE_P36_RETRY_X = 36002,
    SITE_P36_RETRY_Y = 36003,
    SITE_P36_STR = 36004,
    SITE_P36_STEPS = 36005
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
    int64_t span;

    if (min_inclusive > max_exclusive)
        return TR_WG_ERR_RANGE;
    span = (int64_t)max_exclusive - (int64_t)min_inclusive;
    if (span > (int64_t)INT32_MAX)
        return TR_WG_ERR_RANGE;
    *out = tr_rng_next_range(rng, min_inclusive, max_exclusive, site);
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

static int in_world(const tr_world_t *w, int32_t x, int32_t y)
{
    return x >= 0 && y >= 0 && x < w->width && y < w->height;
}

static int tile_active(const tr_world_t *w, int32_t x, int32_t y)
{
    return (w->state[tr_tile_id(w, x, y)].bits & TR_STATE_ACTIVE) != 0;
}

static uint16_t tile_type_at(const tr_world_t *w, int32_t x, int32_t y)
{
    return w->tile_type[tr_tile_id(w, x, y)];
}

/* INTEGRATE: candidate shared helper tr_worldgen_tile_sand
 * Main.tileSand. Main.cs 1229 and Main.cs 6550-6553. True for 53, 112, 116,
 * 234. Index >= TileID.Count (693) is IndexOutOfRangeException. */
static int tile_sand_lookup(uint16_t type)
{
    if ((int32_t)type >= TR_TILE_ID_COUNT_GEMS)
        return -1;
    switch (type) {
    case (uint16_t)TR_TILE_SAND:
    case (uint16_t)TR_TILE_EBONSAND:
    case (uint16_t)TR_TILE_PEARLSAND:
    case (uint16_t)TR_TILE_CRIMSAND:
        return 1;
    default:
        return 0;
    }
}

/* WorldGen.cs 8964-8983 switch, then *= 0.2. */
static double gem_vein_count(int32_t max_x, int32_t gem_type)
{
    double n = 0.0;

    switch (gem_type) {
    case 67:
        n = (double)max_x * 0.5;
        break;
    case 66:
        n = (double)max_x * 0.45;
        break;
    case 63:
        n = (double)max_x * 0.3;
        break;
    case 65:
        n = (double)max_x * 0.25;
        break;
    case 64:
        n = (double)max_x * 0.1;
        break;
    case 68:
        n = (double)max_x * 0.05;
        break;
    default:
        break;
    }
    return n * 0.2;
}

static int place_one_vein(tr_worldgen_sim_t *sim, int32_t max_x, int32_t max_y,
                          int32_t surf_i, int32_t gem_type)
{
    const tr_world_t *w = sim->world;
    int32_t num721;
    int32_t num722;
    int32_t str;
    int32_t steps;
    int rc;

    /* WorldGen.cs 8988-8989 genRand.Next(0, maxTilesX) then
     * Next((int)Main.worldSurface, maxTilesY). */
    rc = next_range_or_throw(&sim->gen_rand, 0, max_x, SITE_P36_X, &num721);
    if (rc != TR_WG_OK)
        return rc;
    rc = next_range_or_throw(&sim->gen_rand, surf_i, max_y, SITE_P36_Y, &num722);
    if (rc != TR_WG_OK)
        return rc;
    /* WorldGen.cs 8989-8992: while type != 1, resample. Tile indexer throws
     * on OOB. Type is read without an active() check. */
    while (1) {
        if (!in_world(w, num721, num722))
            return TR_WG_ERR_RANGE;
        if (tile_type_at(w, num721, num722) == (uint16_t)TR_TILE_STONE)
            break;
        rc = next_range_or_throw(&sim->gen_rand, 0, max_x, SITE_P36_RETRY_X,
                                 &num721);
        if (rc != TR_WG_OK)
            return rc;
        rc = next_range_or_throw(&sim->gen_rand, surf_i, max_y, SITE_P36_RETRY_Y,
                                 &num722);
        if (rc != TR_WG_OK)
            return rc;
    }
    /* WorldGen.cs 8994 TileRunner(i, j, Next(2, 6), Next(3, 7), type).
     * Defaults: addTile false, speed 0,0, noYChange false, overRide true,
     * ignoreTileType -1. Owner: tr_worldgen_tile_runner, WorldGen.cs 56742. */
    rc = next_range_or_throw(&sim->gen_rand, 2, 6, SITE_P36_STR, &str);
    if (rc != TR_WG_OK)
        return rc;
    rc = next_range_or_throw(&sim->gen_rand, 3, 7, SITE_P36_STEPS, &steps);
    if (rc != TR_WG_OK)
        return rc;
    return tr_worldgen_tile_runner(sim, num721, num722, (double)str, steps,
                                   gem_type, false, 0.0, 0.0, false, true, -1);
}

static int shift_sand_column(tr_worldgen_sim_t *sim, int32_t max_y,
                             int32_t num727, int32_t num724)
{
    tr_world_t *w = sim->world;
    int32_t num728;
    int32_t y_hi;

    y_hi = cs_sub(max_y, 10);
    /* WorldGen.cs 9010: for (num728 = 10; num728 < maxTilesY - 10; num728++). */
    for (num728 = 10; num728 < y_hi; num728 = cs_add(num728, 1)) {
        int32_t y1;
        int32_t num729;
        int32_t num730;
        uint16_t type9;
        int sand0;
        int sand1;
        size_t id_src;
        size_t id_dst;

        y1 = cs_add(num728, 1);
        if (!in_world(w, num727, num728) || !in_world(w, num727, y1))
            return TR_WG_ERR_RANGE;
        /* WorldGen.cs 9011 short-circuit: both active(), then tileSand[type]. */
        if (!tile_active(w, num727, num728) || !tile_active(w, num727, y1))
            continue;
        type9 = tile_type_at(w, num727, num728);
        sand0 = tile_sand_lookup(type9);
        if (sand0 < 0)
            return TR_WG_ERR_RANGE;
        if (!sand0)
            continue;
        sand1 = tile_sand_lookup(tile_type_at(w, num727, y1));
        if (sand1 < 0)
            return TR_WG_ERR_RANGE;
        if (!sand1)
            continue;
        /* WorldGen.cs 9014-9022. Tile.active setter: Tile.cs 527-533. */
        num729 = cs_add(num727, num724);
        num730 = y1;
        if (!in_world(w, num729, num728) || !in_world(w, num729, num730))
            return TR_WG_ERR_RANGE;
        if (tile_active(w, num729, num728) || tile_active(w, num729, num730))
            continue;
        for (;;) {
            if (!in_world(w, num729, num730))
                return TR_WG_ERR_RANGE;
            if (tile_active(w, num729, num730))
                break;
            num730 = cs_add(num730, 1);
        }
        num730 = cs_sub(num730, 1);
        if (!in_world(w, num729, num730))
            return TR_WG_ERR_RANGE;
        id_src = tr_tile_id(w, num727, num728);
        id_dst = tr_tile_id(w, num729, num730);
        w->state[id_src].bits &= ~TR_STATE_ACTIVE;
        w->state[id_dst].bits |= TR_STATE_ACTIVE;
        w->tile_type[id_dst] = type9;
    }
    return TR_WG_OK;
}

int tr_worldgen_pass_036_gems(tr_worldgen_sim_t *sim)
{
    const tr_world_t *w;
    int32_t max_x;
    int32_t max_y;
    int32_t num718;
    int32_t surf_i = 0;
    int have_surf = 0;
    int32_t num723;
    int rc;

    rc = require_pass(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = require_standard_secret_flags(sim);
    if (rc != TR_WG_OK)
        return rc;
    if (sim->tile_solid == NULL)
        return TR_WG_ERR_INVAL;
    if (sim->tile_solid_len <= TR_TILE_ROLLING_CACTUS)
        return TR_WG_ERR_RANGE;
    w = sim->world;
    max_x = sim->identity.max_tiles_x;
    max_y = sim->identity.max_tiles_y;
    if (max_x > w->width || max_y > w->height)
        return TR_WG_ERR_RANGE;
    if (w->width != max_x || w->height != max_y)
        return TR_WG_ERR_RANGE;

    /* WorldGen.cs 8959 Main.tileSolid[484] = false. */
    sim->tile_solid[TR_TILE_ROLLING_CACTUS] = 0;

    /* WorldGen.cs 8960-8996 gem types 63..68 inclusive. */
    for (num718 = 63; num718 <= 68; num718 = cs_add(num718, 1)) {
        double num719;
        int32_t num720;

        num719 = gem_vein_count(max_x, num718);
        for (num720 = 0; (double)num720 < num719; num720 = cs_add(num720, 1)) {
            if (!have_surf) {
                if (!conv_i32(sim->main_world_surface, &surf_i))
                    return TR_WG_ERR_RANGE;
                if (surf_i > max_y)
                    return TR_WG_ERR_RANGE;
                have_surf = 1;
            }
            rc = place_one_vein(sim, max_x, max_y, surf_i, num718);
            if (rc != TR_WG_OK)
                return rc;
        }
    }

    /* WorldGen.cs 8998-9028 two-direction sand shift. Rectangle.Left is X,
     * Rectangle.Right is X+Width (GenVars.UndergroundDesertLocation). */
    for (num723 = 0; num723 < 2; num723 = cs_add(num723, 1)) {
        int32_t num724 = 1;
        int32_t num725 = 5;
        int32_t num726 = cs_sub(max_x, 5);
        int32_t num727;
        int32_t guard = 0;
        int32_t desert_left;
        int32_t desert_right;

        if (num723 == 1) {
            num724 = -1;
            num725 = cs_sub(max_x, 5);
            num726 = 5;
        }
        if (num724 == 0)
            return TR_WG_ERR_RANGE;
        if (num724 > 0 && num725 > num726)
            return TR_WG_ERR_RANGE;
        if (num724 < 0 && num725 < num726)
            return TR_WG_ERR_RANGE;
        desert_left = sim->underground_desert_location.x;
        desert_right = cs_add(sim->underground_desert_location.x,
                              sim->underground_desert_location.width);
        for (num727 = num725; num727 != num726;
             num727 = cs_add(num727, num724)) {
            if (guard > max_x)
                return TR_WG_ERR_RANGE;
            guard = cs_add(guard, 1);
            if (num727 <= desert_left || num727 >= desert_right) {
                rc = shift_sand_column(sim, max_y, num727, num724);
                if (rc != TR_WG_OK)
                    return rc;
            }
        }
    }
    return TR_WG_OK;
}
