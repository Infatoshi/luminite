/* Settle Liquids Again worldgen pass (pass 98).
 *
 * WorldGen.cs 12923-12970: GenPass "Settle Liquids Again"
 * Reuses pass 50 settle machinery (QuickWater, WaterCheck, UpdateLiquid).
 * Extra vs pass 50: getGoodWorldGen sets Main.tileSolid[56] = true. */

#include "terraria/worldgen_pass_098_settle_liquids_again.h"

#include "terraria/worldgen_pass_050_settle_liquids.h"

enum {
    TR_TILE_OBSIDIAN = 56
};

static int require_pass(const tr_worldgen_sim_t *sim)
{
    const tr_world_t *w;

    if (sim == NULL || sim->world == NULL)
        return TR_WG_ERR_INVAL;
    w = sim->world;
    if (w->tile_type == NULL || w->wall_type == NULL || w->liquid == NULL
        || w->state == NULL)
        return TR_WG_ERR_INVAL;
    if (sim->tile_solid == NULL || sim->tile_solid_top == NULL)
        return TR_WG_ERR_INVAL;
    if (sim->tile_solid_len < 547 || sim->tile_solid_top_len < 547)
        return TR_WG_ERR_INVAL;
    if (sim->liquids == NULL || sim->liquid_buffer == NULL)
        return TR_WG_ERR_INVAL;
    /* WorldGen.cs 12928-12929: notTheBees calls NotTheBees(). Remix / drunk
     * and the other secret seeds are not in this delegate but stay fail-closed
     * with the rest of the standard-world gate. getGoodWorldGen is handled. */
    if (sim->identity.drunk || sim->identity.remix
        || sim->identity.dont_starve || sim->identity.not_the_bees
        || sim->identity.tenth_anniversary || sim->identity.no_traps
        || sim->identity.zenith)
        return TR_WG_ERR_UNIMPLEMENTED;
    return TR_WG_OK;
}

int tr_worldgen_pass_098_settle_liquids_again(tr_worldgen_sim_t *sim)
{
    int rc;

    rc = require_pass(sim);
    if (rc != TR_WG_OK)
        return rc;

    /* WorldGen.cs 12924-12925. Pass 58 Life Crystals cleared this for
     * getGoodWorldGen; restore solidity before the second settle. */
    if (sim->identity.for_the_worthy)
        sim->tile_solid[TR_TILE_OBSIDIAN] = 1;

    return tr_worldgen_settle_liquids(sim);
}
