/* Registered pass 86: WorldGen "Webs And Honey" lambda, WorldGen.cs 12266-12309.
 * Hive wall 86 converts liquid to honey and may PlaceTight. Spider wall 62
 * clears liquid and may PlaceTile cobweb 51 plus TileFrame. */

#include "terraria/worldgen_pass_086_webs_and_honey.h"

#include <stdint.h>

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_tile_core.h"

enum {
    TR_P86_WALL_SPIDER = 62,
    TR_P86_WALL_HIVE = 86,
    TR_P86_TILE_COBWEB = 51,
    TR_P86_LIQUID_HONEY = 2,
    TR_P86_X_PAD = 100,
    TR_P86_Y_BOTTOM_PAD = 100,
    TR_P86_DONT_STARVE_Y = 50,
    SITE_P86_TIGHT = 8600,
    SITE_P86_WEB = 8601,
    SITE_P86_RADIUS = 8602
};

static int32_t cs_sub(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a - (uint32_t)b);
}

static int32_t cs_add(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a + (uint32_t)b);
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
    /* WorldGen.cs 12270-12271: dontStarveWorldGen sets the y start to 50.
     * Other secret seeds do not change this body. Fail closed with the
     * neighboring late-pass convention. */
    if (sim->identity.remix || sim->identity.drunk || sim->identity.dont_starve
        || sim->identity.tenth_anniversary || sim->identity.not_the_bees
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

static int in_array(const tr_world_t *w, int32_t x, int32_t y)
{
    return x >= 0 && x < w->width && y >= 0 && y < w->height;
}

static int active_at(const tr_world_t *w, size_t id)
{
    return (w->state[id].bits & TR_STATE_ACTIVE) != 0;
}

/* Tile.TML.VanillaRemapping.cs 266-271 SetIsLiquidType(Honey, true). */
static void tile_honey(tr_liquid_t *liq, int on)
{
    uint8_t t = (uint8_t)(liq->flags & TR_LIQUID_TYPE_MASK);

    if (on) {
        liq->flags = (uint8_t)((liq->flags & (uint8_t)~TR_LIQUID_TYPE_MASK)
                               | (uint8_t)TR_P86_LIQUID_HONEY);
    } else if (t == (uint8_t)TR_P86_LIQUID_HONEY) {
        liq->flags = (uint8_t)(liq->flags & (uint8_t)~TR_LIQUID_TYPE_MASK);
    }
}

/* Tile.TML.VanillaRemapping.cs 266-271 SetIsLiquidType(Lava, false). */
static void tile_lava(tr_liquid_t *liq, int on)
{
    uint8_t t = (uint8_t)(liq->flags & TR_LIQUID_TYPE_MASK);

    if (on) {
        liq->flags = (uint8_t)((liq->flags & (uint8_t)~TR_LIQUID_TYPE_MASK)
                               | (uint8_t)TR_LIQUID_LAVA);
    } else if (t == (uint8_t)TR_LIQUID_LAVA) {
        liq->flags = (uint8_t)(liq->flags & (uint8_t)~TR_LIQUID_TYPE_MASK);
    }
}

int tr_worldgen_pass_086_webs_and_honey(tr_worldgen_sim_t *sim)
{
    tr_world_t *w;
    int32_t max_x;
    int32_t max_y;
    int32_t x_hi;
    int32_t y_hi;
    int32_t num265;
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

    /* WorldGen.cs 12268: num265 < Main.maxTilesX - 100. */
    x_hi = cs_sub(max_x, TR_P86_X_PAD);
    /* WorldGen.cs 12273: num267 < Main.maxTilesY - 100. */
    y_hi = cs_sub(max_y, TR_P86_Y_BOTTOM_PAD);

    for (num265 = TR_P86_X_PAD; num265 < x_hi; num265 = cs_add(num265, 1)) {
        int32_t num266;
        int32_t num267;

        /* WorldGen.cs 12269: (int)Main.worldSurface. dontStarve is fail-closed. */
        rc = conv_i32(sim->main_world_surface, &num266);
        if (rc != TR_WG_OK)
            return rc;
        if (sim->identity.dont_starve)
            num266 = TR_P86_DONT_STARVE_Y;

        for (num267 = num266; num267 < y_hi; num267 = cs_add(num267, 1)) {
            size_t id;

            if (!in_array(w, num265, num267))
                return TR_WG_ERR_RANGE;
            id = tr_tile_id(w, num265, num267);

            /* WorldGen.cs 12274-12279. */
            if (w->wall_type[id] == (uint16_t)TR_P86_WALL_HIVE) {
                if (w->liquid[id].amount > 0)
                    tile_honey(&w->liquid[id], 1);
                if (tr_rng_next_max(&sim->gen_rand, 3, SITE_P86_TIGHT) == 0) {
                    rc = tr_worldgen_place_tight(sim, num265, num267);
                    if (rc != TR_WG_OK)
                        return rc;
                }
            }

            /* WorldGen.cs 12282-12285. */
            if (w->wall_type[id] == (uint16_t)TR_P86_WALL_SPIDER) {
                w->liquid[id].amount = 0;
                tile_lava(&w->liquid[id], 0);
            }

            /* WorldGen.cs 12287-12306. */
            if (w->wall_type[id] == (uint16_t)TR_P86_WALL_SPIDER
                && !active_at(w, id)
                && tr_rng_next_max(&sim->gen_rand, 10, SITE_P86_WEB) != 0) {
                int32_t num268;
                int32_t num269;
                int32_t num270;
                int32_t num271;
                int32_t num272;
                int32_t num273;
                int flag7 = 0;

                num268 = tr_rng_next_range(&sim->gen_rand, 2, 5, SITE_P86_RADIUS);
                num269 = cs_sub(num265, num268);
                num270 = cs_add(num265, num268);
                num271 = cs_sub(num267, num268);
                num272 = cs_add(num267, num268);
                for (num273 = num269; num273 <= num270;
                     num273 = cs_add(num273, 1)) {
                    int32_t num274;

                    for (num274 = num271; num274 <= num272;
                         num274 = cs_add(num274, 1)) {
                        int st = tr_worldgen_solid_tile(sim, num273, num274, 0);

                        if (st < 0)
                            return st;
                        if (st) {
                            flag7 = 1;
                            break;
                        }
                    }
                }

                if (flag7) {
                    rc = tr_worldgen_place_tile(sim, num265, num267,
                                                TR_P86_TILE_COBWEB, true, false,
                                                -1, 0);
                    if (rc < 0)
                        return rc;
                    rc = tr_worldgen_tile_frame(sim, num265, num267, 0);
                    if (rc < 0)
                        return rc;
                }
            }
        }
    }

    return TR_WG_OK;
}
