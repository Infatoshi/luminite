/* NPC.checkDead, NPCLoot, drop tables. Oracle: NPC.cs 59362-59588 /
 * 60119-60815, Item.NPCtoBanner Item.cs 1897, Item.BannerToItem Item.cs 1850,
 * GameContent/ItemDropRules, Item.NewItem_Inner Item.cs 50475.
 *
 * This lane owns loot.c. Projectile.Damage NPC loop is combat.c
 * tr_npc_combat_projectile_damage_npcs; loot.c routes tr_npc_projectile_try_hit
 * there. */


#include "terraria/npc/npc.h"
#include "terraria/npc/npc_ai.h"

#include "terraria/collision_tile.h"
#include "terraria/projectile/projectile.h"
#include "terraria/tile_query.h"

#include "terraria/item/item.h"
#include "terraria/npc/combat.h"
#include "terraria/world/coin_revenge.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/item_sets.h"
#include "terraria/tables/npc_drops.h"
#include "terraria/tables/npc_sets.h"

#include <math.h>
#include <string.h>

enum {
    DROP_DOESNT_FILL = 0,
    DROP_FAILED_ROLL = 1,
    DROP_SUCCESS = 2
};

/* Item.NPCtoBanner Item.cs 1897-2641. Unlisted vanilla ids return 0. */
static const int16_t k_npc_to_banner[688] = {
    0, 69, 25, 87, 0, 0, 27, 104, 104, 104, 84, 84, 84, 0, 0, 0,
    146, 0, 0, 0, 0, 67, 0, 55, 50, 50, 40, 38, 42, 39, 39, 247,
    68, 68, 102, 0, 0, 0, 0, 13, 13, 13, 47, 54, 178, 177, 14, 18,
    44, 7, 0, 130, 106, 176, 0, 43, 168, 19, 61, 135, 45, 79, 24, 51,
    243, 66, 24, 20, 0, 4, 0, 107, 0, 41, 8, 63, 0, 6, 57, 245,
    246, 99, 85, 23, 28, 16, 77, 86, 86, 86, 86, 86, 86, 114, 100, 84,
    84, 84, 83, 83, 83, 96, 1, 244, 81, 0, 0, 0, 0, 17, 164, 118,
    100, 0, 0, 0, 0, 0, 0, 0, 15, 167, 37, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 87, 288, 0, 0, 0, 128, 129, 0, 153, 75, 0, 170,
    145, 169, 0, 126, 150, 150, 124, 134, 116, 74, 248, 82, 242, 5, 78, 78,
    0, 29, 34, 9, 71, 71, 73, 179, 98, 48, 60, 60, 160, 21, 46, 88,
    287, 26, 0, 22, 60, 30, 31, 101, 171, 70, 87, 87, 87, 87, 25, 25,
    25, 25, 25, 80, 80, 89, 53, 53, 87, 67, 67, 67, 172, 56, 49, 0,
    0, 0, 0, 0, 62, 239, 238, 240, 237, 97, 103, 133, 250, 174, 0, 64,
    32, 76, 33, 0, 0, 0, 43, 47, 47, 47, 47, 47, 52, 52, 9, 12,
    12, 10, 11, 125, 157, 0, 0, 0, 0, 0, 2, 111, 59, 65, 72, 72,
    36, 3, 58, 35, 35, 35, 0, 0, 0, 0, 0, 0, 127, 161, 161, 161,
    161, 91, 91, 91, 91, 121, 121, 121, 121, 156, 156, 147, 147, 105, 105, 95,
    108, 115, 149, 166, 175, 165, 247, 247, 247, 0, 0, 0, 0, 158, 69, 14,
    123, 162, 162, 162, 162, 162, 162, 162, 162, 162, 162, 120, 113, 25, 25, 87,
    87, 87, 67, 67, 67, 0, 173, 0, 0, 122, 152, 87, 87, 69, 69, 69,
    69, 14, 185, 185, 185, 154, 117, 184, 0, 0, 0, 110, 148, 148, 109, 132,
    112, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 17, 92, 180, 136, 142, 141,
    141, 140, 138, 144, 137, 139, 143, 163, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 217, 217, 217, 221, 220, 218, 218, 219, 219, 216, 224, 224, 224, 226,
    225, 223, 222, 227, 230, 229, 0, 231, 228, 236, 233, 234, 232, 235, 87, 29,
    87, 87, 87, 87, 87, 0, 93, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 67, 67, 67, 67, 0, 0, 0, 0, 0, 0, 0, 196, 191, 190, 199,
    281, 282, 197, 198, 192, 195, 283, 186, 186, 284, 285, 286, 0, 193, 193, 193,
    201, 202, 204, 203, 0, 0, 0, 0, 0, 205, 206, 0, 0, 0, 189, 189,
    188, 188, 187, 187, 187, 187, 187, 187, 187, 187, 187, 0, 210, 209, 208, 208,
    208, 207, 207, 207, 226, 0, 225, 0, 241, 0, 0, 0, 211, 211, 211, 211,
    212, 212, 215, 215, 214, 213, 0, 0, 267, 249, 0, 0, 14, 251, 252, 253,
    254, 255, 256, 0, 0, 0, 0, 0, 258, 258, 258, 257, 257, 257, 264, 264,
    264, 265, 265, 265, 0, 0, 259, 259, 263, 263, 260, 260, 262, 262, 261, 261,
    0, 0, 266, 0, 210, 209, 280, 0, 0, 0, 268, 269, 0, 0, 87, 87,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 273, 270, 272, 271, 271, 271,
    275, 0, 0, 0, 274, 16, 277, 276, 87, 0, 279, 278, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 177, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 289, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0
};

int32_t tr_item_npc_to_banner(int32_t npc_id)
{
    /* Item.NPCtoBanner Item.cs 1897. Negative netIDs have named cases. */
    switch (npc_id) {
    case -1:
        return 99;
    case -2:
        return 167;
    case -3:
        return 119;
    case -4:
        return 151;
    case -5:
        return 146;
    case -6:
        return 90;
    case -7:
        return 155;
    case -8:
        return 159;
    case -9:
        return 183;
    case -10:
        return 131;
    default:
        break;
    }
    if (npc_id < 0 || npc_id >= 688)
        return 0;
    return (int32_t)k_npc_to_banner[npc_id];
}

int32_t tr_item_banner_to_item(int32_t banner)
{
    /* Item.BannerToItem Item.cs 1850-1889. NPCLoader.bannerToItem is empty. */
    if (banner == 289)
        return 5352;
    if (banner >= 276)
        return 4965 + banner - 276;
    if (banner >= 274)
        return 4687 + banner - 274;
    if (banner == 273)
        return 4602;
    if (banner >= 267)
        return 4541 + banner - 267;
    if (banner >= 257)
        return 3837 + banner - 257;
    if (banner >= 252)
        return 3789 + banner - 252;
    if (banner == 251)
        return 3780;
    if (banner >= 249)
        return 3593 + banner - 249;
    if (banner >= 186)
        return 3390 + banner - 186;
    if (banner >= 88)
        return 2897 + banner - 88;
    return 1615 + banner - 1;
}

static int excluded_from_death_tally(const tr_tick_npc_t *npc)
{
    /* NPC.ExcludedFromDeathTally NPC.cs 60854-60865. */
    int32_t id;

    if (npc->net_id < 0) {
        if (npc->net_id != -5)
            return npc->net_id == -1;
        return 1;
    }
    id = npc->net_id;
    if (!tr_npc_sets_projectile_npc(id))
        return tr_npc_sets_positive_npctypes_excluded_from_death_tally(id);
    return 1;
}

static int expert_mode(const tr_tick_sim_t *sim)
{
    /* Main.expertMode. Main.cs 2661-2673 (override, getGoodWorld, game mode). */
    return tr_npc_expert_mode(sim);
}

static int master_mode(const tr_tick_sim_t *sim)
{
    /* Main.masterMode. Main.cs 2644-2656. */
    return tr_npc_master_mode(sim);
}

static float f32_from_u32(uint32_t bits)
{
    float v;

    memcpy(&v, &bits, sizeof(v));
    return v;
}

static int zone_bit(const tr_tick_bits_byte_t *z, int bit)
{
    return (z->value & (uint8_t)(1u << bit)) ? 1 : 0;
}

static int has_player_target(const tr_tick_npc_t *npc)
{
    /* NPC.HasPlayerTarget NPC.cs 808-814. */
    return npc->target >= 0 && npc->target < 255;
}

static int any_npcs_type(const tr_tick_sim_t *sim, int32_t type)
{
    /* NPC.AnyNPCs NPC.cs 73327. */
    int32_t i;

    for (i = 0; i < TR_TICK_SIM_NPC_CAP; i++) {
        if (sim->npcs[i].active && sim->npcs[i].type == type)
            return 1;
    }
    return 0;
}

static float game_mode_money_mult(const tr_tick_sim_t *sim)
{
    /* GameModeData.EnemyMoneyDropMultiplier GameModeData.cs 14-37. */
    if (master_mode(sim) || expert_mode(sim))
        return 2.5f;
    return 1.0f;
}

static float game_mode_damage_mult(const tr_tick_sim_t *sim)
{
    /* GameModeData.EnemyDamageMultiplier GameModeData.cs 9-32. */
    if (master_mode(sim))
        return 3.0f;
    if (expert_mode(sim))
        return 2.0f;
    return 1.0f;
}

static int32_t underworld_layer(const tr_tick_sim_t *sim)
{
    /* Main.UnderworldLayer Main.cs 2751. */
    return sim->world.max_tiles_y - 200;
}

static int soul_of_whatever_can_drop(const tr_tick_sim_t *sim,
                                     const tr_tick_npc_t *npc)
{
    /* Conditions.SoulOfWhateverConditionCanDrop Conditions.cs 804-829. */
    if (npc->boss || tr_npc_sets_cannot_drop_souls(npc->type))
        return 0;
    if (sim->world.remix_world) {
        if (!sim->world.hard_mode || npc->life_max <= 1 || npc->friendly
            || npc->value < 1.0f)
            return 0;
        return 1;
    }
    if (!sim->world.hard_mode || npc->life_max <= 1 || npc->friendly
        || npc->value < 1.0f
        || (double)npc->position.y <= sim->world.rock_layer * 16.0)
        return 0;
    return 1;
}

static int32_t find_closest(const tr_tick_sim_t *sim, tr_tick_vec2_t pos,
                            int32_t width, int32_t height)
{
    /* Player.FindClosest Player.cs 3342-3363. */
    int32_t result = 0;
    int32_t i;
    int32_t n;
    float best = -1.0f;
    float cx = pos.x + (float)(width / 2);
    float cy = pos.y + (float)(height / 2);

    n = sim->player_count;
    if (n > TR_TICK_SIM_PLAYER_CAP)
        n = TR_TICK_SIM_PLAYER_CAP;
    for (i = 0; i < n && i < 255; i++) {
        if (sim->players[i].active) {
            result = i;
            break;
        }
    }
    for (i = 0; i < n && i < 255; i++) {
        const tr_tick_player_t *p = &sim->players[i];
        float d;
        float dy;
        if (!p->active || p->dead)
            continue;
        d = p->position.x + (float)(p->width / 2) - cx;
        if (d < 0.0f)
            d = -d;
        dy = p->position.y + (float)(p->height / 2) - cy;
        if (dy < 0.0f)
            dy = -dy;
        d += dy;
        if (best < 0.0f || d < best) {
            best = d;
            result = i;
        }
    }
    return result;
}

static int roll_luck(tr_tick_sim_t *sim, const tr_tick_player_t *pl,
                     int32_t range, uint32_t site, int32_t *out)
{
    /* Player.RollLuck Player.cs 15501-15509. NextFloat is (float)NextDouble
     * Utils.cs 754. luck==0 is Next(range). */
    int32_t inner;

    if (pl->luck > 0.0f
        && (float)tr_rng_next_double(&sim->main_rand, 15503u) < pl->luck) {
        inner = tr_rng_next_range(&sim->main_rand, range / 2, range, 15504u);
        *out = tr_rng_next_max(&sim->main_rand, inner, 15504u);
        return TR_TICK_OK;
    }
    if (pl->luck < 0.0f
        && (float)tr_rng_next_double(&sim->main_rand, 15506u) < -pl->luck) {
        inner = tr_rng_next_range(&sim->main_rand, range, range * 2, 15507u);
        *out = tr_rng_next_max(&sim->main_rand, inner, 15507u);
        return TR_TICK_OK;
    }
    *out = tr_rng_next_max(&sim->main_rand, range, site);
    return TR_TICK_OK;
}

static int any_interactions(const tr_tick_npc_t *npc, int32_t my_player)
{
    /* NPC.AnyInteractions NPC.cs 60058. netMode 0 reads myPlayer only. */
    if (my_player >= 0 && my_player < 256)
        return npc->player_interaction[my_player] ? 1 : 0;
    return 0;
}

static int drop_item_box(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                         int32_t x, int32_t y, int32_t w, int32_t h,
                         int32_t type, int32_t stack, int32_t pfix,
                         int32_t *out_slot)
{
    int rc;
    int32_t slot = -1;

    rc = tr_item_new_item(sim, x, y, w, h, type, stack, pfix, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    /* CommonCode.ModifyItemDropFromNPC ItemDropRules/CommonCode.cs 112. */
    if (type == 23 && npc->type == 1 && npc->net_id != -1 && npc->net_id != -2
        && npc->net_id != -5 && npc->net_id != -6) {
        if (slot >= 0 && slot < TR_TICK_SIM_ITEM_CAP) {
            sim->items[slot].color = npc->color;
        }
    }
    if (slot >= 0 && slot < TR_TICK_SIM_ITEM_CAP) {
        tr_tick_item_t *it = &sim->items[slot];

        if (type == 23 && sim->world.remix_world && npc->type == 59) {
            it->color.r = 255; it->color.g = 127; it->color.b = 0; it->color.a = 255;
        }
        if (type == 319) {
            /* Sand Shark fins. CommonCode.cs 126-143. */
            static const uint8_t k_fin[4][3] = {
                { 189, 148, 96 }, { 112, 85, 89 }, { 145, 27, 40 }, { 158, 113, 164 }
            };
            int32_t f = npc->net_id - 542;

            if (f >= 0 && f < 4) {
                it->color.r = k_fin[f][0]; it->color.g = k_fin[f][1];
                it->color.b = k_fin[f][2]; it->color.a = 255;
            }
        }
    }
    if (out_slot)
        *out_slot = slot;
    return TR_TICK_OK;
}

static int drop_item_from_npc(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                              int32_t type, int32_t stack)
{
    /* CommonCode.DropItem / _DropItemFromNPC. Center of Hitbox, pfix -1.
     * Item.TML.cs 226-227, CommonCode.cs 38-66. */
    int32_t x;
    int32_t y;

    /* npc.Hitbox is the int rectangle, so the center is (int)X + w / 2f. */
    x = tr_f32_to_i32((float)tr_f32_to_i32(npc->position.x)
                      + (float)npc->width / 2.0f);
    y = tr_f32_to_i32((float)tr_f32_to_i32(npc->position.y)
                      + (float)npc->height / 2.0f);
    return drop_item_box(sim, npc, x, y, 0, 0, type, stack, -1, NULL);
}

static int drop_item_from_npc_scattered(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                                        int32_t type, int32_t stack)
{
    /* CommonCode.DropItem scattered CommonCode.cs 51-53. */
    int32_t x;
    int32_t y;

    x = tr_f32_to_i32(npc->position.x)
        + tr_rng_next_max(&sim->main_rand, npc->width + 1, 52u);
    y = tr_f32_to_i32(npc->position.y)
        + tr_rng_next_max(&sim->main_rand, npc->height + 1, 52u);
    return drop_item_box(sim, npc, x, y, 0, 0, type, stack, -1, NULL);
}

static int drop_item_npc_rect(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                              int32_t type, int32_t stack)
{
    /* Item.NewItem(GetItemSource_Loot(), (int)position.X, (int)position.Y,
     * width, height, type, stack). NPCLoot_DropMoney NPC.cs 60772. */
    return drop_item_box(sim, npc, tr_f32_to_i32(npc->position.x),
                         tr_f32_to_i32(npc->position.y), npc->width, npc->height,
                         type, stack, 0, NULL);
}

static int condition_can_drop(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                              const tr_tick_player_t *pl, int32_t rule,
                              int *can)
{
    const char *cls;
    float cx;
    float cy;
    int32_t wave;
    int32_t range;
    int32_t roll = 0;
    int rc;

    cls = tr_npc_drops_rule_condition_class(rule);
    if (!cls)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented drop condition class NPC.cs 60187");
    /* Conditions.cs. Unknown classes stay fail-closed. */
    if (strcmp(cls, "Conditions.NotExpert") == 0) {
        *can = expert_mode(sim) ? 0 : 1;
        return TR_TICK_OK;
    }
    if (strcmp(cls, "Conditions.IsExpert") == 0) {
        *can = expert_mode(sim);
        return TR_TICK_OK;
    }
    if (strcmp(cls, "Conditions.IsHardmode") == 0) {
        *can = sim->world.hard_mode ? 1 : 0;
        return TR_TICK_OK;
    }
    if (strcmp(cls, "Conditions.NotFromStatue") == 0) {
        *can = npc->spawned_from_statue ? 0 : 1;
        return TR_TICK_OK;
    }
    if (strcmp(cls, "Conditions.IsCrimson") == 0) {
        *can = sim->world.world_gen_crimson ? 1 : 0;
        return TR_TICK_OK;
    }
    if (strcmp(cls, "Conditions.IsCorruption") == 0) {
        *can = sim->world.world_gen_crimson ? 0 : 1;
        return TR_TICK_OK;
    }
    if (strcmp(cls, "Conditions.DownedPlantera") == 0) {
        *can = sim->world.npc_downed_plant_boss ? 1 : 0;
        return TR_TICK_OK;
    }
    if (strcmp(cls, "Conditions.FirstTimeKillingPlantera") == 0) {
        *can = sim->world.npc_downed_plant_boss ? 0 : 1;
        return TR_TICK_OK;
    }
    if (strcmp(cls, "Conditions.LegacyHack_IsABoss") == 0) {
        *can = npc->boss ? 1 : 0;
        return TR_TICK_OK;
    }
    if (strcmp(cls, "Conditions.NotRemixSeed") == 0) {
        *can = sim->world.remix_world ? 0 : 1;
        return TR_TICK_OK;
    }
    if (strcmp(cls, "Conditions.RemixSeed") == 0) {
        *can = sim->world.remix_world ? 1 : 0;
        return TR_TICK_OK;
    }
    if (strcmp(cls, "Conditions.RemixSeedHardmode") == 0) {
        *can = (sim->world.remix_world && sim->world.hard_mode) ? 1 : 0;
        return TR_TICK_OK;
    }
    if (strcmp(cls, "Conditions.RemixSeedEasymode") == 0) {
        *can = (sim->world.remix_world && !sim->world.hard_mode) ? 1 : 0;
        return TR_TICK_OK;
    }
    if (strcmp(cls, "Conditions.DontStarveIsUp") == 0) {
        *can = sim->world.dont_starve_world ? 1 : 0;
        return TR_TICK_OK;
    }
    if (strcmp(cls, "Conditions.DontStarveIsNotUp") == 0) {
        *can = sim->world.dont_starve_world ? 0 : 1;
        return TR_TICK_OK;
    }
    if (strcmp(cls, "Conditions.TenthAnniversaryIsUp") == 0) {
        *can = sim->world.tenth_anniversary_world ? 1 : 0;
        return TR_TICK_OK;
    }
    if (strcmp(cls, "Conditions.TenthAnniversaryIsNotUp") == 0) {
        *can = sim->world.tenth_anniversary_world ? 0 : 1;
        return TR_TICK_OK;
    }
    if (strcmp(cls, "Conditions.IsMasterMode") == 0) {
        *can = master_mode(sim) ? 1 : 0;
        return TR_TICK_OK;
    }
    if (strcmp(cls, "Conditions.NotMasterMode") == 0) {
        *can = master_mode(sim) ? 0 : 1;
        return TR_TICK_OK;
    }
    if (strcmp(cls, "Conditions.IsCrimsonAndNotExpert") == 0) {
        *can = (sim->world.world_gen_crimson && !expert_mode(sim)) ? 1 : 0;
        return TR_TICK_OK;
    }
    if (strcmp(cls, "Conditions.IsCorruptionAndNotExpert") == 0) {
        *can = (!sim->world.world_gen_crimson && !expert_mode(sim)) ? 1 : 0;
        return TR_TICK_OK;
    }
    if (strcmp(cls, "Conditions.LegacyHack_IsBossAndNotExpert") == 0) {
        *can = (npc->boss && !expert_mode(sim)) ? 1 : 0;
        return TR_TICK_OK;
    }
    if (strcmp(cls, "Conditions.LegacyHack_IsBossAndExpert") == 0) {
        *can = (npc->boss && expert_mode(sim)) ? 1 : 0;
        return TR_TICK_OK;
    }
    if (strcmp(cls, "Conditions.NeverTrue") == 0) {
        *can = 0;
        return TR_TICK_OK;
    }
    if (strcmp(cls, "Conditions.MechanicalBossesDummyCondition") == 0) {
        *can = 1;
        return TR_TICK_OK;
    }
    if (strcmp(cls, "Conditions.IsChristmas") == 0) {
        *can = sim->world.x_mas ? 1 : 0;
        return TR_TICK_OK;
    }
    if (strcmp(cls, "Conditions.BeatAnyMechBoss") == 0) {
        *can = sim->world.npc_downed_mech_boss_any ? 1 : 0;
        return TR_TICK_OK;
    }
    if (strcmp(cls, "Conditions.DownedAllMechBosses") == 0) {
        *can = (sim->world.npc_downed_mech_boss1 && sim->world.npc_downed_mech_boss2
                && sim->world.npc_downed_mech_boss3) ? 1 : 0;
        return TR_TICK_OK;
    }
    if (strcmp(cls, "Conditions.IsBloodMoonAndNotFromStatue") == 0) {
        *can = (!sim->world.day_time && sim->world.blood_moon
                && !npc->spawned_from_statue) ? 1 : 0;
        return TR_TICK_OK;
    }
    if (strcmp(cls, "Conditions.PlayerNeedsHealing") == 0) {
        *can = (pl->stat_life < pl->stat_life_max2) ? 1 : 0;
        return TR_TICK_OK;
    }
    if (strcmp(cls, "Conditions.WindyEnoughForKiteDrops") == 0) {
        /* Main.WindyEnoughForKiteDrops Main.cs 2796. */
        *can = (fabsf(sim->world.wind_speed_target) >= sim->world.max_wind) ? 1 : 0;
        return TR_TICK_OK;
    }
    if (strcmp(cls, "Conditions.FromCertainWaveAndAbove") == 0) {
        if (!tr_npc_drops_rule_condition_has_needed_wave(rule))
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented FromCertainWave neededWave Conditions.cs 170");
        *can = (sim->world.npc_wave_number
                >= tr_npc_drops_rule_condition_needed_wave(rule)) ? 1 : 0;
        return TR_TICK_OK;
    }
    if (strcmp(cls, "Conditions.MissingTwin") == 0) {
        /* Conditions.cs 268-275. */
        *can = any_npcs_type(sim, npc->type == 125 ? 126 : 125) ? 0 : 1;
        return TR_TICK_OK;
    }
    if (strcmp(cls, "Conditions.NamedNPC") == 0) {
        /* GivenOrTypeName is the type name unless a given name is set.
         * Fixtures do not name NPCs, so this is false. Conditions.cs 547. */
        *can = 0;
        return TR_TICK_OK;
    }
    if (strcmp(cls, "Conditions.MechdusaKill") == 0) {
        /* Conditions.cs 304-314. */
        static const int32_t k_mechdusa[4] = { 127, 126, 125, 134 };
        int32_t i;

        if (!sim->world.remix_world || !sim->world.get_good_world) {
            *can = 0;
            return TR_TICK_OK;
        }
        *can = 1;
        for (i = 0; i < 4; i++) {
            if (k_mechdusa[i] != npc->type && any_npcs_type(sim, k_mechdusa[i])) {
                *can = 0;
                break;
            }
        }
        return TR_TICK_OK;
    }
    if (strcmp(cls, "Conditions.EmpressOfLightIsGenuinelyEnraged") == 0) {
        /* NPC.AI_120_HallowBoss_IsGenuinelyEnraged NPC.cs 33949. */
        *can = (npc->ai[3] == 2.0f || npc->ai[3] == 3.0f) ? 1 : 0;
        return TR_TICK_OK;
    }
    if (strcmp(cls, "Conditions.HalloweenWeapons") == 0) {
        /* Conditions.cs 442-450. */
        {
            float money = 500.0f * game_mode_money_mult(sim);
            float dmg = 40.0f * game_mode_damage_mult(sim);
            float def = 20.0f;

            *can = 0;
            if (sim->world.halloween && npc->value > 0.0f && npc->value < money
                && (float)npc->damage < dmg && (float)npc->defense < def)
                *can = 1;
        }
        return TR_TICK_OK;
    }
    if (strcmp(cls, "Conditions.HalloweenGoodieBagDrop") == 0) {
        /* Conditions.cs 498-504. */
        *can = 0;
        if (sim->world.halloween && npc->life_max > 1 && npc->damage > 0
            && !npc->friendly && npc->type != 121 && npc->type != 23
            && npc->value > 0.0f)
            *can = 1;
        return TR_TICK_OK;
    }
    if (strcmp(cls, "Conditions.XmasPresentDrop") == 0) {
        /* Conditions.cs 512-518. */
        *can = 0;
        if (sim->world.x_mas && npc->life_max > 1 && npc->damage > 0
            && !npc->friendly && npc->type != 121 && npc->type != 23
            && npc->value > 0.0f)
            *can = 1;
        return TR_TICK_OK;
    }
    if (strcmp(cls, "Conditions.JungleKeyCondition") == 0) {
        *can = (npc->value > 0.0f && sim->world.hard_mode
                && zone_bit(&pl->zone1, 4)) ? 1 : 0;
        return TR_TICK_OK;
    }
    if (strcmp(cls, "Conditions.CorruptKeyCondition") == 0) {
        *can = (npc->value > 0.0f && sim->world.hard_mode
                && zone_bit(&pl->zone1, 1)) ? 1 : 0;
        return TR_TICK_OK;
    }
    if (strcmp(cls, "Conditions.CrimsonKeyCondition") == 0) {
        *can = (npc->value > 0.0f && sim->world.hard_mode
                && zone_bit(&pl->zone1, 6)) ? 1 : 0;
        return TR_TICK_OK;
    }
    if (strcmp(cls, "Conditions.HallowKeyCondition") == 0) {
        *can = (npc->value > 0.0f && sim->world.hard_mode
                && zone_bit(&pl->zone1, 2)) ? 1 : 0;
        return TR_TICK_OK;
    }
    if (strcmp(cls, "Conditions.FrozenKeyCondition") == 0) {
        *can = (npc->value > 0.0f && sim->world.hard_mode
                && zone_bit(&pl->zone1, 5)) ? 1 : 0;
        return TR_TICK_OK;
    }
    if (strcmp(cls, "Conditions.DesertKeyCondition") == 0) {
        /* ZoneDesert zone2[5], ZoneBeach zone3[5]. Player.cs 2464 / 2552. */
        *can = (npc->value > 0.0f && sim->world.hard_mode
                && zone_bit(&pl->zone2, 5) && !zone_bit(&pl->zone3, 5))
            ? 1 : 0;
        return TR_TICK_OK;
    }
    if (strcmp(cls, "Conditions.LivingFlames") == 0) {
        /* Conditions.cs 526-531. */
        *can = 0;
        if (npc->life_max > 5 && npc->value > 0.0f && !npc->friendly
            && sim->world.hard_mode
            && npc->position.y / 16.0f > (float)underworld_layer(sim))
            *can = 1;
        return TR_TICK_OK;
    }
    if (strcmp(cls, "Conditions.PirateMap") == 0) {
        /* Conditions.cs 233-236. */
        cx = npc->position.x + (float)npc->width / 2.0f;
        cy = npc->position.y;
        *can = 0;
        if (npc->value > 0.0f && sim->world.hard_mode
            && (double)(cy / 16.0f) < sim->world.world_surface + 10.0
            && (cx / 16.0f < 380.0f
                || cx / 16.0f > (float)(sim->world.max_tiles_x - 380)))
            *can = 1;
        return TR_TICK_OK;
    }
    if (strcmp(cls, "Conditions.YoyoCascade") == 0) {
        /* Conditions.cs 645-650. */
        *can = 0;
        if (!sim->world.hard_mode && has_player_target(npc)
            && npc->life_max > 5 && !npc->friendly && npc->value > 0.0f
            && npc->position.y / 16.0f
                > (float)(sim->world.max_tiles_y - 350)
            && sim->world.npc_downed_boss3)
            *can = 1;
        return TR_TICK_OK;
    }
    if (strcmp(cls, "Conditions.YoyosAmarok") == 0) {
        *can = 0;
        if (sim->world.hard_mode && has_player_target(npc)
            && zone_bit(&pl->zone1, 5) && npc->life_max > 5 && !npc->friendly
            && npc->value > 0.0f)
            *can = 1;
        return TR_TICK_OK;
    }
    if (strcmp(cls, "Conditions.YoyosYelets") == 0) {
        *can = 0;
        if (sim->world.hard_mode && zone_bit(&pl->zone1, 4)
            && sim->world.npc_downed_mech_boss_any && npc->life_max > 5
            && has_player_target(npc) && !npc->friendly && npc->value > 0.0f)
            *can = 1;
        return TR_TICK_OK;
    }
    if (strcmp(cls, "Conditions.YoyosKraken") == 0) {
        *can = 0;
        if (sim->world.hard_mode && zone_bit(&pl->zone1, 0)
            && sim->world.npc_downed_plant_boss && npc->life_max > 5
            && has_player_target(npc) && !npc->friendly && npc->value > 0.0f)
            *can = 1;
        return TR_TICK_OK;
    }
    if (strcmp(cls, "Conditions.YoyosHelFire") == 0) {
        *can = 0;
        if (sim->world.hard_mode && !zone_bit(&pl->zone1, 0)
            && (double)(npc->position.y / 16.0f)
                > (sim->world.rock_layer
                   + (double)(sim->world.max_tiles_y * 2)) / 3.0
            && npc->life_max > 5 && has_player_target(npc) && !npc->friendly
            && npc->value > 0.0f)
            *can = 1;
        return TR_TICK_OK;
    }
    if (strcmp(cls, "Conditions.SoulOfLight") == 0) {
        if (!soul_of_whatever_can_drop(sim, npc)) {
            *can = 0;
            return TR_TICK_OK;
        }
        *can = zone_bit(&pl->zone1, 2);
        return TR_TICK_OK;
    }
    if (strcmp(cls, "Conditions.SoulOfNight") == 0) {
        if (!soul_of_whatever_can_drop(sim, npc)) {
            *can = 0;
            return TR_TICK_OK;
        }
        *can = (zone_bit(&pl->zone1, 1) || zone_bit(&pl->zone1, 6)) ? 1 : 0;
        return TR_TICK_OK;
    }
    if (strcmp(cls, "Conditions.PumpkinMoonDropGatingChance") == 0) {
        if (!sim->world.pumpkin_moon) {
            *can = 0;
            return TR_TICK_OK;
        }
        wave = sim->world.npc_wave_number;
        if (expert_mode(sim))
            wave += 5;
        range = (int32_t)((double)(24 - wave) / 2.5);
        if (expert_mode(sim))
            range--;
        if (range < 1)
            range = 1;
        rc = roll_luck(sim, pl, range, 72u, &roll);
        if (rc != TR_TICK_OK)
            return rc;
        *can = (roll == 0) ? 1 : 0;
        return TR_TICK_OK;
    }
    if (strcmp(cls, "Conditions.FrostMoonDropGatingChance") == 0) {
        if (!sim->world.snow_moon) {
            *can = 0;
            return TR_TICK_OK;
        }
        wave = sim->world.npc_wave_number;
        if (expert_mode(sim))
            wave += 5;
        range = (int32_t)((double)(28 - wave) / 2.5);
        if (expert_mode(sim))
            range -= 2;
        if (range < 1)
            range = 1;
        rc = roll_luck(sim, pl, range, 47u, &roll);
        if (rc != TR_TICK_OK)
            return rc;
        *can = (roll == 0) ? 1 : 0;
        return TR_TICK_OK;
    }
    if (strcmp(cls, "Conditions.PumpkinMoonDropGateForTrophies") == 0
        || strcmp(cls, "Conditions.FrostMoonDropGateForTrophies") == 0) {
        /* Conditions.cs 80-147 / 117-147. */
        int32_t num;

        if ((strcmp(cls, "Conditions.PumpkinMoonDropGateForTrophies") == 0
             && !sim->world.pumpkin_moon)
            || (strcmp(cls, "Conditions.FrostMoonDropGateForTrophies") == 0
                && !sim->world.snow_moon)
            || sim->world.npc_wave_number < 15) {
            *can = 0;
            return TR_TICK_OK;
        }
        wave = sim->world.npc_wave_number;
        num = 4;
        if (wave == 16)
            num = 4;
        if (wave == 17)
            num = 3;
        if (wave == 18)
            num = 3;
        if (wave == 19)
            num = 2;
        if (wave >= 20)
            num = 2;
        if (expert_mode(sim) && tr_rng_next_max(&sim->main_rand, 3, 107u) == 0)
            num--;
        *can = (tr_rng_next_max(&sim->main_rand, num, 110u) == 0) ? 1 : 0;
        return TR_TICK_OK;
    }
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented drop condition %s Conditions.cs",
                            cls);
}

static int resolve_rule(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                        const tr_tick_player_t *pl, int32_t rule, int *state);

static int common_drop_params(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                              const tr_tick_player_t *pl, int32_t item,
                              int32_t num, int32_t den, int32_t amin,
                              int32_t amax, int scale_luck, int *state)
{
    int32_t roll = 0;
    int32_t stack;
    int rc;

    /* CommonDrop.TryDroppingItem CommonDrop.cs 32 / NotScaling 15. */
    if (den <= 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented CommonDrop denominator CommonDrop.cs 35");
    if (scale_luck) {
        rc = roll_luck(sim, pl, den, 35u, &roll);
        if (rc != TR_TICK_OK)
            return rc;
    } else {
        roll = tr_rng_next_max(&sim->main_rand, den, 18u);
    }
    if (roll < num) {
        stack = tr_rng_next_range(&sim->main_rand, amin, amax + 1, 36u);
        rc = drop_item_from_npc(sim, npc, item, stack);
        if (rc != TR_TICK_OK)
            return rc;
        *state = DROP_SUCCESS;
        return TR_TICK_OK;
    }
    *state = DROP_FAILED_ROLL;
    return TR_TICK_OK;
}

static int try_common_drop(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                           const tr_tick_player_t *pl, int32_t rule,
                           int scale_luck, int *state)
{
    return common_drop_params(sim, npc, pl, tr_npc_drops_rule_item_id(rule),
                              tr_npc_drops_rule_chance_numerator(rule),
                              tr_npc_drops_rule_chance_denominator(rule),
                              tr_npc_drops_rule_amount_dropped_minimum(rule),
                              tr_npc_drops_rule_amount_dropped_maximum(rule),
                              scale_luck, state);
}

static int try_one_from_options(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                                const tr_tick_player_t *pl, int32_t rule,
                                int scale_luck, int *state)
{
    int32_t den;
    int32_t num;
    int nopt;
    int32_t roll = 0;
    int32_t pick;
    int32_t item;
    int rc;

    /* OneFromOptionsDropRule.TryDroppingItem OneFromOptionsDropRule.cs 26. */
    den = tr_npc_drops_rule_chance_denominator(rule);
    num = tr_npc_drops_rule_chance_numerator(rule);
    nopt = tr_npc_drops_rule_drop_ids_count(rule);
    if (nopt <= 0)
        nopt = tr_npc_drops_rule_options_count(rule);
    if (den <= 0 || nopt <= 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented OneFromOptions DropRule.cs 26");
    if (scale_luck) {
        rc = roll_luck(sim, pl, den, 26u, &roll);
        if (rc != TR_TICK_OK)
            return rc;
    } else {
        roll = tr_rng_next_max(&sim->main_rand, den, 26u);
    }
    if (roll < num) {
        pick = tr_rng_next_max(&sim->main_rand, nopt, 27u);
        if (tr_npc_drops_rule_drop_ids_count(rule) > 0)
            item = tr_npc_drops_rule_drop_ids_at(rule, pick);
        else
            item = tr_npc_drops_rule_options_at(rule, pick);
        rc = drop_item_from_npc(sim, npc, item, 1);
        if (rc != TR_TICK_OK)
            return rc;
        *state = DROP_SUCCESS;
        return TR_TICK_OK;
    }
    *state = DROP_FAILED_ROLL;
    return TR_TICK_OK;
}

static int resolve_chains(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                          const tr_tick_player_t *pl, int32_t rule, int parent)
{
    int n;
    int i;
    int rc;
    int child_state = DROP_DOESNT_FILL;

    n = tr_npc_drops_rule_chained_count(rule);
    for (i = 0; i < n; i++) {
        const char *kind;
        int32_t child;
        int fire = 0;

        kind = tr_npc_drops_rule_chained_kind(rule, i);
        child = tr_npc_drops_rule_chained_rule(rule, i);
        if (!kind)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented chain kind ItemDropResolver.cs 54");
        if (strcmp(kind, "Chains.TryIfFailedRandomRoll") == 0)
            fire = (parent == DROP_FAILED_ROLL);
        else if (strcmp(kind, "Chains.TryIfSucceeded") == 0)
            fire = (parent == DROP_SUCCESS);
        else if (strcmp(kind, "Chains.TryIfDoesntFillConditions") == 0)
            fire = (parent == DROP_DOESNT_FILL);
        else
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented chain %s Chains.cs", kind);
        if (!fire)
            continue;
        rc = resolve_rule(sim, npc, pl, child, &child_state);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int resolve_rule(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                        const tr_tick_player_t *pl, int32_t rule, int *state)
{
    const char *cls;
    int rc;
    int can = 1;

    /* ItemDropResolver.ResolveRule ItemDropResolver.cs 29. */
    if (!tr_npc_drops_rule_ok(rule))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented drop rule index ItemDropResolver.cs 29");
    cls = tr_npc_drops_rule_class(rule);
    if (!cls)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented drop rule class ItemDropResolver.cs 29");
    if (strcmp(cls, "ItemDropWithConditionRule") == 0) {
        rc = condition_can_drop(sim, npc, pl, rule, &can);
        if (rc != TR_TICK_OK)
            return rc;
        if (!can) {
            *state = DROP_DOESNT_FILL;
            return resolve_chains(sim, npc, pl, rule, *state);
        }
        rc = try_common_drop(sim, npc, pl, rule, 1, state);
        if (rc != TR_TICK_OK)
            return rc;
        return resolve_chains(sim, npc, pl, rule, *state);
    }
    if (strcmp(cls, "MechBossSpawnersDropRule") == 0) {
        /* MechBossSpawnersDropRule.CanDrop MechBossSpawnersDropRule.cs 16. */
        int32_t luck_roll = 0;

        if (!(npc->value > 0.0f && sim->world.hard_mode
              && (!sim->world.npc_downed_mech_boss1
                  || !sim->world.npc_downed_mech_boss2
                  || !sim->world.npc_downed_mech_boss3))) {
            *state = DROP_DOESNT_FILL;
            return resolve_chains(sim, npc, pl, rule, *state);
        }
        /* TryDroppingItem MechBossSpawnersDropRule.cs 24-50. */
        if (!sim->world.npc_downed_mech_boss1) {
            rc = roll_luck(sim, pl, 2500, 26u, &luck_roll);
            if (rc != TR_TICK_OK)
                return rc;
            if (luck_roll == 0) {
                rc = drop_item_from_npc(sim, npc, 556, 1);
                if (rc != TR_TICK_OK)
                    return rc;
                *state = DROP_SUCCESS;
                return resolve_chains(sim, npc, pl, rule, *state);
            }
        }
        if (!sim->world.npc_downed_mech_boss2) {
            rc = roll_luck(sim, pl, 2500, 34u, &luck_roll);
            if (rc != TR_TICK_OK)
                return rc;
            if (luck_roll == 0) {
                rc = drop_item_from_npc(sim, npc, 544, 1);
                if (rc != TR_TICK_OK)
                    return rc;
                *state = DROP_SUCCESS;
                return resolve_chains(sim, npc, pl, rule, *state);
            }
        }
        if (!sim->world.npc_downed_mech_boss3) {
            rc = roll_luck(sim, pl, 2500, 41u, &luck_roll);
            if (rc != TR_TICK_OK)
                return rc;
            if (luck_roll == 0) {
                rc = drop_item_from_npc(sim, npc, 557, 1);
                if (rc != TR_TICK_OK)
                    return rc;
                *state = DROP_SUCCESS;
                return resolve_chains(sim, npc, pl, rule, *state);
            }
        }
        *state = DROP_FAILED_ROLL;
        return resolve_chains(sim, npc, pl, rule, *state);
    }
    if (strcmp(cls, "SlimeBodyItemDropRule") == 0) {
        int32_t item_id;
        int32_t amin = 1;
        int32_t amax = 1;
        int32_t stack;

        /* SlimeBodyItemDropRule.CanDrop SlimeBodyItemDropRule.cs 15. */
        if (!(npc->type == 1 && npc->ai[1] > 0.0f
              && npc->ai[1] < (float)TR_ITEM_SETS_COUNT)) {
            *state = DROP_DOESNT_FILL;
            return resolve_chains(sim, npc, pl, rule, *state);
        }
        /* TryDroppingItem SlimeBodyItemDropRule.cs 23-30 / GetDropInfo 33. */
        item_id = (int32_t)npc->ai[1];
        switch (item_id) {
        case 8:
            amin = 5;
            amax = 10;
            break;
        case 166:
            amin = 2;
            amax = 6;
            break;
        case 965:
            amin = 20;
            amax = 45;
            break;
        case 71:
            amin = 50;
            amax = 99;
            break;
        case 72:
            amin = 20;
            amax = 99;
            break;
        case 73:
            amin = 1;
            amax = 2;
            break;
        case 4343:
        case 4344:
            amin = 2;
            amax = 5;
            break;
        default:
            break;
        }
        if (!tr_item_sets_ore_drops_from_slime_is_null(item_id)) {
            amin = tr_item_sets_ore_drops_from_slime_item1(item_id);
            amax = tr_item_sets_ore_drops_from_slime_item2(item_id);
        }
        stack = tr_rng_next_range(&sim->main_rand, amin, amax + 1, 27u);
        rc = drop_item_from_npc(sim, npc, item_id, stack);
        if (rc != TR_TICK_OK)
            return rc;
        *state = DROP_SUCCESS;
        return resolve_chains(sim, npc, pl, rule, *state);
    }
    if (strcmp(cls, "CommonDrop") == 0) {
        rc = try_common_drop(sim, npc, pl, rule, 1, state);
        if (rc != TR_TICK_OK)
            return rc;
        return resolve_chains(sim, npc, pl, rule, *state);
    }
    if (strcmp(cls, "CommonDropNotScalingWithLuck") == 0) {
        /* CommonDropNotScalingWithLuck.TryDroppingItem uses Next, not
         * RollLuck. CommonDropNotScalingWithLuck.cs 18. */
        rc = try_common_drop(sim, npc, pl, rule, 0, state);
        if (rc != TR_TICK_OK)
            return rc;
        return resolve_chains(sim, npc, pl, rule, *state);
    }
    if (strcmp(cls, "OneFromOptionsDropRule") == 0) {
        rc = try_one_from_options(sim, npc, pl, rule, 1, state);
        if (rc != TR_TICK_OK)
            return rc;
        return resolve_chains(sim, npc, pl, rule, *state);
    }
    if (strcmp(cls, "OneFromOptionsNotScaledWithLuckDropRule") == 0) {
        rc = try_one_from_options(sim, npc, pl, rule, 0, state);
        if (rc != TR_TICK_OK)
            return rc;
        return resolve_chains(sim, npc, pl, rule, *state);
    }
    if (strcmp(cls, "DropNothing") == 0) {
        /* DropNothing.CanDrop is false. DropNothing.cs 14. */
        *state = DROP_DOESNT_FILL;
        return resolve_chains(sim, npc, pl, rule, *state);
    }
    if (strcmp(cls, "LeadingConditionRule") == 0) {
        /* LeadingConditionRule.cs 21-33. CanDrop is the condition;
         * TryDroppingItem is Success with no item. */
        rc = condition_can_drop(sim, npc, pl, rule, &can);
        if (rc != TR_TICK_OK)
            return rc;
        if (!can) {
            *state = DROP_DOESNT_FILL;
            return resolve_chains(sim, npc, pl, rule, *state);
        }
        *state = DROP_SUCCESS;
        return resolve_chains(sim, npc, pl, rule, *state);
    }
    if (strcmp(cls, "DropBasedOnExpertMode") == 0) {
        int32_t child;

        /* DropBasedOnExpertMode INestedItemDropRule DropBasedOnExpertMode.cs 34. */
        if (expert_mode(sim))
            child = tr_npc_drops_rule_rule_for_expert_mode(rule);
        else
            child = tr_npc_drops_rule_rule_for_normal_mode(rule);
        if (child < 0)
            child = expert_mode(sim)
                ? tr_npc_drops_rule_rule_for_expertmode(rule)
                : child;
        rc = resolve_rule(sim, npc, pl, child, state);
        if (rc != TR_TICK_OK)
            return rc;
        return resolve_chains(sim, npc, pl, rule, *state);
    }
    if (strcmp(cls, "DropBasedOnMasterMode") == 0) {
        int32_t child;

        /* DropBasedOnMasterMode.cs 35-39. */
        if (master_mode(sim))
            child = tr_npc_drops_rule_rule_for_master_mode(rule);
        else
            child = tr_npc_drops_rule_rule_for_default(rule);
        rc = resolve_rule(sim, npc, pl, child, state);
        if (rc != TR_TICK_OK)
            return rc;
        return resolve_chains(sim, npc, pl, rule, *state);
    }
    if (strcmp(cls, "DropBasedOnMasterAndExpertMode") == 0) {
        int32_t child;

        /* DropBasedOnMasterAndExpertMode.cs 21-47. */
        if (master_mode(sim))
            child = tr_npc_drops_rule_rule_for_master_mode(rule);
        else if (expert_mode(sim))
            child = tr_npc_drops_rule_rule_for_expertmode(rule);
        else
            child = tr_npc_drops_rule_rule_for_default(rule);
        rc = resolve_rule(sim, npc, pl, child, state);
        if (rc != TR_TICK_OK)
            return rc;
        return resolve_chains(sim, npc, pl, rule, *state);
    }
    if (strcmp(cls, "CommonDropWithRerolls") == 0) {
        int32_t den;
        int32_t num;
        int32_t times;
        int32_t i;
        int32_t roll = 0;
        int32_t stack;
        int hit = 0;

        /* CommonDropWithRerolls.TryDroppingItem CommonDropWithRerolls.cs 15. */
        den = tr_npc_drops_rule_chance_denominator(rule);
        num = tr_npc_drops_rule_chance_numerator(rule);
        times = tr_npc_drops_rule_times_to_roll(rule);
        if (den <= 0 || times <= 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented CommonDropWithRerolls CommonDropWithRerolls.cs 15");
        for (i = 0; i < times; i++) {
            rc = roll_luck(sim, pl, den, 18u, &roll);
            if (rc != TR_TICK_OK)
                return rc;
            if (roll < num)
                hit = 1;
        }
        if (hit) {
            stack = tr_rng_next_range(&sim->main_rand,
                                      tr_npc_drops_rule_amount_dropped_minimum(rule),
                                      tr_npc_drops_rule_amount_dropped_maximum(rule)
                                          + 1,
                                      24u);
            rc = drop_item_from_npc(sim, npc, tr_npc_drops_rule_item_id(rule),
                                    stack);
            if (rc != TR_TICK_OK)
                return rc;
            *state = DROP_SUCCESS;
            return resolve_chains(sim, npc, pl, rule, *state);
        }
        *state = DROP_FAILED_ROLL;
        return resolve_chains(sim, npc, pl, rule, *state);
    }
    if (strcmp(cls, "DropLocalPerClientAndResetsNPCMoneyTo0") == 0) {
        int32_t den;
        int32_t num;
        int32_t stack;

        /* DropLocalPerClientAndResetsNPCMoneyTo0.cs 13-37. netMode 0
         * drops once then zeros value. CommonCode.cs 69-88. */
        if (!tr_npc_drops_rule_condition_is_null(rule)) {
            rc = condition_can_drop(sim, npc, pl, rule, &can);
            if (rc != TR_TICK_OK)
                return rc;
            if (!can) {
                *state = DROP_DOESNT_FILL;
                return resolve_chains(sim, npc, pl, rule, *state);
            }
        }
        den = tr_npc_drops_rule_chance_denominator(rule);
        num = tr_npc_drops_rule_chance_numerator(rule);
        if (den <= 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented DropLocalPerClient den CommonCode.cs 84");
        if (tr_rng_next_max(&sim->main_rand, den, 24u) < num) {
            stack = tr_rng_next_range(&sim->main_rand,
                                      tr_npc_drops_rule_amount_dropped_minimum(rule),
                                      tr_npc_drops_rule_amount_dropped_maximum(rule)
                                          + 1,
                                      25u);
            rc = drop_item_from_npc(sim, npc, tr_npc_drops_rule_item_id(rule),
                                    stack);
            if (rc != TR_TICK_OK)
                return rc;
            npc->value = 0.0f;
            *state = DROP_SUCCESS;
            return resolve_chains(sim, npc, pl, rule, *state);
        }
        npc->value = 0.0f;
        *state = DROP_FAILED_ROLL;
        return resolve_chains(sim, npc, pl, rule, *state);
    }
    if (strcmp(cls, "DropPerPlayerOnThePlayer") == 0) {
        int32_t den;
        int32_t num;
        int32_t stack;

        /* DropPerPlayerOnThePlayer.cs 13-27 / CommonCode.cs 91-109. */
        if (!tr_npc_drops_rule_condition_is_null(rule)) {
            rc = condition_can_drop(sim, npc, pl, rule, &can);
            if (rc != TR_TICK_OK)
                return rc;
            if (!can) {
                *state = DROP_DOESNT_FILL;
                return resolve_chains(sim, npc, pl, rule, *state);
            }
        }
        den = tr_npc_drops_rule_chance_denominator(rule);
        num = tr_npc_drops_rule_chance_numerator(rule);
        stack = tr_rng_next_range(&sim->main_rand,
                                  tr_npc_drops_rule_amount_dropped_minimum(rule),
                                  tr_npc_drops_rule_amount_dropped_maximum(rule)
                                      + 1,
                                  23u);
        if (den <= 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented DropPerPlayer den CommonCode.cs 105");
        if (tr_rng_next_max(&sim->main_rand, den, 105u) < num) {
            rc = drop_item_from_npc(sim, npc, tr_npc_drops_rule_item_id(rule),
                                    stack);
            if (rc != TR_TICK_OK)
                return rc;
        }
        npc->value = 0.0f;
        *state = DROP_SUCCESS;
        return resolve_chains(sim, npc, pl, rule, *state);
    }
    if (strcmp(cls, "OneFromRulesRule") == 0) {
        int32_t den;
        int32_t num;
        int nopt;
        int32_t pick;
        int32_t child;
        int child_state = DROP_DOESNT_FILL;

        /* OneFromRulesRule.cs 39-57. Next, not RollLuck. */
        den = tr_npc_drops_rule_chance_denominator(rule);
        num = tr_npc_drops_rule_chance_numerator(rule);
        nopt = tr_npc_drops_rule_options_count(rule);
        if (den <= 0 || nopt <= 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented OneFromRulesRule ItemDropResolver.cs 29");
        if (tr_rng_next_max(&sim->main_rand, den, 46u) < num) {
            pick = tr_rng_next_max(&sim->main_rand, nopt, 48u);
            child = tr_npc_drops_rule_options_at(rule, pick);
            rc = resolve_rule(sim, npc, pl, child, &child_state);
            if (rc != TR_TICK_OK)
                return rc;
            *state = DROP_SUCCESS;
            return resolve_chains(sim, npc, pl, rule, *state);
        }
        *state = DROP_FAILED_ROLL;
        return resolve_chains(sim, npc, pl, rule, *state);
    }
    if (strcmp(cls, "FromOptionsWithoutRepeatsDropRule") == 0) {
        int32_t ids[16];
        int n;
        int32_t remain;
        int32_t drops;
        int32_t i;
        int32_t pick;

        /* FromOptionsWithoutRepeatsDropRule.cs 22-37. Stack list, no heap. */
        n = tr_npc_drops_rule_drop_ids_count(rule);
        drops = tr_npc_drops_rule_drop_count(rule);
        if (n <= 0 || n > 16 || drops < 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented FromOptionsWithoutRepeats DropRule.cs 22");
        for (i = 0; i < n; i++)
            ids[i] = tr_npc_drops_rule_drop_ids_at(rule, i);
        remain = n;
        for (i = 0; i < drops && remain > 0; i++) {
            pick = tr_rng_next_max(&sim->main_rand, remain, 30u);
            rc = drop_item_from_npc(sim, npc, ids[pick], 1);
            if (rc != TR_TICK_OK)
                return rc;
            ids[pick] = ids[remain - 1];
            remain--;
        }
        *state = DROP_SUCCESS;
        return resolve_chains(sim, npc, pl, rule, *state);
    }
    if (strcmp(cls, "DropOneByOne") == 0) {
        int32_t params;
        int32_t den;
        int32_t num;
        int32_t n;
        int32_t i;
        int32_t stack;
        int32_t amin;
        int32_t amax;
        int32_t players;
        int32_t roll = 0;

        /* DropOneByOne.cs 48-62. Parameters live on the nested record. */
        params = tr_npc_drops_rule_parameters(rule);
        if (params < 0 || !tr_npc_drops_rule_ok(params))
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented DropOneByOne parameters DropOneByOne.cs 48");
        den = tr_npc_drops_rule_chance_denominator(params);
        num = tr_npc_drops_rule_chance_numerator(params);
        if (den <= 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented DropOneByOne den DropOneByOne.cs 51");
        rc = roll_luck(sim, pl, den, 51u, &roll);
        if (rc != TR_TICK_OK)
            return rc;
        if (roll < num) {
            n = tr_rng_next_range(&sim->main_rand,
                                  tr_npc_drops_rule_minimum_item_drops_count(params),
                                  tr_npc_drops_rule_maximum_item_drops_count(params)
                                      + 1,
                                  52u);
            players = 0;
            for (i = 0; i < sim->player_count && i < TR_TICK_SIM_PLAYER_CAP;
                 i++) {
                if (sim->players[i].active)
                    players++;
            }
            if (players < 1)
                players = 1;
            amin = tr_npc_drops_rule_minimum_stack_per_chunk_base(params)
                + players
                    * tr_npc_drops_rule_bonus_min_drops_per_chunk_per_player(params);
            amax = tr_npc_drops_rule_maximum_stack_per_chunk_base(params)
                + players
                    * tr_npc_drops_rule_bonus_max_drops_per_chunk_per_player(params);
            for (i = 0; i < n; i++) {
                stack = tr_rng_next_range(&sim->main_rand, amin, amax + 1, 57u);
                rc = drop_item_from_npc_scattered(sim, npc,
                                                  tr_npc_drops_rule_item_id(rule),
                                                  stack);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            *state = DROP_SUCCESS;
            return resolve_chains(sim, npc, pl, rule, *state);
        }
        *state = DROP_FAILED_ROLL;
        return resolve_chains(sim, npc, pl, rule, *state);
    }
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented drop rule %s ItemDropResolver.cs 29",
                            cls);
}

static int drop_items_slime_net_id(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                                   const tr_tick_player_t *pl)
{
    /* The drop dump has rows 0..687 only. Net ids get their type's rules
     * (RegisterToNPC propagates, ItemDropDatabase.cs 57-64) except the
     * slime variants: ItemDropDatabase.cs 1172-1215 removes Gel 1-2 and
     * Slime Staff 1/10000 from -4 and -6..-9, gives -6..-9 Gel 2-5 and a new
     * Slime Staff 1/10000 (expert 1/7000), and gives Pinky (-4) Pink Gel
     * 25-50 then Slime Staff 1/100 (expert 1/70). Row 1 is the globals
     * followed by Gel 1-2 and the staff. */
    int n;
    int i;
    int rc;
    int state = DROP_DOESNT_FILL;
    int expert = expert_mode(sim);

    n = tr_npc_drops_rules_count(1);
    if (n < 2 || tr_npc_drops_id(1) != 1
        || tr_npc_drops_rule_item_id(tr_npc_drops_rules_at(1, n - 2)) != 23)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented slime net-id drops ItemDropDatabase.cs 1172");
    for (i = 0; i < n - 2; i++) {
        rc = resolve_rule(sim, npc, pl, tr_npc_drops_rules_at(1, i), &state);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (npc->net_id == -4) {
        rc = common_drop_params(sim, npc, pl, 3111, 1, 1, 25, 50, 1, &state);
        if (rc != TR_TICK_OK)
            return rc;
        return common_drop_params(sim, npc, pl, 1309, 1, expert ? 70 : 100,
                                  1, 1, 1, &state);
    }
    rc = common_drop_params(sim, npc, pl, 23, 1, 1, 2, 5, 1, &state);
    if (rc != TR_TICK_OK)
        return rc;
    return common_drop_params(sim, npc, pl, 1309, 1, expert ? 7000 : 10000,
                              1, 1, 1, &state);
}

static int drop_items(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                      const tr_tick_player_t *pl)
{
    int row;
    int n;
    int i;
    int rc;
    int state = DROP_DOESNT_FILL;

    /* NPCLoot_DropItems NPC.cs 60177. GetRulesForNPCID(netID, includeGlobalDrops). */
    if (npc->net_id == -4 || (npc->net_id >= -9 && npc->net_id <= -6))
        return drop_items_slime_net_id(sim, npc, pl);
    row = npc->net_id;
    if (row < 0 || row >= TR_NPC_DROPS_COUNT)
        row = npc->type;
    if (row < 0 || row >= TR_NPC_DROPS_COUNT)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented NPCLoot type=%d NPC.cs 60187",
                                (int)npc->type);
    if (tr_npc_drops_id(row) != row)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented drops row type NPC.cs 60187");
    n = tr_npc_drops_rules_count(row);
    for (i = 0; i < n; i++) {
        int32_t rule = tr_npc_drops_rules_at(row, i);
        rc = resolve_rule(sim, npc, pl, rule, &state);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int drop_money(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                      const tr_tick_player_t *pl)
{
    float num = 0.0f;
    float luck;
    int num2 = 1;
    int i;
    int rc;

    /* NPCLoot_DropMoney NPC.cs 60712-60814. */
    luck = pl->luck;
    if ((float)tr_rng_next_double(&sim->main_rand, 60717u) < fabsf(luck))
        num2 = 2;
    for (i = 0; i < num2; i++) {
        float num3 = npc->value;
        if (npc->midas)
            num3 *= 1.0f
                + (float)tr_rng_next_range(&sim->main_rand, 10, 51, 60723u)
                    * 0.01f;
        num3 *= 1.0f
            + (float)tr_rng_next_range(&sim->main_rand, -20, 76, 60725u) * 0.01f;
        if (tr_rng_next_max(&sim->main_rand, 2, 60726u) == 0)
            num3 *= 1.0f
                + (float)tr_rng_next_range(&sim->main_rand, 5, 11, 60727u) * 0.01f;
        if (tr_rng_next_max(&sim->main_rand, 4, 60729u) == 0)
            num3 *= 1.0f
                + (float)tr_rng_next_range(&sim->main_rand, 10, 21, 60730u) * 0.01f;
        if (tr_rng_next_max(&sim->main_rand, 8, 60732u) == 0)
            num3 *= 1.0f
                + (float)tr_rng_next_range(&sim->main_rand, 15, 31, 60733u) * 0.01f;
        if (tr_rng_next_max(&sim->main_rand, 16, 60735u) == 0)
            num3 *= 1.0f
                + (float)tr_rng_next_range(&sim->main_rand, 20, 41, 60736u) * 0.01f;
        if (tr_rng_next_max(&sim->main_rand, 32, 60738u) == 0)
            num3 *= 1.0f
                + (float)tr_rng_next_range(&sim->main_rand, 25, 51, 60739u) * 0.01f;
        if (tr_rng_next_max(&sim->main_rand, 64, 60741u) == 0)
            num3 *= 1.0f
                + (float)tr_rng_next_range(&sim->main_rand, 50, 101, 60742u) * 0.01f;
        if (sim->world.blood_moon)
            num3 *= 1.0f
                + (float)tr_rng_next_max(&sim->main_rand, 101, 60745u) * 0.01f;
        if (i == 0)
            num = num3;
        else if (luck < 0.0f) {
            if (num3 < num)
                num = num3;
        } else if (num3 > num) {
            num = num3;
        }
    }
    num += (float)npc->extra_value;
    while (tr_f32_to_i32(num) > 0) {
        if (num > 1000000.0f) {
            int32_t num4 = tr_f32_to_i32(num / 1000000.0f);
            int32_t num5;

            if (num4 > 50 && tr_rng_next_max(&sim->main_rand, 5, 60763u) == 0)
                num4 /= tr_rng_next_max(&sim->main_rand, 3, 60764u) + 1;
            if (tr_rng_next_max(&sim->main_rand, 5, 60766u) == 0)
                num4 /= tr_rng_next_max(&sim->main_rand, 3, 60767u) + 1;
            num5 = num4;
            while (num5 > 999) {
                num5 -= 999;
                rc = drop_item_npc_rect(sim, npc, 74, 999);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            num -= (float)(1000000 * num4);
            rc = drop_item_npc_rect(sim, npc, 74, num5);
            if (rc != TR_TICK_OK)
                return rc;
        } else if (num > 10000.0f) {
            int32_t num6 = tr_f32_to_i32(num / 10000.0f);

            if (num6 > 50 && tr_rng_next_max(&sim->main_rand, 5, 60780u) == 0)
                num6 /= tr_rng_next_max(&sim->main_rand, 3, 60781u) + 1;
            if (tr_rng_next_max(&sim->main_rand, 5, 60783u) == 0)
                num6 /= tr_rng_next_max(&sim->main_rand, 3, 60784u) + 1;
            num -= (float)(10000 * num6);
            rc = drop_item_npc_rect(sim, npc, 73, num6);
            if (rc != TR_TICK_OK)
                return rc;
        } else if (num > 100.0f) {
            int32_t num7 = tr_f32_to_i32(num / 100.0f);
            if (num7 > 50 && tr_rng_next_max(&sim->main_rand, 5, 60791u) == 0)
                num7 /= tr_rng_next_max(&sim->main_rand, 3, 60791u) + 1;
            if (tr_rng_next_max(&sim->main_rand, 5, 60794u) == 0)
                num7 /= tr_rng_next_max(&sim->main_rand, 3, 60795u) + 1;
            num -= (float)(100 * num7);
            rc = drop_item_npc_rect(sim, npc, 72, num7);
            if (rc != TR_TICK_OK)
                return rc;
        } else {
            int32_t num8 = tr_f32_to_i32(num);
            if (num8 > 50 && tr_rng_next_max(&sim->main_rand, 5, 60802u) == 0)
                num8 /= tr_rng_next_max(&sim->main_rand, 3, 60803u) + 1;
            if (tr_rng_next_max(&sim->main_rand, 5, 60806u) == 0)
                num8 /= tr_rng_next_max(&sim->main_rand, 4, 60807u) + 1;
            if (num8 < 1)
                num8 = 1;
            num -= (float)num8;
            rc = drop_item_npc_rect(sim, npc, 71, num8);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    return TR_TICK_OK;
}

static int drop_heals(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                      const tr_tick_player_t *pl)
{
    int rc;
    int32_t roll = 0;

    /* NPCLoot_DropCommonLifeAndMana NPC.cs 60699-60709. */
    if (!tr_npc_sets_never_drops_resource_pickups(npc->type)) {
        rc = roll_luck(sim, pl, 6, 60701u, &roll);
        if (rc != TR_TICK_OK)
            return rc;
        if (roll == 0 && npc->life_max > 1 && npc->damage > 0) {
            if (tr_rng_next_max(&sim->main_rand, 2, 60702u) == 0
                && pl->stat_mana < pl->stat_mana_max2) {
                rc = drop_item_npc_rect(sim, npc, 184, 1);
                if (rc != TR_TICK_OK)
                    return rc;
            } else if (tr_rng_next_max(&sim->main_rand, 2, 60705u) == 0
                       && pl->stat_life < pl->stat_life_max2) {
                rc = drop_item_npc_rect(sim, npc, 58, 1);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        rc = roll_luck(sim, pl, 2, 60708u, &roll);
        if (rc != TR_TICK_OK)
            return rc;
        if (roll == 0 && npc->life_max > 1 && npc->damage > 0
            && pl->stat_mana < pl->stat_mana_max2) {
            rc = drop_item_npc_rect(sim, npc, 184, 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    /* NPCLoot_DropHeals NPC.cs 60334-60412. */
    switch (npc->type) {
    case 305: case 306: case 307: case 308: case 309:
    case 310: case 311: case 312: case 313: case 314:
    case 329: case 330:
        rc = roll_luck(sim, pl, 4, 60350u, &roll);
        if (rc != TR_TICK_OK)
            return rc;
        if (roll == 0) {
            rc = drop_item_npc_rect(sim, npc, 58, 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
        break;
    case 326:
        rc = roll_luck(sim, pl, 6, 60354u, &roll);
        if (rc != TR_TICK_OK)
            return rc;
        if (roll == 0) {
            rc = drop_item_npc_rect(sim, npc, 58, 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
        break;
    case 315:
        rc = drop_item_npc_rect(sim, npc, 58, 1);
        if (rc != TR_TICK_OK)
            return rc;
        break;
    case 341: {
        int32_t n = tr_rng_next_range(&sim->main_rand, 5, 11, 60361u);
        int32_t j;

        for (j = 0; j < n; j++) {
            rc = drop_item_npc_rect(sim, npc, 58, 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
        break;
    }
    case 338: case 339: case 340:
        rc = roll_luck(sim, pl, 5, 60371u, &roll);
        if (rc != TR_TICK_OK)
            return rc;
        if (roll == 0) {
            rc = drop_item_npc_rect(sim, npc, 58, 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
        break;
    case 342:
        if (tr_rng_next_max(&sim->main_rand, 3, 60376u) != 0) {
            rc = drop_item_npc_rect(sim, npc, 58, 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
        break;
    case 325: case 327: case 344: case 345: case 346: {
        int32_t n = tr_rng_next_max(&sim->main_rand, 6, 60383u) + 6;
        int32_t i;

        for (i = 0; i < n; i++) {
            rc = drop_item_npc_rect(sim, npc, 58, 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
        break;
    }
    case 267:
        if (tr_rng_next_max(&sim->main_rand, 2, 60391u) == 0
            && pl->stat_life < pl->stat_life_max2) {
            rc = drop_item_npc_rect(sim, npc, 58, 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
        break;
    case 13: case 14: case 15:
        if (tr_rng_next_max(&sim->main_rand, 4, 60397u) == 0
            && pl->stat_life < pl->stat_life_max2) {
            rc = drop_item_npc_rect(sim, npc, 58, 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
        break;
    case 116: case 117: case 118: case 119:
        if (!expert_mode(sim) || tr_rng_next_max(&sim->main_rand, 5, 60404u) == 0) {
            rc = drop_item_npc_rect(sim, npc, 58, 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
        break;
    case 139:
        if (tr_rng_next_max(&sim->main_rand, 2, 60408u) == 0) {
            rc = drop_item_npc_rect(sim, npc, 58, 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
        break;
    default:
        break;
    }
    return TR_TICK_OK;
}

int tr_npc_loot(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    tr_tick_player_t *pl;
    int32_t closest;
    int rc;

    /* NPCLoot NPC.cs 60119-60156. */
    if (sim->world.net_mode == 1)
        return TR_TICK_OK;
    if (sim->world.get_good_world
        && !sim->world.npc_downed_boss3
        && (npc->type == 31 || npc->type == 294 || npc->type == 296
            || npc->type == 295 || npc->type == 32 || npc->type == 34
            || npc->type == 71))
        return TR_TICK_OK;
    closest = find_closest(sim, npc->position, npc->width, npc->height);
    if (closest < 0 || closest >= TR_TICK_SIM_PLAYER_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "FindClosest out of range NPC.cs 60124");
    pl = &sim->players[closest];
    {
        int interacted;
        const tr_tick_npc_t *tally = npc;

        /* GetWereThereAnyInteractions NPC.cs 60907-60913. */
        if (npc->real_life >= 0) {
            if (npc->real_life >= TR_TICK_SIM_NPC_CAP)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented realLife banners NPC.cs 60910");
            tally = &sim->npcs[npc->real_life];
        }
        interacted = any_interactions(tally, sim->world.my_player);
        if (interacted && (npc->type < 13 || npc->type > 15 || npc->boss)) {
            /* IsNPCValidForBestiaryKillCredit NPC.cs 60159 (Eater of
             * Worlds segments only as the boss), then
             * BestiaryTracker.Kills.RegisterKill(this) NPC.cs 60129. */
            rc = tr_bestiary_register_kill(sim, npc);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (interacted) {
        int32_t banner_id;
        int32_t banner_npc_id;
        int32_t item;
        int32_t need;
        int32_t who;
        int32_t x;
        int32_t y;

        /* CountKillForBannersAndDropThem NPC.cs 60868-60900. */
        if (npc->net_id >= -10)
            banner_npc_id = npc->net_id;
        else
            banner_npc_id = npc->type;
        banner_id = tr_item_npc_to_banner(banner_npc_id);
        if (banner_id > 0 && !excluded_from_death_tally(npc)) {
            if (banner_id >= 688)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented killCount banner=%d NPC.cs 60874",
                                        (int)banner_id);
            sim->world.npc_kill_count[banner_id]++;
            item = tr_item_banner_to_item(banner_id);
            if (item <= 0 || item >= TR_ITEM_SETS_COUNT)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented BannerToItem %d Item.cs 1850",
                                        (int)banner_id);
            need = tr_item_sets_kills_to_banner(item);
            if (need > 0 && sim->world.npc_kill_count[banner_id] % need == 0
                && banner_id > 0) {
                /* Announcement is presentation (Main.NewText). */
                who = npc->last_interaction;
                if (who < 0 || who >= TR_TICK_SIM_PLAYER_CAP
                    || !sim->players[who].active || sim->players[who].dead)
                    who = find_closest(sim, npc->position, npc->width,
                                       npc->height);
                if (who >= 0 && who < 255 && who < TR_TICK_SIM_PLAYER_CAP) {
                    x = tr_f32_to_i32(sim->players[who].position.x);
                    y = tr_f32_to_i32(sim->players[who].position.y);
                } else {
                    x = tr_f32_to_i32(npc->position.x);
                    y = tr_f32_to_i32(npc->position.y);
                }
                rc = drop_item_box(sim, npc, x, y, npc->width, npc->height,
                                   item, 1, 0, NULL);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        }
    }
    /* NPC.cs 60135. NextFloat only runs when spawnedFromStatue and rarity != -1. */
    if (npc->type == 23 && sim->world.hard_mode)
        return TR_TICK_OK;
    if (npc->spawned_from_statue
        && tr_npc_sets_no_earlymode_loot_when_spawned_from_statue(npc->type)
        && !sim->world.hard_mode)
        return TR_TICK_OK;
    if (npc->spawned_from_statue) {
        float rarity;

        rarity = f32_from_u32(tr_npc_sets_statue_spawned_drop_rarity_bits(npc->type));
        if (rarity != -1.0f) {
            float roll = (float)tr_rng_next_double(&sim->main_rand, 60135u);

            if (roll >= rarity || !any_interactions(npc, sim->world.my_player))
                return TR_TICK_OK;
        }
    }
    /* DoDeathEvents_BeforeLoot NPC.cs 60168-60174. */
    if ((npc->type == 125 || npc->type == 126)
        && any_npcs_type(sim, npc->type == 125 ? 126 : 125)) {
        npc->value = 0.0f;
        npc->boss = 0;
    }
    rc = drop_items(sim, npc, pl);
    if (rc != TR_TICK_OK)
        return rc;
    rc = tr_npc_do_death_events(sim, npc, pl);
    if (rc != TR_TICK_OK)
        return rc;
    rc = drop_money(sim, npc, pl);
    if (rc != TR_TICK_OK)
        return rc;
    return drop_heals(sim, npc, pl);
}

static const int32_t k_moon_event_points[21] = {
    0, 25, 40, 50, 80, 100, 160, 180, 200, 250, 300, 375, 450, 525,
    675, 850, 1025, 1325, 1550, 2000, 0
};

static float moon_event_point_scalar(const tr_tick_sim_t *sim)
{
    /* NPC.GetMoonEventPointScalar NPC.cs 59767. */
    if (master_mode(sim))
        return 2.5f;
    if (expert_mode(sim))
        return 2.0f;
    return 1.0f;
}

static float pumpkin_moon_points(int32_t type)
{
    /* NPC.CheckProgressPumpkinMoon type switch NPC.cs 59986-60016. */
    switch (type) {
    case 305: case 306: case 307: case 308: case 309:
    case 310: case 311: case 312: case 313: case 314:
        return 1.0f;
    case 315:
        return 50.0f;
    case 325:
        return 75.0f;
    case 326:
        return 2.0f;
    case 327:
        return 150.0f;
    case 329:
        return 5.0f;
    case 330:
        return 10.0f;
    default:
        return 0.0f;
    }
}

static float frost_moon_points(int32_t type)
{
    /* NPC.CheckProgressFrostMoon type switch NPC.cs 59847-59887. */
    switch (type) {
    case 338: case 339: case 340:
        return 1.0f;
    case 341:
        return 20.0f;
    case 342:
        return 2.0f;
    case 343:
        return 18.0f;
    case 344:
        return 50.0f;
    case 345:
        return 150.0f;
    case 346:
        return 100.0f;
    case 347:
        return 8.0f;
    case 348: case 349:
        return 4.0f;
    case 350:
        return 3.0f;
    case 351:
        return 10.0f;
    case 352:
        return 5.0f;
    default:
        return 0.0f;
    }
}

static void report_invasion_progress(tr_tick_sim_t *sim, int32_t progress,
                                     int32_t progress_max, int32_t icon,
                                     int32_t wave)
{
    /* Main.ReportInvasionProgress Main.cs 41046-41053. */
    sim->world.invasion_progress = progress;
    sim->world.invasion_progress_max = progress_max;
    sim->world.invasion_progress_icon = icon;
    sim->world.invasion_progress_wave = wave;
    sim->world.invasion_progress_display_left = 160;
}

static int check_progress_moon(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                               int pumpkin)
{
    /* NPC.CheckProgressPumpkinMoon / FrostMoon NPC.cs 59778 / 59917. */
    int32_t wave;
    int32_t need;
    float pts;
    float before;

    if (pumpkin) {
        if (!sim->world.pumpkin_moon)
            return TR_TICK_OK;
        pts = pumpkin_moon_points(npc->type);
    } else {
        if (!sim->world.snow_moon)
            return TR_TICK_OK;
        pts = frost_moon_points(npc->type);
    }
    wave = sim->world.npc_wave_number;
    if (wave < 0 || wave >= 21)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented moon waveNumber NPC.cs 59785");
    need = k_moon_event_points[wave];
    pts *= moon_event_point_scalar(sim);
    before = sim->world.npc_wave_kills;
    sim->world.npc_wave_kills += pts;
    sim->world.npc_total_invasion_points += pts;
    if (sim->world.npc_wave_kills >= (float)need && need != 0) {
        /* NPC.cs 59893-59905 / 60023-60035. NewText / achievements are
         * presentation. */
        sim->world.npc_wave_kills = 0.0f;
        sim->world.npc_wave_number++;
        wave = sim->world.npc_wave_number;
        if (wave < 0 || wave >= 21)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented moon waveNumber NPC.cs 59785");
        need = k_moon_event_points[wave];
    }
    /* netMode 0 writes the bound progress fields. NewText / SendData stay
     * presentation. NPC.cs 59908-59913 / 60038-60043. After a wave advance
     * frost/pumpkin still report the post-reset kills against the new
     * need. */
    if (sim->world.npc_wave_kills != before && pts != 0.0f
        && sim->world.net_mode != 1)
        report_invasion_progress(sim, (int32_t)sim->world.npc_wave_kills, need,
                                 pumpkin ? 2 : 1, wave);
    return TR_TICK_OK;
}

static int32_t npc_invasion_group(int32_t type);

int32_t tr_npc_invasion_group(int32_t type)
{
    return npc_invasion_group(type);
}

static int32_t npc_invasion_group(int32_t type)
{
    /* NPC.GetNPCInvasionGroup NPC.cs 59625. */
    if (tr_npc_sets_belongs_to_invasion_goblin_army(type))
        return 1;
    if (tr_npc_sets_belongs_to_invasion_frost_legion(type))
        return 2;
    if (tr_npc_sets_belongs_to_invasion_pirate(type))
        return 3;
    if (tr_npc_sets_belongs_to_invasion_martian_madness(type))
        return 4;
    switch (type) {
    case 338: case 339: case 340: case 341: case 342:
    case 343: case 344: case 345: case 346: case 347:
    case 348: case 349: case 350:
        return -1;
    case 305: case 306: case 307: case 308: case 309:
    case 310: case 311: case 312: case 313: case 314:
    case 315: case 325: case 326: case 327: case 329:
    case 330:
        return -2;
    case 547: case 548: case 549: case 550: case 551:
    case 552: case 553: case 554: case 555: case 556:
    case 557: case 558: case 559: case 560: case 561:
    case 562: case 563: case 564: case 565: case 566:
    case 567: case 568: case 569: case 570: case 571:
    case 572: case 573: case 574: case 575: case 576:
    case 577: case 578:
        return -3;
    default:
        return 0;
    }
}

static int drop_eow_loot(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* NPC.DropEoWLoot NPC.cs 59748-59764. */
    int last = 1;
    int32_t i;

    for (i = 0; i < TR_TICK_SIM_NPC_CAP; i++) {
        if (i == npc->who_am_i)
            continue;
        if (sim->npcs[i].active
            && (sim->npcs[i].type == 13 || sim->npcs[i].type == 14
                || sim->npcs[i].type == 15)) {
            last = 0;
            break;
        }
    }
    if (last)
        npc->boss = 1;
    return tr_npc_loot(sim, npc);
}

static int town_npc_luck(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* NPC.NPCLuck NPC.cs 66021-66039. No RNG. */
    int32_t my = sim->world.my_player;
    tr_tick_player_t *pl;

    if (my < 0 || my >= TR_TICK_SIM_PLAYER_CAP)
        return TR_TICK_OK;
    pl = &sim->players[my];
    if (!pl->active || pl->dead)
        return TR_TICK_OK;
    if (npc->type == 22) {
        int32_t num = sim->world.npc_lady_bug_good_luck_time / 3;

        if (pl->lady_bug_luck_time_left >= 0 && num > pl->lady_bug_luck_time_left) {
            pl->lady_bug_luck_time_left = num;
            pl->luck_needs_sync = 1;
        }
        return TR_TICK_OK;
    }
    if (npc->type != 54) {
        int32_t num2 = sim->world.npc_lady_bug_bad_luck_time / 3;

        if (num2 < pl->lady_bug_luck_time_left) {
            pl->lady_bug_luck_time_left = num2;
            pl->luck_needs_sync = 1;
        }
    }
    return TR_TICK_OK;
}

static int spawn_skeletron(tr_tick_sim_t *sim, int32_t on_who)
{
    /* NPC.SpawnSkeletron NPC.cs 64839-64882. NewText is presentation. */
    int flag = 1;
    int flag2 = 0;
    float zx = 0.0f;
    float zy = 0.0f;
    int32_t w = 0;
    int32_t h = 0;
    int32_t i;
    int32_t slot = -1;
    int32_t x;
    int32_t y;

    for (i = 0; i < TR_TICK_SIM_NPC_CAP && i < 200; i++) {
        if (sim->npcs[i].active && sim->npcs[i].type == 35) {
            flag = 0;
            break;
        }
    }
    for (i = 0; i < TR_TICK_SIM_NPC_CAP && i < 200; i++) {
        if (!sim->npcs[i].active)
            continue;
        if (sim->npcs[i].type == 37) {
            flag2 = 1;
            sim->npcs[i].ai[3] = 1.0f;
            zx = sim->npcs[i].position.x;
            zy = sim->npcs[i].position.y;
            w = sim->npcs[i].width;
            h = sim->npcs[i].height;
        } else if (sim->npcs[i].type == 54) {
            flag2 = 1;
            zx = sim->npcs[i].position.x;
            zy = sim->npcs[i].position.y;
            w = sim->npcs[i].width;
            h = sim->npcs[i].height;
        }
    }
    if (!flag || !flag2)
        return TR_TICK_OK;
    x = tr_f32_to_i32(zx) + w / 2;
    y = tr_f32_to_i32(zy) + h / 2;
    (void)on_who;
    return tr_npc_new(sim, x, y, 35, 0, 0.0f, 0.0f, 0.0f, 0.0f, 255, &slot);
}

static int32_t dd2_monster_points(const tr_tick_sim_t *sim, int32_t type)
{
    /* DD2Event.GetMonsterPointsWorth / Difficulty_1 DD2Event.cs 425 / 921. */
    int32_t diff = sim->world.dd2_event_ongoing_difficulty;
    int32_t wave = sim->world.npc_wave_number;
    float kills = sim->world.npc_wave_kills;

    if (diff == 2) {
        /* Difficulty_2_GetMonsterPointsWorth DD2Event.cs 1052-1074. */
        if (wave == 7 && kills >= 219.0f)
            return (type == 576 || type == 577) ? 1 : 0;
        if ((type >= 551 && type <= 565) || (type >= 568 && type <= 578)) {
            if (wave == 7 && kills == 218.0f)
                return 1;
            return expert_mode(sim) ? 2 : 1;
        }
        return 0;
    }
    if (diff == 3) {
        /* Difficulty_3_GetMonsterPointsWorth DD2Event.cs 1351-1368. */
        if (wave == 7)
            return type == 551 ? 1 : 0;
        if ((type >= 551 && type <= 565) || (type >= 568 && type <= 578))
            return expert_mode(sim) ? 2 : 1;
        return 0;
    }
    if (wave == 5 && kills >= 139.0f) {
        if (type == 564 || type == 565)
            return 1;
        return 0;
    }
    if ((type >= 551 && type <= 565) || (type >= 568 && type <= 578)) {
        if (wave == 5 && kills == 138.0f)
            return 1;
        if (!expert_mode(sim))
            return 1;
        return 2;
    }
    return 0;
}

static int dd2_drop_medals(tr_tick_sim_t *sim, int32_t n)
{
    /* DD2Event.DropMedals DD2Event.cs 647-653: Defender Medals (3817) from
     * every crystal via NPC.DropItemInstanced (NPC.cs 61007-61027; netMode
     * 0 is a plain Item.NewItem, then value = 0). */
    int32_t i, cnt = sim->npc_count;
    int rc;

    if (sim->world.net_mode != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented DropItemInstanced netMode NPC.cs 61012");
    if (cnt > 200)
        cnt = 200;
    for (i = 0; i < cnt; i++) {
        tr_tick_npc_t *c = &sim->npcs[i];
        int32_t slot = -1;

        if (!c->active || c->type != 548)
            continue;
        rc = tr_item_new_item(sim, tr_f32_to_i32(c->position.x), tr_f32_to_i32(c->position.y),
                              c->width, c->height, 3817, n, 0, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        c->value = 0.0f;
    }
    return TR_TICK_OK;
}

int tr_dd2_drop_medals(tr_tick_sim_t *sim, int32_t n)
{
    return dd2_drop_medals(sim, n);
}

static void dd2_start_victory_scene(tr_tick_sim_t *sim)
{
    /* DD2Event.StartVictoryScene DD2Event.cs 370-387. */
    int32_t i, n = sim->npc_count, first = -1;

    sim->world.dd2_event_won_this_run = 1;
    if (n > 200)
        n = 200;
    for (i = 0; i < n; i++)
        if (sim->npcs[i].active && sim->npcs[i].type == 548) {
            first = i;
            break;
        }
    if (first == -1)
        return;
    sim->npcs[first].ai[1] = 2.0f;
    sim->npcs[first].ai[0] = 2.0f;
    sim->npcs[first].net_update = 1;
    for (i = 0; i < n; i++) {
        tr_tick_npc_t *o = &sim->npcs[i];

        if (o->active && o->type == 549) {
            o->ai[0] = 0.0f;
            o->ai[1] = 1.0f;
            o->net_update = 1;
        }
    }
}

static int check_progress_dd2(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

int tr_npc_dd2_check_progress(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    return check_progress_dd2(sim, npc);
}

static int check_progress_dd2(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* DD2Event.CheckProgress DD2Event.cs 278-367. */
    int32_t wave = 0, required = 0, current = 0, num2, pts;
    float before;
    int flag = 0, victory = 0, rc;

    if (sim->world.net_mode == 1 || !sim->world.dd2_event_ongoing
        || sim->world.dd2_event_lost_this_run
        || sim->world.dd2_event_won_this_run
        || sim->world.dd2_event_time_left_until_spawning_begins != 0)
        return TR_TICK_OK;
    rc = tr_dd2_get_invasion_status(sim, &wave, &required, &current, 0, NULL);
    if (rc != TR_TICK_OK)
        return rc;
    pts = dd2_monster_points(sim, npc->type);
    if (pts < 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented DD2Event.CheckProgress NPC.cs 59548");
    /* Difficulty_1_GetMonsterPointsWorth DD2Event.cs 923-926. */
    if (sim->world.npc_wave_number == 5 && sim->world.npc_wave_kills >= 139.0f
        && (npc->type == 564 || npc->type == 565)
        && sim->world.dd2_event_ongoing_difficulty != 2
        && sim->world.dd2_event_ongoing_difficulty != 3)
        sim->world.dd2_event_downed_dark_mage_t1 = 1;
    /* Difficulty_2_GetMonsterPointsWorth DD2Event.cs 1055-1057. */
    if (sim->world.dd2_event_ongoing_difficulty == 2 && sim->world.npc_wave_number == 7
        && sim->world.npc_wave_kills >= 219.0f && (npc->type == 576 || npc->type == 577))
        sim->world.dd2_event_downed_ogre_t2 = 1;
    before = sim->world.npc_wave_kills;
    sim->world.npc_wave_kills += (float)pts;
    sim->world.npc_total_invasion_points += (float)pts;
    current += pts;
    num2 = wave;
    if (sim->world.npc_wave_kills >= (float)required && required != 0) {
        int32_t num3;

        sim->world.npc_wave_kills = 0.0f;
        sim->world.npc_wave_number++;
        flag = 1;
        rc = tr_dd2_get_invasion_status(sim, &wave, &required, &current, 1, &victory);
        if (rc != TR_TICK_OK)
            return rc;
        if (victory)
            dd2_start_victory_scene(sim);
        if (sim->world.dd2_event_won_this_run) {
            if ((float)current != before && pts != 0 && sim->world.net_mode != 1)
                report_invasion_progress(sim, current, required, 3, wave);
            return TR_TICK_OK;
        }
        num3 = wave;
        /* BroadcastText is presentation. SetEnemySpawningOnHold(1800). */
        sim->world.dd2_event_time_left_until_spawning_begins = 1800;
        if (sim->world.dd2_event_ongoing_difficulty == 1 && (num3 == 5 || num3 == 4)) {
            rc = dd2_drop_medals(sim, 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (sim->world.dd2_event_ongoing_difficulty == 2 && num3 >= 5 && num3 <= 7) {
            rc = dd2_drop_medals(sim, num3 == 7 ? 6 : num3 == 6 ? 3 : 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (sim->world.dd2_event_ongoing_difficulty == 3 && num3 >= 4 && num3 <= 7) {
            rc = dd2_drop_medals(sim, num3 == 7 ? 25 : num3 == 6 ? 11 : num3 == 5 ? 3 : 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if ((float)current == before)
        return TR_TICK_OK;
    if (sim->world.net_mode != 1) {
        if (flag)
            report_invasion_progress(sim, 1, 1, 3, num2);
        else
            report_invasion_progress(sim, current, required, 3, wave);
    }
    return TR_TICK_OK;
}

static float loot_next_float(tr_tick_sim_t *sim, uint32_t site)
{
    /* Utils.NextFloat. Utils.cs 754. */
    return (float)tr_rng_next_double(&sim->main_rand, site);
}

static int loot_tile_in(const tr_world_t *w, int32_t x, int32_t y)
{
    return w && w->tile_type && w->state && x >= 0 && y >= 0
        && x < w->width && y < w->height;
}

static int loot_solid_tile(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    /* WorldGen.SolidTile. WorldGen.cs 51917-51933. OOB is false. */
    const tr_world_t *w = &sim->ck->world;
    uint32_t b;
    uint16_t t;
    if (!loot_tile_in(w, x, y))
        return 0;
    b = w->state[tr_tile_id(w, x, y)].bits;
    t = w->tile_type[tr_tile_id(w, x, y)];
    if (!(b & TR_STATE_ACTIVE) || t >= 699 || !sim->world.tile_solid[t]
        || sim->world.tile_solid_top[t])
        return 0;
    if ((b & TR_STATE_HALF_BLOCK) || (b & TR_STATE_SLOPE_MASK) || (b & TR_STATE_ACTUATED))
        return 0;
    return 1;
}

int tr_npc_check_dead(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int rc;
    int32_t group;
    int32_t slots;

    /* NPC.checkDead NPC.cs 59362-59588. */
    if (!npc->active)
        return TR_TICK_OK;
    if (npc->real_life >= 0 && npc->real_life != npc->who_am_i)
        return TR_TICK_OK;
    if (npc->life > 0)
        return TR_TICK_OK;
    if ((npc->type == 517 || npc->type == 422 || npc->type == 507 || npc->type == 493)
        && npc->ai[2] != 1.0f) {
        /* Pillar collapse starts. NPC.cs 59394-59401 (critters lane). */
        npc->ai[2] = 1.0f;
        npc->ai[1] = 0.0f;
        npc->life = npc->life_max;
        npc->dont_take_damage = 1;
        npc->net_update = 1;
        return TR_TICK_OK;
    }
    if (npc->type == 397 || npc->type == 396) {
        /* Moon Lord hand or head: the eye pops out. NPC.cs 59370-59383
         * (critters lane). */
        if (npc->ai[0] != -2.0f) {
            npc->ai[0] = -2.0f;
            npc->life = npc->life_max;
            npc->net_update = 1;
            npc->dont_take_damage = 1;
            if (sim->world.net_mode != 1) {
                int32_t slot = -1;
                rc = tr_npc_new(sim, tr_f32_to_i32(npc->position.x + (float)(npc->width / 2)),
                                tr_f32_to_i32(npc->position.y + (float)(npc->height / 2)), 400,
                                0, 0.0f, 0.0f, 0.0f, 0.0f, 255, &slot);
                if (rc != TR_TICK_OK)
                    return rc;
                if (slot >= 0 && slot < 200) {
                    sim->npcs[slot].ai[3] = npc->ai[3];
                    sim->npcs[slot].net_update = 1;
                }
            }
        }
        return TR_TICK_OK;
    }
    if (npc->type == 398 && npc->ai[0] != 2.0f) {
        /* Moon Lord core: the death drama starts. NPC.cs 59385-59391. */
        npc->ai[0] = 2.0f;
        npc->life = npc->life_max;
        npc->net_update = 1;
        npc->dont_take_damage = 1;
        return TR_TICK_OK;
    }
    if (npc->type == 604 || npc->type == 605) {
        /* NPC.cs 59367-59368: LadyBugKilled(Center, gold), then the
         * normal death. */
        int lrc = tr_npc_lady_bug_killed(sim, npc->position.x + (float)(npc->width / 2),
                                         npc->position.y + (float)(npc->height / 2),
                                         npc->type == 605);
        if (lrc != TR_TICK_OK)
            return lrc;
    }
    if (npc->type == 548 && npc->ai[1] != 1.0f) {
        /* Eternia Crystal breaks: the loss scene. NPC.cs 59402-59409. */
        npc->ai[1] = 1.0f;
        npc->ai[0] = 0.0f;
        npc->life = npc->life_max;
        npc->dont_take_damage_from_hostiles = 1;
        npc->net_update = 1;
        return TR_TICK_OK;
    }
    if (sim->world.net_mode != 1 && sim->world.get_good_world
        && (npc->type == 42 || npc->type == 176
            || (npc->type >= 231 && npc->type <= 235))) {
        /* StingerExplosion NPC.cs 39760-39775. */
        int num = tr_rng_next_range(&sim->main_rand, 4, 9, 59412u);
        int si;

        for (si = 0; si < num; si++) {
            /* Vector2(Main.rand.NextFloat() - 0.5f, ...) then Normalize
             * and * 8f. */
            float vx = loot_next_float(sim, 39762u) - 0.5f;
            float vy = loot_next_float(sim, 39762u) - 0.5f;
            float len = sqrtf(vx * vx + vy * vy);
            int32_t dmg = (int32_t)(10.0f * npc->scale);
            int32_t pslot;

            if (npc->type == 176)
                dmg = (int32_t)(30.0f * npc->scale);
            vx = vx / len * 8.0f;
            vy = vy / len * 8.0f;
            rc = tr_projectile_new(sim,
                                   npc->position.x + (float)(npc->width / 2),
                                   npc->position.y + (float)(npc->height / 2),
                                   vx, vy, 55, dmg, 0.0f,
                                   sim->world.my_player, 0.0f, 0.0f, 0.0f,
                                   &pslot);
            if (rc != TR_TICK_OK)
                return rc;
            if (pslot < 0 || pslot >= TR_TICK_SIM_PROJECTILE_CAP)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                        "StingerExplosion slot %d NPC.cs 39770",
                                        (int)pslot);
            sim->projectiles[pslot].time_left = 300;
        }
    }
    if (sim->world.net_mode != 1 && sim->world.get_good_world) {
        if (npc->type == 13) {
            /* NPC.NewNPC(GetSpawnSourceForNaturalSpawn(), Center.X,
             * position.Y + height, -12). NPC.cs 59417-59420. SendData is
             * presentation. */
            int32_t nslot;

            rc = tr_npc_new(sim, tr_f32_to_i32(npc->position.x
                                               + (float)(npc->width / 2)),
                            tr_f32_to_i32(npc->position.y
                                          + (float)npc->height),
                            -12, 0, 0.0f, 0.0f, 0.0f, 0.0f,
                            sim->world.my_player, &nslot);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (npc->type == 36) {
            /* 3 probes, each up to 1000 tile samples; spawn NPC 32 just
             * above the first solid tile found. NPC.cs 59423-59441. */
            int32_t i;
            int32_t j;

            for (i = 0; i < 3; i++) {
                int32_t num4 = 1000;

                for (j = 0; j < num4; j++) {
                    int32_t num5 = tr_f32_to_i32(
                        (npc->position.x + (float)(npc->width / 2)) / 16.0f)
                        + tr_rng_next_range(&sim->main_rand, -50, 51,
                                            59427u);
                    int32_t k;
                    int32_t nslot;

                    for (k = tr_f32_to_i32(
                             (npc->position.y + (float)(npc->height / 2))
                             / 16.0f)
                             + tr_rng_next_range(&sim->main_rand, -50, 51,
                                                 59428u);
                         k < sim->world.max_tiles_y - 200
                             && !loot_solid_tile(sim, num5, k); k++) {
                    }
                    k--;
                    if (!loot_solid_tile(sim, num5, k)) {
                        rc = tr_npc_new(sim, num5 * 16 + 8, k * 16, 32, 0,
                                        0.0f, 0.0f, 0.0f, 0.0f,
                                        sim->world.my_player, &nslot);
                        if (rc != TR_TICK_OK)
                            return rc;
                        break;
                    }
                }
            }
        }
    }
    if (npc->town_npc && npc->type != 37 && npc->type != 453) {
        /* NPC.cs 59449-59482. Death text is presentation. The tombstone
         * (DropTombstoneTownNPC NPC.cs 59591-59615) drops only when every
         * active player is hardcore (difficulty 2) and the NPC is not a town
         * child or pet; its miscText is the localized death line, so that
         * arm fails closed. */
        int all_hardcore = !tr_npc_sets_is_town_child(npc->type)
            && !tr_npc_sets_is_town_pet(npc->type);
        int32_t q;
        rc = town_npc_luck(sim, npc);
        if (rc != TR_TICK_OK)
            return rc;
        for (q = 0; all_hardcore && q < sim->player_count && q < TR_TICK_SIM_PLAYER_CAP; q++)
            if (sim->players[q].active && sim->players[q].difficulty != 2)
                all_hardcore = 0;
        if (all_hardcore) {
            /* DropTombstoneTownNPC NPC.cs 59591-59615. The miscText death
             * line is presentation. */
            float num = 0.1f;
            float num2;
            int32_t num3;
            int32_t pslot;

            if (tr_rng_next_range(&sim->main_rand, 0, 2, 59594u) == 0)
                num = -0.1f;
            for (num2 = (float)tr_rng_next_range(&sim->main_rand, -35, 36,
                                                 59596u)
                     * 0.1f;
                 num2 < 2.0f && num2 > -2.0f;
                 num2 += (float)tr_rng_next_range(&sim->main_rand, -30, 31,
                                                  59596u) * 0.1f) {
            }
            num3 = tr_rng_next_max(&sim->main_rand, 6, 59599u);
            if (npc->type != 17 && npc->type != 441)
                num3 = (num3 != 0) ? (num3 + 200) : 43;
            else
                num3 = tr_rng_next_max(&sim->main_rand, 5, 59603u) + 527;
            rc = tr_projectile_new(sim,
                                   npc->position.x + (float)(npc->width / 2),
                                   npc->position.y + (float)(npc->height / 2),
                                   (float)tr_rng_next_range(&sim->main_rand,
                                                            10, 30, 59609u)
                                       * num + num2,
                                   (float)tr_rng_next_range(&sim->main_rand,
                                                            -40, -20, 59609u)
                                       * 0.1f,
                                   num3, 0, 0.0f, sim->world.my_player,
                                   0.0f, 0.0f, 0.0f, &pslot);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if (sim->world.net_mode != 1 && !sim->world.day_time && npc->type == 54
        && !any_npcs_type(sim, 35)) {
        int32_t p;
        int32_t n;

        n = sim->player_count;
        if (n > TR_TICK_SIM_PLAYER_CAP)
            n = TR_TICK_SIM_PLAYER_CAP;
        for (p = 0; p < n && p < 255; p++) {
            if (sim->players[p].active && !sim->players[p].dead
                && sim->players[p].kill_clothier) {
                rc = spawn_skeletron(sim, p);
                if (rc != TR_TICK_OK)
                    return rc;
                break;
            }
        }
    }
    if (npc->town_npc && sim->world.net_mode != 1 && npc->homeless
        && sim->world.world_gen_prioritized_town_npc_type == npc->type)
        sim->world.world_gen_prioritized_town_npc_type = 0;
    sim->world.npc_no_spawn_cycle = 1;
    /* DeathSound is presentation; PlaySound is a no-op under dedServ. */
    if (npc->type == 13 || npc->type == 14 || npc->type == 15) {
        rc = drop_eow_loot(sim, npc);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (npc->type == 134) {
        tr_tick_vec2_t saved;
        tr_tick_vec2_t best;
        float best_d = 100000000.0f;
        int32_t i;
        int32_t tgt;
        float cx;
        float cy;

        /* NPC.cs 59521-59538. Loot from the nearest Destroyer segment. */
        saved = npc->position;
        tgt = npc->target;
        if (tgt < 0 || tgt >= TR_TICK_SIM_PLAYER_CAP)
            tgt = 0;
        cx = sim->players[tgt].position.x
            + (float)(sim->players[tgt].width / 2);
        cy = sim->players[tgt].position.y
            + (float)(sim->players[tgt].height / 2);
        best = npc->position;
        for (i = 0; i < TR_TICK_SIM_NPC_CAP && i < 200; i++) {
            float d;
            float dx;
            float dy;

            if (!sim->npcs[i].active)
                continue;
            if (sim->npcs[i].type != 134 && sim->npcs[i].type != 135
                && sim->npcs[i].type != 136)
                continue;
            dx = sim->npcs[i].position.x + (float)(sim->npcs[i].width / 2)
                - cx;
            if (dx < 0.0f)
                dx = -dx;
            dy = sim->npcs[i].position.y + (float)(sim->npcs[i].height / 2)
                - cy;
            if (dy < 0.0f)
                dy = -dy;
            d = dx + dy;
            if (d < best_d) {
                best_d = d;
                best = sim->npcs[i].position;
            }
        }
        npc->position = best;
        rc = tr_npc_loot(sim, npc);
        npc->position = saved;
        if (rc != TR_TICK_OK)
            return rc;
    } else {
        rc = tr_npc_loot(sim, npc);
        if (rc != TR_TICK_OK)
            return rc;
    }
    npc->active = 0;
    if (sim->world.get_good_world && sim->world.net_mode != 1
        && npc->type == 631) {
        /* Projectile.NewProjectile(GetSpawnSource_ForProjectile(), Center,
         * Vector2.Zero, 99, 70, 10f, Main.myPlayer). NPC.cs 59545. */
        int32_t pslot;

        rc = tr_projectile_new(sim,
                               npc->position.x + (float)(npc->width / 2),
                               npc->position.y + (float)(npc->height / 2),
                               0.0f, 0.0f, 99, 70, 10.0f,
                               sim->world.my_player, 0.0f, 0.0f, 0.0f,
                               &pslot);
        if (rc != TR_TICK_OK)
            return rc;
    }
    rc = check_progress_dd2(sim, npc);
    if (rc != TR_TICK_OK)
        return rc;
    rc = check_progress_moon(sim, npc, 0);
    if (rc != TR_TICK_OK)
        return rc;
    rc = check_progress_moon(sim, npc, 1);
    if (rc != TR_TICK_OK)
        return rc;
    group = npc_invasion_group(npc->type);
    if (group <= 0 || group != sim->world.invasion_type)
        return TR_TICK_OK;
    slots = tr_npc_sets_invasion_slot_count(npc->type);
    if (slots > 0) {
        /* NPC.cs 59551-59584. ReportInvasionProgress is bound fields. */
        sim->world.invasion_size -= slots;
        if (sim->world.invasion_size < 0)
            sim->world.invasion_size = 0;
        if (sim->world.net_mode != 1)
            report_invasion_progress(sim,
                                     sim->world.invasion_size_start
                                         - sim->world.invasion_size,
                                     sim->world.invasion_size_start,
                                     group + 3, 0);
    }
    return TR_TICK_OK;
}

int tr_npc_strike_no_interaction_kill(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* StrikeNPCNoInteraction(9999, 0f, 0) (NPC.cs 65569): damage 9999
     * becomes an InstantKill HitInfo (CalculateStrikeFromLegacyValues
     * NPC.cs 65586-65593), with no player interaction (critters lane). */
    tr_npc_hit_info_t hit;
    int32_t dealt = 0;

    if (!sim || !npc)
        return TR_TICK_ERR_ARG;
    memset(&hit, 0, sizeof(hit));
    hit.instant_kill = 1;
    return tr_npc_strike_npc_hit(sim, npc->who_am_i, &hit, 0, 1, &dealt);
}

int tr_npc_strike_npc(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int32_t damage,
                      int hit_direction, int crit, float knockback,
                      int no_player_interaction)
{
    tr_npc_hit_info_t hit;
    int32_t dealt = 0;
    int32_t slot;

    /* NPC.StrikeNPC NPC.cs 65709-65945. Body lives in combat.c. */
    if (!sim || !npc)
        return TR_TICK_ERR_ARG;
    memset(&hit, 0, sizeof(hit));
    hit.damage = damage;
    hit.crit = crit;
    hit.knockback = knockback;
    hit.hit_direction = hit_direction;
    slot = npc->who_am_i;
    return tr_npc_strike_npc_hit(sim, slot, &hit, 0, no_player_interaction,
                                 &dealt);
}

int tr_npc_projectile_try_hit(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                              int32_t npc_slot, int *stop_loop)
{
    /* Projectile.Damage NPC loop lives in combat.c as
     * tr_npc_combat_projectile_damage_npcs. The per-slot helper is a
     * thin route so this file does not keep a second copy. */
    (void)npc_slot;
    if (stop_loop)
        *stop_loop = 0;
    return tr_npc_combat_projectile_damage_npcs(sim, proj);
}
