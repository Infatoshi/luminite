/* Registered pass 94: WorldGen "Random Gems" lambda, WorldGen.cs 12795-12824.
 * Scatters exposed gems (tile 178) through the rock layer, then amber
 * clusters (style 6) on sandstone/hardened-sand walls. PlaceTile type 178
 * is the shared gem path from pass 65. */

#include "terraria/worldgen_pass_094_random_gems.h"

#include <stdint.h>

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/wall_sets.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_tile_core.h"

enum {
    TR_TILE_EXPOSED_GEM = 178,
    TR_WALL_PLANKED = 27,
    TR_WALL_SANDSTONE = 187,
    TR_WALL_HARDENED_SAND = 216,
    TR_P94_X_PAD = 20,
    TR_P94_Y_BOTTOM_PAD = 300,
    TR_P94_AMBER_STYLE = 6,
    SITE_P94_X = 9400,
    SITE_P94_Y = 9401,
    SITE_P94_STYLE = 9402,
    SITE_P94_DESERT_X = 9403,
    SITE_P94_DESERT_Y = 9404,
    SITE_P94_DESERT_W1 = 9405,
    SITE_P94_DESERT_W2 = 9406,
    SITE_P94_DESERT_H1 = 9407,
    SITE_P94_DESERT_H2 = 9408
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

    if (sim == NULL || sim->world == NULL || sim->tile_solid == NULL)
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
    /* WorldGen.cs 12795-12824 has no secret-seed branch. Fail closed. */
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

static int tile_id_at(const tr_world_t *w, int32_t x, int32_t y, size_t *id)
{
    /* Main.tile indexer throws on OOB. Native RANGE. */
    if (!tr_worldgen_tile_in_array(w, x, y))
        return TR_WG_ERR_RANGE;
    *id = tr_tile_id(w, x, y);
    return TR_WG_OK;
}

static int tile_active(const tr_world_t *w, size_t id)
{
    return (w->state[id].bits & TR_STATE_ACTIVE) != 0;
}

/* WorldGen.cs 12802-12803 nested ternary on genRand.Next(12). */
static int32_t gem_style_from_roll(int32_t num187)
{
    if (num187 >= 3) {
        if (num187 < 6)
            return 1;
        if (num187 < 8)
            return 2;
        if (num187 < 10)
            return 3;
        if (num187 >= 11)
            return 5;
        return 4;
    }
    return 0;
}

static int place_exposed_gem(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                             int32_t style)
{
    int rc;

    rc = tr_worldgen_place_tile(sim, x, y, TR_TILE_EXPOSED_GEM, true, false, -1,
                                style);
    if (rc < 0)
        return rc;
    return TR_WG_OK;
}

int tr_worldgen_pass_094_random_gems(tr_worldgen_sim_t *sim)
{
    const tr_world_t *w;
    int32_t max_x;
    int32_t max_y;
    int32_t x_hi;
    int32_t y_bottom;
    int32_t rock_y;
    int32_t surface_y;
    int32_t num184;
    int32_t num189;
    int rc;

    rc = require_pass(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = require_standard_secret_flags(sim);
    if (rc != TR_WG_OK)
        return rc;

    w = sim->world;
    max_x = sim->identity.max_tiles_x;
    max_y = sim->identity.max_tiles_y;
    if (max_x > w->width || max_y > w->height)
        return TR_WG_ERR_RANGE;
    if (w->width != max_x || w->height != max_y)
        return TR_WG_ERR_RANGE;

    x_hi = cs_sub(max_x, TR_P94_X_PAD);
    y_bottom = cs_sub(max_y, TR_P94_Y_BOTTOM_PAD);
    rc = conv_i32(sim->main_rock_layer, &rock_y);
    if (rc != TR_WG_OK)
        return rc;
    rc = conv_i32(sim->main_world_surface, &surface_y);
    if (rc != TR_WG_OK)
        return rc;

    /* WorldGen.cs 12797-12806 first scatter: rock layer, style by Next(12). */
    for (num184 = 0; num184 < max_x; num184 = cs_add(num184, 1)) {
        int32_t num185;
        int32_t num186;
        size_t id;
        uint16_t wall;

        rc = next_range_or_throw(&sim->gen_rand, TR_P94_X_PAD, x_hi, SITE_P94_X,
                                 &num185);
        if (rc != TR_WG_OK)
            return rc;
        rc = next_range_or_throw(&sim->gen_rand, rock_y, y_bottom, SITE_P94_Y,
                                 &num186);
        if (rc != TR_WG_OK)
            return rc;
        rc = tile_id_at(w, num185, num186, &id);
        if (rc != TR_WG_OK)
            return rc;
        wall = w->wall_type[id];
        /* WorldGen.cs 12800: !active && !lava() && !wallDungeon && wall != 27. */
        if (!tile_active(w, id) && !tr_worldgen_tile_lava(w, id)
            && !tr_wall_sets_main_wall_dungeon((int32_t)wall)
            && wall != (uint16_t)TR_WALL_PLANKED) {
            int32_t num187;
            int32_t num188;

            num187 = tr_rng_next_max(&sim->gen_rand, 12, SITE_P94_STYLE);
            num188 = gem_style_from_roll(num187);
            rc = place_exposed_gem(sim, num185, num186, num188);
            if (rc != TR_WG_OK)
                return rc;
        }
    }

    /* WorldGen.cs 12808-12823 second scatter: desert walls, amber style 6. */
    for (num189 = 0; num189 < max_x; num189 = cs_add(num189, 1)) {
        int32_t num190;
        int32_t num191;
        size_t id;
        uint16_t wall;

        rc = next_range_or_throw(&sim->gen_rand, TR_P94_X_PAD, x_hi,
                                 SITE_P94_DESERT_X, &num190);
        if (rc != TR_WG_OK)
            return rc;
        rc = next_range_or_throw(&sim->gen_rand, surface_y, y_bottom,
                                 SITE_P94_DESERT_Y, &num191);
        if (rc != TR_WG_OK)
            return rc;
        rc = tile_id_at(w, num190, num191, &id);
        if (rc != TR_WG_OK)
            return rc;
        wall = w->wall_type[id];
        /* WorldGen.cs 12811: !active && !lava() && (wall 216 || wall 187). */
        if (!tile_active(w, id) && !tr_worldgen_tile_lava(w, id)
            && (wall == (uint16_t)TR_WALL_HARDENED_SAND
                || wall == (uint16_t)TR_WALL_SANDSTONE)) {
            int32_t num192;
            int32_t num193;
            int32_t num194;
            int32_t num195;
            int32_t num196;

            rc = next_range_or_throw(&sim->gen_rand, 1, 4, SITE_P94_DESERT_W1,
                                     &num192);
            if (rc != TR_WG_OK)
                return rc;
            rc = next_range_or_throw(&sim->gen_rand, 1, 4, SITE_P94_DESERT_W2,
                                     &num193);
            if (rc != TR_WG_OK)
                return rc;
            rc = next_range_or_throw(&sim->gen_rand, 1, 4, SITE_P94_DESERT_H1,
                                     &num194);
            if (rc != TR_WG_OK)
                return rc;
            rc = next_range_or_throw(&sim->gen_rand, 1, 4, SITE_P94_DESERT_H2,
                                     &num195);
            if (rc != TR_WG_OK)
                return rc;
            for (num196 = cs_sub(num190, num192);
                 num196 < cs_add(num190, num193);
                 num196 = cs_add(num196, 1)) {
                int32_t num197;

                for (num197 = cs_sub(num191, num194);
                     num197 < cs_add(num191, num195);
                     num197 = cs_add(num197, 1)) {
                    size_t cid;

                    rc = tile_id_at(w, num196, num197, &cid);
                    if (rc != TR_WG_OK)
                        return rc;
                    if (!tile_active(w, cid)) {
                        rc = place_exposed_gem(sim, num196, num197,
                                               TR_P94_AMBER_STYLE);
                        if (rc != TR_WG_OK)
                            return rc;
                    }
                }
            }
        }
    }

    return TR_WG_OK;
}
