#include "terraria/worldgen_pass_081_guide.h"

#include <stdint.h>
#include <string.h>

#include "terraria/collision_tile.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/npc_defaults.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_sim.h"

enum {
    TR_NPC_GUIDE = 22,
    TR_NPC_DEMOLITIONIST = 38,
    TR_NPC_STEAMPUNKER = 178,
    TR_NPC_PARTY_GIRL = 208,
    TR_NPC_PRINCESS = 663,
    TR_NPC_BUNNY = 656,
    TR_GUIDE_NAME_COUNT = 36,
    TR_STEAM_NAME_COUNT = 20,
    TR_PARTY_NAME_COUNT = 18,
    TR_PRINCESS_NAME_COUNT = 22,
    TR_BUNNY_WHITE_COUNT = 14,
    TR_DEMOLITIONIST_NAME_COUNT = 22,
    TR_NPC_ACTIVE_TIME = 750,
    TR_NPC_DEFAULT_TARGET = 255,
    SITE_P81_GUIDE_NAME_1 = 8100,
    SITE_P81_GUIDE_NAME_2 = 8101,
    SITE_P81_STEAM_1 = 8102,
    SITE_P81_STEAM_2 = 8103,
    SITE_P81_PRINCESS_1 = 8104,
    SITE_P81_PRINCESS_2 = 8105,
    SITE_P81_PARTY_1 = 8106,
    SITE_P81_PARTY_2 = 8107,
    SITE_P81_BUNNY_1 = 8108,
    SITE_P81_BUNNY_VAR = 8109,
    SITE_P81_BUNNY_2 = 8110,
    SITE_P81_GETGOOD_REMAP = 8111,
    SITE_P81_DEMO_NAME_1 = 8112,
    SITE_P81_DEMO_NAME_2 = 8113
};

static int32_t cs_add(int32_t a, int32_t b)
{
    return (int32_t)((uint32_t)a + (uint32_t)b);
}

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
    if (sim->identity.remix || sim->identity.dont_starve
        || sim->identity.not_the_bees
        || sim->identity.no_traps
        || sim->identity.zenith)
        return TR_WG_ERR_UNIMPLEMENTED;
    return TR_WG_OK;
}

/* NPC.cs:65284 GetAvailableNPCSlot(Type, startIndex) */
static int get_available_npc_slot(const tr_worldgen_sim_t *sim, int32_t *out_slot)
{
    int32_t i;

    /* SpawnFromLastEmptySlot is only types 222/245. Town NPCs search 0..200. */
    for (i = 0; i < 200; i++) {
        if (!sim->npcs[i].active) {
            *out_slot = i;
            return TR_WG_OK;
        }
    }
    return TR_WG_ERR_OVERFLOW;
}

/* WorldGen.cs:14155 Scan3By3. */
static int scan_3x3(const tr_worldgen_sim_t *sim, int32_t top_left_x,
                    int32_t top_left_y, int *is_empty, int *has_floor)
{
    int32_t i;
    int32_t num;
    int32_t k;
    int st;

    *is_empty = 1;
    *has_floor = 0;
    for (i = 0; i < 3; i = cs_add(i, 1)) {
        num = 0;
        while (num < 3) {
            st = tr_worldgen_solid_tile(sim, cs_add(top_left_x, i),
                                        cs_add(top_left_y, num), 0);
            if (st < 0)
                return st;
            if (!st) {
                num = cs_add(num, 1);
                continue;
            }
            *is_empty = 0;
            goto have_solid;
        }
    }
have_solid:
    for (k = 0; k < 3; k = cs_add(k, 1)) {
        st = tr_worldgen_solid_tile(sim, cs_add(top_left_x, k),
                                    cs_add(top_left_y, 3), 0);
        if (st < 0)
            return st;
        if (st) {
            *has_floor = 1;
            break;
        }
    }
    return TR_WG_OK;
}

/* WorldGen.cs:14134 GetAdjustedFloorPosition. */
static int get_adjusted_floor(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                              int32_t *out_x, int32_t *out_y)
{
    int32_t num = cs_sub(x, 1);
    int32_t num2 = cs_sub(y, 2);
    int is_empty = 0;
    int has_floor = 0;
    int rc;

    while (!is_empty && num2 > cs_sub(sim->spawn_tile_y, 10)) {
        rc = scan_3x3(sim, num, num2, &is_empty, &has_floor);
        if (rc != TR_WG_OK)
            return rc;
        if (!is_empty)
            num2 = cs_sub(num2, 1);
    }
    while (!has_floor && num2 < cs_add(sim->spawn_tile_y, 10)) {
        rc = scan_3x3(sim, num, num2, &is_empty, &has_floor);
        if (rc != TR_WG_OK)
            return rc;
        if (!has_floor)
            num2 = cs_add(num2, 1);
    }
    *out_x = cs_add(num, 1);
    *out_y = cs_add(num2, 2);
    return TR_WG_OK;
}

/* NPC.cs:65308 GiveTownUniqueDataToNPCsThatNeedIt + getNewNPCName. */
static int give_town_names(tr_worldgen_sim_t *sim, int32_t type,
                           uint32_t site_a, uint32_t site_b, int32_t name_n)
{
    static const int32_t bunny_n[6] = { 14, 10, 11, 12, 13, 13 };
    int32_t var;

    if (type == TR_NPC_BUNNY) {
        /* getNewNPCName -> BunnyNames_White, then VariantNPCProfile
         * RollVariation uses Main.rand, GetNameForVariant uses genRand. */
        (void)tr_rng_next_max(&sim->gen_rand, TR_BUNNY_WHITE_COUNT,
                              SITE_P81_BUNNY_1);
        var = tr_rng_next_max(&sim->main_rand, 6, SITE_P81_BUNNY_VAR);
        if (var < 0 || var > 5)
            return TR_WG_ERR_RANGE;
        (void)tr_rng_next_max(&sim->gen_rand, bunny_n[var], SITE_P81_BUNNY_2);
        return TR_WG_OK;
    }
    (void)tr_rng_next_max(&sim->gen_rand, name_n, site_a);
    (void)tr_rng_next_max(&sim->gen_rand, name_n, site_b);
    return TR_WG_OK;
}

/* NPC.cs:65240 NewNPC. Names match GiveTownUniqueData; GivenName overwrite
 * after NewNPC does not draw. Bound subset has no GivenName. */
static int celebrating_add(tr_worldgen_sim_t *sim, int32_t who)
{
    int32_t n;

    n = sim->celebrating_npcs.len;
    if (n < 0 || n >= TR_WG_CELEBRATING_NPCS_CAP)
        return TR_WG_ERR_OVERFLOW;
    sim->celebrating_npcs.items[n] = who;
    sim->celebrating_npcs.len = cs_add(n, 1);
    return TR_WG_OK;
}

static int spawn_town_npc(tr_worldgen_sim_t *sim, int32_t tile_x, int32_t tile_y,
                          int32_t type, uint32_t site_a, uint32_t site_b,
                          int32_t name_n, int celebrate)
{
    int rc;
    int32_t slot;
    int64_t w64;
    int64_t h64;
    int32_t width;
    int32_t height;
    tr_worldgen_npc_slot_t *npc;
    tr_collision_ctx_t ctx;
    tr_vec2_t pos;
    int wet;

    rc = get_available_npc_slot(sim, &slot);
    if (rc != TR_WG_OK)
        return rc;
    w64 = tr_npc_defaults_width(type);
    h64 = tr_npc_defaults_height(type);
    if (w64 < 0 || w64 > 2147483647LL || h64 < 0 || h64 > 2147483647LL)
        return TR_WG_ERR_RANGE;
    width = (int32_t)w64;
    height = (int32_t)h64;
    rc = give_town_names(sim, type, site_a, site_b, name_n);
    if (rc != TR_WG_OK)
        return rc;
    npc = &sim->npcs[slot];
    memset(npc, 0, sizeof(*npc));
    npc->active = 1;
    npc->type = type;
    npc->who_am_i = slot;
    npc->width = width;
    npc->height = height;
    npc->pos_x = (float)cs_sub(cs_mul(tile_x, 16), width / 2);
    npc->pos_y = (float)cs_sub(cs_mul(tile_y, 16), height);
    npc->time_left = (int32_t)((double)TR_NPC_ACTIVE_TIME * 1.25);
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
    npc->home_tile_x = tile_x;
    npc->home_tile_y = tile_y;
    npc->homeless = 1;
    if (celebrate)
        return celebrating_add(sim, slot);
    return TR_WG_OK;
}

/* WorldGen.cs:12088 AddGenerationPass("Guide", ...) */
int tr_worldgen_pass_081_guide(tr_worldgen_sim_t *sim)
{
    int rc;
    int32_t spawn_x;
    int32_t spawn_y;
    int32_t ax;
    int32_t ay;

    rc = require_pass(sim);
    if (rc != TR_WG_OK)
        return rc;
    rc = require_standard_secret_flags(sim);
    if (rc != TR_WG_OK)
        return rc;

    spawn_x = sim->spawn_tile_x;
    spawn_y = sim->spawn_tile_y;

    /* WorldGen.cs:12090-12153 GenuineParty extras. Remix/notTheBees stay
     * fail-closed above. GivenName overwrite after NewNPC does not draw. */
    if (sim->identity.tenth_anniversary) {
        /* WorldGen.cs 12091-12092. PartyDaysOnCooldown is not in the schema. */
        sim->genuine_party = true;
        rc = spawn_town_npc(sim, spawn_x, spawn_y, TR_NPC_GUIDE,
                            SITE_P81_GUIDE_NAME_1, SITE_P81_GUIDE_NAME_2,
                            TR_GUIDE_NAME_COUNT, 1);
        if (rc != TR_WG_OK)
            return rc;
        rc = get_adjusted_floor(sim, cs_add(spawn_x, 2), spawn_y, &ax, &ay);
        if (rc != TR_WG_OK)
            return rc;
        rc = spawn_town_npc(sim, ax, ay, TR_NPC_STEAMPUNKER, SITE_P81_STEAM_1,
                            SITE_P81_STEAM_2, TR_STEAM_NAME_COUNT, 1);
        if (rc != TR_WG_OK)
            return rc;
        rc = get_adjusted_floor(sim, cs_sub(spawn_x, 2), spawn_y, &ax, &ay);
        if (rc != TR_WG_OK)
            return rc;
        rc = spawn_town_npc(sim, ax, ay, TR_NPC_PRINCESS, SITE_P81_PRINCESS_1,
                            SITE_P81_PRINCESS_2, TR_PRINCESS_NAME_COUNT, 1);
        if (rc != TR_WG_OK)
            return rc;
        rc = get_adjusted_floor(sim, cs_add(spawn_x, 4), spawn_y, &ax, &ay);
        if (rc != TR_WG_OK)
            return rc;
        rc = spawn_town_npc(sim, ax, ay, TR_NPC_PARTY_GIRL, SITE_P81_PARTY_1,
                            SITE_P81_PARTY_2, TR_PARTY_NAME_COUNT, 1);
        if (rc != TR_WG_OK)
            return rc;
        rc = get_adjusted_floor(sim, cs_sub(spawn_x, 4), spawn_y, &ax, &ay);
        if (rc != TR_WG_OK)
            return rc;
        rc = spawn_town_npc(sim, ax, ay, TR_NPC_BUNNY, SITE_P81_BUNNY_1,
                            SITE_P81_BUNNY_2, TR_BUNNY_WHITE_COUNT, 0);
        if (rc != TR_WG_OK)
            return rc;
        return TR_WG_OK;
    }

    /* WorldGen.cs 12170-12177: drunk spawns Party Girl 208. */
    if (sim->identity.drunk)
        return spawn_town_npc(sim, spawn_x, spawn_y, TR_NPC_PARTY_GIRL,
                              SITE_P81_PARTY_1, SITE_P81_PARTY_2,
                              TR_PARTY_NAME_COUNT, 0);

    /* NPC.cs 65245: Main.getGoodWorld draws Main.rand.Next(3) even if Type
     * is not remapped. */
    if (sim->identity.for_the_worthy)
        (void)tr_rng_next_max(&sim->main_rand, 3, SITE_P81_GETGOOD_REMAP);

    /* WorldGen.cs 12178-12184: getGoodWorldGen spawns demolitionist (38).
     * WorldGen.cs:12187 otherwise NPC.NewNPC(..., 22). */
    if (sim->identity.for_the_worthy)
        return spawn_town_npc(sim, spawn_x, spawn_y, TR_NPC_DEMOLITIONIST,
                              SITE_P81_DEMO_NAME_1, SITE_P81_DEMO_NAME_2,
                              TR_DEMOLITIONIST_NAME_COUNT, 0);
    return spawn_town_npc(sim, spawn_x, spawn_y, TR_NPC_GUIDE,
                          SITE_P81_GUIDE_NAME_1, SITE_P81_GUIDE_NAME_2,
                          TR_GUIDE_NAME_COUNT, 0);
}
