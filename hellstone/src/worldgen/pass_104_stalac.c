/* Registered pass 104: WorldGen "Stalac" lambda, WorldGen.cs 13766-13835.
 * Underground gem-tree attempts (TryGrowingTreeByType 18547) then PlaceTight
 * of tile 165 (27943). Surface ice / ebonstone / crimstone PlaceTight. */

#include "terraria/worldgen_pass_104_stalac.h"

#include <stdint.h>

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_grow_tree.h"
#include "terraria/worldgen_queries.h"
#include "terraria/worldgen_tile_core.h"

enum {
    TR_P104_X_PAD = 20,
    TR_P104_Y_BOTTOM_PAD = 20,
    TR_P104_Y_SURFACE_LO = 5,
    SITE_P104_TREE_CHANCE = 10400,
    SITE_P104_TREE_KIND = 10401,
    SITE_P104_TIGHT_CHANCE = 10402,
    SITE_P104_ICE_CHANCE = 10403,
    SITE_P104_EBON_CEIL = 10404,
    SITE_P104_EBON_FLOOR = 10405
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
    /* WorldGen.cs 13770 short-circuits Next(5) when tenthAnniversaryWorld or
     * drunkWorldGen. Fail closed with the neighboring late-pass convention. */
    if (sim->identity.remix || sim->identity.drunk || sim->identity.dont_starve
        || sim->identity.not_the_bees
        || sim->identity.for_the_worthy || sim->identity.no_traps
        || sim->identity.zenith)
        return TR_WG_ERR_UNIMPLEMENTED;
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
    if (!tr_worldgen_tile_in_array(w, x, y))
        return TR_WG_ERR_RANGE;
    *id = tr_tile_id(w, x, y);
    return TR_WG_OK;
}

static int tile_active(const tr_world_t *w, size_t id)
{
    return (w->state[id].bits & TR_STATE_ACTIVE) != 0;
}

static void set_slope(tr_world_t *w, size_t id, uint32_t slope)
{
    uint32_t bits;

    /* Tile.slope setter, Tile.cs 597-599. */
    bits = w->state[id].bits;
    bits &= ~TR_STATE_SLOPE_MASK;
    bits |= (slope & 7u) << TR_STATE_SLOPE_SHIFT;
    w->state[id].bits = bits;
}

/* WorldGen.cs 13801 / 13804 host filter. */
static int is_stalac_host(int32_t type)
{
    return type == 1 || type == 147 || type == 161 || type == 25 || type == 203
        || tr_tile_sets_main_tile_stone(type)
        || tr_worldgen_tbl_moss(type);
}

static int32_t gem_tree_type_from_roll(int32_t num26)
{
    /* WorldGen.cs 13773-13795. */
    switch (num26) {
    case 0:
        return 583;
    case 1:
        return 584;
    case 2:
        return 585;
    case 3:
        return 586;
    case 4:
        return 587;
    case 5:
        return 588;
    case 6:
        return 589;
    default:
        return 0;
    }
}

int tr_worldgen_pass_104_stalac(tr_worldgen_sim_t *sim)
{
    tr_world_t *w;
    int32_t max_x;
    int32_t max_y;
    int32_t x_hi;
    int32_t y_hi;
    int32_t surface;
    int32_t num24;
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

    rc = conv_i32(sim->main_world_surface, &surface);
    if (rc != TR_WG_OK)
        return rc;

    tr_wg_rng_scope("Stalac");

    /* WorldGen.cs 13768: num24 < Main.maxTilesX - 20. */
    x_hi = cs_sub(max_x, TR_P104_X_PAD);
    /* WorldGen.cs 13769: num25 < Main.maxTilesY - 20. */
    y_hi = cs_sub(max_y, TR_P104_Y_BOTTOM_PAD);

    for (num24 = TR_P104_X_PAD; num24 < x_hi; num24 = cs_add(num24, 1)) {
        int32_t num25;
        int32_t num27;

        /* WorldGen.cs 13769: y from (int)Main.worldSurface. */
        for (num25 = surface; num25 < y_hi; num25 = cs_add(num25, 1)) {
            size_t id;
            size_t id_up;

            rc = tile_id_at(w, num24, num25, &id);
            if (rc != TR_WG_OK)
                return rc;
            rc = tile_id_at(w, num24, cs_sub(num25, 1), &id_up);
            if (rc != TR_WG_OK)
                return rc;

            /* WorldGen.cs 13770: tenth short-circuits Next(5). */
            if ((sim->identity.tenth_anniversary
                 || tr_rng_next_max(&sim->gen_rand, 5,
                                    SITE_P104_TREE_CHANCE) == 0)
                && w->liquid[id_up].amount == 0) {
                int32_t num26;
                int32_t tree_tile_type;
                int grown;

                num26 = tr_rng_next_max(&sim->gen_rand, 7, SITE_P104_TREE_KIND);
                tree_tile_type = gem_tree_type_from_roll(num26);
                grown = 0;
                rc = tr_worldgen_try_growing_tree_by_type(sim, tree_tile_type,
                                                          num24, num25, &grown);
                if (rc != TR_WG_OK)
                    return rc;
                rc = tile_id_at(w, num24, num25, &id);
                if (rc != TR_WG_OK)
                    return rc;
            }

            /* WorldGen.cs 13800. oceanDepths then active then Next(5). */
            if (!tr_worldgen_ocean_depths(sim, num24, num25)
                && !tile_active(w, id)
                && tr_rng_next_max(&sim->gen_rand, 5, SITE_P104_TIGHT_CHANCE)
                    == 0) {
                size_t id_dn;
                int32_t host;

                rc = tile_id_at(w, num24, cs_add(num25, 1), &id_dn);
                if (rc != TR_WG_OK)
                    return rc;
                host = (int32_t)w->tile_type[id_up];
                /* WorldGen.cs 13801-13802. */
                if (is_stalac_host(host) && !tile_active(w, id)
                    && !tile_active(w, id_dn))
                    set_slope(w, id_up, 0);
                host = (int32_t)w->tile_type[id_dn];
                /* WorldGen.cs 13804-13805. */
                if (is_stalac_host(host) && !tile_active(w, id)
                    && !tile_active(w, id_up))
                    set_slope(w, id_dn, 0);
                /* WorldGen.cs 13807 PlaceTight. */
                rc = tr_worldgen_place_tight(sim, num24, num25);
                if (rc != TR_WG_OK)
                    return rc;
            }
        }

        /* WorldGen.cs 13811: y from 5 to (int)Main.worldSurface. */
        for (num27 = TR_P104_Y_SURFACE_LO; num27 < surface;
             num27 = cs_add(num27, 1)) {
            size_t id;
            size_t id_up;
            size_t id_dn;
            int32_t host_up;
            int32_t host_dn;

            rc = tile_id_at(w, num24, num27, &id);
            if (rc != TR_WG_OK)
                return rc;
            rc = tile_id_at(w, num24, cs_sub(num27, 1), &id_up);
            if (rc != TR_WG_OK)
                return rc;
            rc = tile_id_at(w, num24, cs_add(num27, 1), &id_dn);
            if (rc != TR_WG_OK)
                return rc;

            /* WorldGen.cs 13812-13817 ice ceiling. */
            host_up = (int32_t)w->tile_type[id_up];
            if ((host_up == 147 || host_up == 161)
                && tr_rng_next_max(&sim->gen_rand, 5, SITE_P104_ICE_CHANCE)
                    == 0) {
                if (!tile_active(w, id) && !tile_active(w, id_dn))
                    set_slope(w, id_up, 0);
                rc = tr_worldgen_place_tight(sim, num24, num27);
                if (rc != TR_WG_OK)
                    return rc;
            }

            /* WorldGen.cs 13819-13823. Re-read y-1 after ice PlaceTight. */
            host_up = (int32_t)w->tile_type[id_up];
            if ((host_up == 25 || host_up == 203)
                && tr_rng_next_max(&sim->gen_rand, 5, SITE_P104_EBON_CEIL)
                    == 0) {
                if (!tile_active(w, id) && !tile_active(w, id_dn))
                    set_slope(w, id_up, 0);
                rc = tr_worldgen_place_tight(sim, num24, num27);
                if (rc != TR_WG_OK)
                    return rc;
            }

            /* WorldGen.cs 13826-13830. Re-read y+1 after ceiling PlaceTight. */
            host_dn = (int32_t)w->tile_type[id_dn];
            if ((host_dn == 25 || host_dn == 203)
                && tr_rng_next_max(&sim->gen_rand, 5, SITE_P104_EBON_FLOOR)
                    == 0) {
                if (!tile_active(w, id) && !tile_active(w, id_up))
                    set_slope(w, id_dn, 0);
                rc = tr_worldgen_place_tight(sim, num24, num27);
                if (rc != TR_WG_OK)
                    return rc;
            }
        }
    }

    return TR_WG_OK;
}
