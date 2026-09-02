#include "terraria/worldgen_pass_051_remove_water_from_sand.h"

#include <stdint.h>

#include "terraria/tile_query.h"
#include "terraria/world.h"

enum {
    TR_P51_X_PAD = 400,
    TR_P51_Y_FLOOR = 100,
    TR_P51_TILE_SAND = 53,
    TR_P51_TILE_SANDSTONE_BRICK = 151,
    TR_P51_TILE_LEAF_BLOCK = 192,
    TR_P51_TILE_SANDSTONE = 396,
    TR_P51_TILE_HARDENED_SAND = 397,
    TR_P51_TILE_DESERT_FOSSIL = 404,
    TR_P51_TILE_FOSSIL_ORE = 407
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

static int preflight_tables(const tr_worldgen_sim_t *sim)
{
    if (sim->tile_solid == NULL)
        return TR_WG_ERR_INVAL;
    if (sim->tile_solid_len <= TR_P51_TILE_LEAF_BLOCK)
        return TR_WG_ERR_RANGE;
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
    /* Tile.active(): Tile.TML.VanillaRemapping.cs 26 => HasTile. */
    return (w->state[id].bits & TR_STATE_ACTIVE) != 0;
}

static int is_sand_column_type(uint16_t type)
{
    /* WorldGen.cs 9740. TileID.cs: Sand 53, Sandstone 396, HardenedSand 397,
     * DesertFossil 404, FossilOre 407, SandstoneBrick 151. */
    return type == (uint16_t)TR_P51_TILE_SAND
        || type == (uint16_t)TR_P51_TILE_SANDSTONE
        || type == (uint16_t)TR_P51_TILE_HARDENED_SAND
        || type == (uint16_t)TR_P51_TILE_DESERT_FOSSIL
        || type == (uint16_t)TR_P51_TILE_FOSSIL_ORE
        || type == (uint16_t)TR_P51_TILE_SANDSTONE_BRICK;
}

int tr_worldgen_pass_051_remove_water_from_sand(tr_worldgen_sim_t *sim)
{
    tr_world_t *w;
    int32_t max_x;
    int32_t max_y;
    int32_t num603;
    int32_t x_hi;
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
    w = sim->world;
    max_x = sim->identity.max_tiles_x;
    max_y = sim->identity.max_tiles_y;
    if (max_x > w->width || max_y > w->height)
        return TR_WG_ERR_RANGE;

    /*
     * WorldGen.cs 9734-9757. progress.Set is skipped. No genRand or Main.rand.
     * Outer x from 400 to maxTilesX-400. Inner y from 100 while
     * (double)y < Main.worldSurface - 1.0. First active cell in that range
     * decides the column; sand-family types then walk up, zeroing liquid
     * amount on inactive cells until an active cell or y==100.
     */
    x_hi = cs_sub(max_x, TR_P51_X_PAD);
    for (num603 = TR_P51_X_PAD; num603 < x_hi; num603 = cs_add(num603, 1)) {
        int32_t num604;

        for (num604 = TR_P51_Y_FLOOR;
             (double)num604 < sim->main_world_surface - 1.0;
             num604 = cs_add(num604, 1)) {
            size_t id;
            uint16_t type7;

            rc = tile_id_at(w, num603, num604, &id);
            if (rc != TR_WG_OK)
                return rc;
            if (!tile_active(w, id))
                continue;
            /* Tile.type: Tile.TML.VanillaRemapping.cs 16. */
            type7 = w->tile_type[id];
            if (is_sand_column_type(type7)) {
                int32_t num605 = num604;

                while (num605 > TR_P51_Y_FLOOR) {
                    size_t above;

                    num605 = cs_sub(num605, 1);
                    rc = tile_id_at(w, num603, num605, &above);
                    if (rc != TR_WG_OK)
                        return rc;
                    if (tile_active(w, above))
                        break;
                    /*
                     * WorldGen.cs 9747: Main.tile[x, y].liquid = 0.
                     * Tile.liquid is ref LiquidAmount
                     * (Tile.TML.VanillaRemapping.cs 143). LiquidType
                     * (line 149) and skip/checking flags stay.
                     */
                    w->liquid[above].amount = 0;
                }
            }
            break;
        }
    }

    /* WorldGen.cs 9756: Main.tileSolid[192] = true. TileID.LeafBlock. */
    sim->tile_solid[TR_P51_TILE_LEAF_BLOCK] = 1;
    return TR_WG_OK;
}
