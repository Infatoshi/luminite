#include "terraria/worldgen_pass_081_guide.h"

#include <stdint.h>
#include <string.h>

#include "terraria/collision_tile.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/npc_defaults.h"
#include "terraria/world.h"
#include "terraria/worldgen_sim.h"

enum {
    TR_NPC_GUIDE = 22,
    TR_GUIDE_NAME_COUNT = 36,
    TR_NPC_ACTIVE_TIME = 750,
    TR_NPC_DEFAULT_TARGET = 255,
    SITE_P81_GUIDE_NAME_1 = 8100,
    SITE_P81_GUIDE_NAME_2 = 8101
};

static int32_t cs_sub(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a - (uint32_t)b);
}

static int32_t cs_mul(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a * (uint32_t)b);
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
    if (sim->spawn_tile_x < 0 || sim->spawn_tile_x >= sim->identity.max_tiles_x)
        return TR_WG_ERR_RANGE;
    if (sim->spawn_tile_y < 0 || sim->spawn_tile_y >= sim->identity.max_tiles_y)
        return TR_WG_ERR_RANGE;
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

/* NPC.cs:65284 GetAvailableNPCSlot(Type, startIndex) */
static int get_available_npc_slot(const tr_worldgen_sim_t *sim, int32_t *out_slot)
{
    int32_t i;

    /* For Type=22, SpawnFromLastEmptySlot is false; startIndex is 0, limit is 200. */
    for (i = 0; i < 200; i++) {
        if (!sim->npcs[i].active) {
            *out_slot = i;
            return TR_WG_OK;
        }
    }
    return TR_WG_ERR_OVERFLOW;
}

/* WorldGen.cs:12088 AddGenerationPass("Guide", ...) */
int tr_worldgen_pass_081_guide(tr_worldgen_sim_t *sim)
{
    int rc;
    int32_t slot;
    int32_t spawn_x;
    int32_t spawn_y;
    int64_t w64;
    int64_t h64;
    int32_t width;
    int32_t height;
    tr_worldgen_npc_slot_t *npc;
    tr_collision_ctx_t ctx;
    tr_vec2_t pos;
    int wet;

    rc = require_pass(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = require_standard_secret_flags(sim);
    if (rc != TR_WG_OK)
        return rc;

    spawn_x = sim->spawn_tile_x;
    spawn_y = sim->spawn_tile_y;

    /* WorldGen.cs:12187 int num297 = NPC.NewNPC(..., spawnTileX * 16, spawnTileY * 16, 22); */
    rc = get_available_npc_slot(sim, &slot);
    if (rc != TR_WG_OK)
        return rc;

    w64 = tr_npc_defaults_width(TR_NPC_GUIDE);
    h64 = tr_npc_defaults_height(TR_NPC_GUIDE);
    if (w64 < 0 || w64 > 2147483647LL || h64 < 0 || h64 > 2147483647LL)
        return TR_WG_ERR_RANGE;
    width = (int32_t)w64;
    height = (int32_t)h64;

    /* NPC.cs:65258 GiveTownUniqueDataToNPCsThatNeedIt(Type, availableNPCSlot):
     * 1) nPC.GivenName = nPC.getNewNPCName() -> Language.RandomFromCategory("GuideNames", genRand)
     *    draws Next(36).
     * 2) TownNPCProfiles.Instance.GetProfile -> StackedNPCProfile with LegacyNPCProfile
     *    RollVariation() returns 0 (no draws).
     *    GetNameForVariant() calls npc.getNewNPCName() again -> draws Next(36). */
    (void)tr_rng_next_max(&sim->gen_rand, TR_GUIDE_NAME_COUNT, SITE_P81_GUIDE_NAME_1);
    (void)tr_rng_next_max(&sim->gen_rand, TR_GUIDE_NAME_COUNT, SITE_P81_GUIDE_NAME_2);

    npc = &sim->npcs[slot];
    memset(npc, 0, sizeof(*npc));
    npc->active = 1;
    npc->type = TR_NPC_GUIDE;
    npc->who_am_i = slot;
    npc->width = width;
    npc->height = height;

    /* NPC.cs:65259 position.X = X - width / 2; position.Y = Y - height; */
    npc->pos_x = (float)cs_sub(cs_mul(spawn_x, 16), width / 2);
    npc->pos_y = (float)cs_sub(cs_mul(spawn_y, 16), height);

    /* NPC.cs:65262 timeLeft = (int)((double)activeTime * 1.25); activeTime = 750 */
    npc->time_left = (int32_t)((double)TR_NPC_ACTIVE_TIME * 1.25);

    /* NPC.cs:65263 wet = Collision.WetCollision(...) */
    memset(&ctx, 0, sizeof(ctx));
    ctx.world = sim->world;
    ctx.max_tiles_x = sim->identity.max_tiles_x;
    ctx.max_tiles_y = sim->identity.max_tiles_y;
    pos.x = npc->pos_x;
    pos.y = npc->pos_y;
    wet = tr_collision_wet_collision(&ctx, pos, width, height);
    if (wet < 0)
        return wet;
    npc->wet = wet ? 1u : 0u;

    npc->target = TR_NPC_DEFAULT_TARGET;

    /* WorldGen.cs:12188-12191:
     * Main.npc[num297].homeTileX = Main.spawnTileX;
     * Main.npc[num297].homeTileY = Main.spawnTileY;
     * Main.npc[num297].direction = 1;
     * Main.npc[num297].homeless = true; */
    npc->home_tile_x = spawn_x;
    npc->home_tile_y = spawn_y;
    npc->homeless = 1;

    return TR_WG_OK;
}
