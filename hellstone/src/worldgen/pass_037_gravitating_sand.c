#include "terraria/worldgen_pass_037_gravitating_sand.h"

#include <stdint.h>

#include "terraria/numeric.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_tile_core.h"

enum {
    TR_P37_TILE_SAND = 53,
    TR_P37_TILE_EBONSAND = 112,
    TR_P37_TILE_PEARLSAND = 116,
    TR_P37_TILE_SILT = 123,
    TR_P37_TILE_SLUSH = 224,
    TR_P37_TILE_CRIMSAND = 234,
    TR_P37_TILE_COPPER_COIN_PILE = 330,
    TR_P37_TILE_SILVER_COIN_PILE = 331,
    TR_P37_TILE_GOLD_COIN_PILE = 332,
    TR_P37_TILE_PLATINUM_COIN_PILE = 333,
    TR_P37_TILE_SHELL_PILE = 495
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

/*
 * INTEGRATE: candidate shared helper tr_worldgen_tile_falling
 * TileID.Sets.Falling, TileID.cs 423:
 * Factory.CreateBoolSet(53, 234, 112, 116, 224, 123, 330, 331, 332, 333, 495)
 * Length is TileID.Count (693). Index >= Count throws.
 */
static int tile_falling(uint16_t type, int *out)
{
    if ((int32_t)type >= TR_TILE_ID_COUNT_QUERY)
        return TR_WG_ERR_RANGE;
    switch (type) {
    case (uint16_t)TR_P37_TILE_SAND:
    case (uint16_t)TR_P37_TILE_EBONSAND:
    case (uint16_t)TR_P37_TILE_PEARLSAND:
    case (uint16_t)TR_P37_TILE_SILT:
    case (uint16_t)TR_P37_TILE_SLUSH:
    case (uint16_t)TR_P37_TILE_CRIMSAND:
    case (uint16_t)TR_P37_TILE_COPPER_COIN_PILE:
    case (uint16_t)TR_P37_TILE_SILVER_COIN_PILE:
    case (uint16_t)TR_P37_TILE_GOLD_COIN_PILE:
    case (uint16_t)TR_P37_TILE_PLATINUM_COIN_PILE:
    case (uint16_t)TR_P37_TILE_SHELL_PILE:
        *out = 1;
        return TR_WG_OK;
    default:
        *out = 0;
        return TR_WG_OK;
    }
}

int tr_worldgen_pass_037_gravitating_sand(tr_worldgen_sim_t *sim)
{
    const tr_world_t *w;
    int32_t max_x;
    int32_t max_y;
    int32_t surface_i;
    int32_t num714;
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

    /* WorldGen.cs 9041: (int)Main.worldSurface is conv.i4. */
    surface_i = tr_f64_to_i32(sim->main_world_surface);

    /*
     * WorldGen.cs 9033-9050. Outer x, inner y from maxTilesY-1 down to 1.
     * progress.Set is skipped. No genRand or Main.rand draws.
     */
    for (num714 = 0; num714 < max_x; num714 = cs_add(num714, 1)) {
        int flag45 = 0;
        int32_t num715 = 0;
        int32_t num716;

        for (num716 = cs_sub(max_y, 1); num716 > 0;
             num716 = cs_sub(num716, 1)) {
            int sloped;
            uint16_t type8;
            int falling;

            /* WorldGen.SolidOrSlopedTile(x, y), WorldGen.cs 51895 then 51879. */
            sloped = tr_worldgen_solid_or_sloped_tile(sim, num714, num716);
            if (sloped < 0)
                return TR_WG_ERR_RANGE;
            if (!sloped)
                continue;
            type8 = w->tile_type[tr_tile_id(w, num714, num716)];
            /*
             * Short-circuit: flag45 && y < (int)worldSurface &&
             * y != num715-1 && TileID.Sets.Falling[type].
             */
            if (flag45 && num716 < surface_i
                && num716 != cs_sub(num715, 1)) {
                rc = tile_falling(type8, &falling);
                if (rc != TR_WG_OK)
                    return rc;
                if (falling) {
                    int32_t num717;

                    for (num717 = num716; num717 < num715;
                         num717 = cs_add(num717, 1)) {
                        /* Tile.ResetToType, Tile.cs 287-304. Keeps wall. */
                        rc = tr_worldgen_reset_to_type(sim, num714, num717,
                                                       type8);
                        if (rc != TR_WG_OK)
                            return rc;
                    }
                }
            }
            flag45 = 1;
            num715 = num716;
        }
    }
    return TR_WG_OK;
}
