/* NPC.DoDeathEvents plus the checkDead / NPCLoot prefix those events need.
 * Oracle: NPC.cs 59362-59588 (checkDead), 60119-60156 (NPCLoot),
 * 60414-60683 (DoDeathEvents), 60197-60282 (boss potions / celebrate),
 * 60307-60332 (dungeon spirit / slime rain), VanillaHitEffect for the
 * fixture types, GameContent/ItemDropRules, Item.NewItem_Inner Item.cs 50475,
 * Projectile.Damage NPC loop Projectile.cs 10313-11620.
 *
 * Overlap with npc-death-loot loot.c: tr_npc_check_dead, tr_npc_loot,
 * drop tables, DropMoney / DropHeals. Overlap with npc-combat-strike
 * combat.c: tr_npc_strike_npc and tr_npc_combat_projectile_damage_npcs.
 * Integrator keeps one copy of those symbols. WorldGen.StartHardmode runs
 * smCallBack synchronously inside the death call (oracle strip 0085). */

#include "terraria/npc/npc.h"
#include "terraria/tile_collision.h"
#include "terraria/npc/combat.h"
#include "terraria/projectile/projectile.h"
#include "terraria/collision_query.h"
#include "terraria/npc/npc_ai.h"
#include "terraria/player/defense.h"
#include "terraria/world/hardmode_start.h"

#include "terraria/item/item.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/item_sets.h"
#include "terraria/tables/npc_drops.h"
#include "terraria/tables/npc_sets.h"
#include "terraria/tick_checkpoint.h"
#include "terraria/world.h"
#include "terraria/world/tile_frame.h"
#include "terraria/world/time_events.h"

#include <math.h>
#include <stdint.h>
#include <string.h>

/* WorldGen.PlayerLOS. WorldGen.cs 51261-51273 (critters lane). */
static int player_los(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    int32_t i;
    for (i = 0; i < 255 && i < sim->player_count && i < TR_TICK_SIM_PLAYER_CAP; i++) {
        const tr_tick_player_t *p = &sim->players[i];
        int32_t rx, ry, rw, rh;
        if (!p->active)
            continue;
        rx = (int32_t)((double)p->position.x + (double)p->width * 0.5
                       - (double)sim->world.npc_s_width * 0.6);
        ry = (int32_t)((double)p->position.y + (double)p->height * 0.5
                       - (double)sim->world.npc_s_height * 0.6);
        rw = (int32_t)((double)sim->world.npc_s_width * 1.2);
        rh = (int32_t)((double)sim->world.npc_s_height * 1.2);
        if (x * 16 < rx + rw && rx < x * 16 + 16 && y * 16 < ry + rh && ry < y * 16 + 16)
            return 1;
    }
    return 0;
}

/* WorldGen.TriggerLunarApocalypse. WorldGen.cs 64925-64985 (critters lane). */
static int trigger_lunar_apocalypse(tr_tick_sim_t *sim)
{
    int32_t list[4] = { 517, 422, 507, 493 }, n = 4, arr[4], i, j;
    int32_t num, num2;
    tr_collision_query_t cq;
    int rc;
    if (sim->world.remix_world && sim->world.get_good_world)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented TriggerLunarApocalypse remix WorldGen.cs 64945");
    for (i = 0; i < 4; i++) {
        int32_t k = tr_rng_next_max(&sim->main_rand, n, 64934u);
        arr[i] = list[k];
        for (j = k; j < n - 1; j++)
            list[j] = list[j + 1];
        n--;
    }
    num = sim->world.max_tiles_x / 5;
    num2 = (int32_t)sim->world.world_surface;
    tr_collision_query_init(&cq, &sim->ck->world);
    cq.max_tiles_x = sim->world.max_tiles_x;
    cq.max_tiles_y = sim->world.max_tiles_y;
    cq.tile_solid = sim->world.tile_solid;
    cq.tile_solid_len = 699;
    cq.tile_solid_top = sim->world.tile_solid_top;
    cq.tile_solid_top_len = 699;
    for (j = 0; j < 4; j++) {
        int32_t num3 = num * (1 + j), k, slot = -1;
        int flag = 0;
        for (k = 0; k < 30 && !flag; k++) {
            int32_t num4 = tr_rng_next_range(&sim->main_rand, -100, 101, 64942u), num7;
            for (num7 = num2; num7 > 100; num7--) {
                int solid = 0;
                rc = tr_collision_solid_tiles(&cq, num3 + num4 - 10, num3 + num4 + 10, num7 - 20,
                                              num7 + 15, &solid);
                if (rc != 0)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "SolidTiles WorldGen.cs 64957");
                if (!solid && !player_los(sim, num3 + num4 - 10, num7)
                    && !player_los(sim, num3 + num4 + 10, num7)
                    && !player_los(sim, num3 + num4 - 10, num7 - 20)
                    && !player_los(sim, num3 + num4 + 10, num7 - 20)) {
                    rc = tr_npc_new(sim, (num3 + num4) * 16, num7 * 16, arr[j], 0, 0.0f, 0.0f,
                                    0.0f, 0.0f, 255, &slot);
                    if (rc != TR_TICK_OK)
                        return rc;
                    flag = 1;
                    break;
                }
            }
        }
        if (!flag) {
            rc = tr_npc_new(sim, num3 * 16, (num2 - 40) * 16, arr[j], 0, 0.0f, 0.0f, 0.0f, 0.0f,
                            255, &slot);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    sim->world.npc_tower_active_vortex = 1;
    sim->world.npc_tower_active_nebula = 1;
    sim->world.npc_tower_active_solar = 1;
    sim->world.npc_tower_active_stardust = 1;
    sim->world.npc_lunar_apocalypse_is_up = 1;
    {
        int32_t mx = sim->world.npc_lunar_shield_power_normal;
        if (sim->world.npc_downed_moonlord)
            mx /= 2;
        sim->world.npc_shield_strength_tower_solar = mx;
        sim->world.npc_shield_strength_tower_vortex = mx;
        sim->world.npc_shield_strength_tower_nebula = mx;
        sim->world.npc_shield_strength_tower_stardust = mx;
    }
    /* MessageLunarApocalypse is chat. */
    return TR_TICK_OK;
}

/* WorldGen.UpdateLunarApocalypse, StartImpendingDoom and GetRidOfCultists.
 * WorldGen.cs 64987-65055 (critters lane). Broadcast text is chat. */
static void update_lunar_apocalypse(tr_tick_sim_t *sim)
{
    int f398 = 0, f517 = 0, f422 = 0, f507 = 0, f493 = 0;
    int32_t i, n = sim->npc_count < 200 ? sim->npc_count : 200;
    if (!sim->world.npc_lunar_apocalypse_is_up)
        return;
    for (i = 0; i < n; i++) {
        if (!sim->npcs[i].active)
            continue;
        switch (sim->npcs[i].type) {
        case 398: f398 = 1; break;
        case 517: f517 = 1; break;
        case 422: f422 = 1; break;
        case 507: f507 = 1; break;
        case 493: f493 = 1; break;
        default: break;
        }
    }
    if (!f517)
        sim->world.npc_tower_active_solar = 0;
    if (!f422)
        sim->world.npc_tower_active_vortex = 0;
    if (!f507)
        sim->world.npc_tower_active_nebula = 0;
    if (!f493)
        sim->world.npc_tower_active_stardust = 0;
    if (!sim->world.npc_tower_active_solar && !sim->world.npc_tower_active_vortex
        && !sim->world.npc_tower_active_nebula && !sim->world.npc_tower_active_stardust && !f398) {
        sim->world.npc_lunar_apocalypse_is_up = 0;
        sim->world.npc_max_moon_lord_countdown = 3600;
        sim->world.npc_moon_lord_countdown = 3600;
        if (sim->world.net_mode != 1) {
            for (i = 0; i < n; i++) {
                int32_t t = sim->npcs[i].type;
                if (sim->npcs[i].active && (t == 437 || t == 438 || t == 379))
                    sim->npcs[i].active = 0;
            }
        }
    }
}

/* Lunar enemy death: a 629 shield drain flies to its pillar while the
 * shield is up. NPC.cs 60480-60512 (critters lane). */
static int lunar_shield_drain(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int32_t shield,
                              int32_t tower)
{
    int32_t i, n = sim->npc_count < 200 ? sim->npc_count : 200, first = -1, slot = -1;
    if (shield <= 0)
        return TR_TICK_OK;
    for (i = 0; i < n; i++) {
        if (sim->npcs[i].active && sim->npcs[i].type == tower) {
            first = i;
            break;
        }
    }
    {
        int rc = tr_projectile_new(sim, npc->position.x + (float)(npc->width / 2),
                                   npc->position.y + (float)(npc->height / 2), 0.0f, 0.0f, 629,
                                   0, 0.0f, sim->world.my_player, (float)first, 0.0f, 0.0f,
                                   &slot);
        if (rc != TR_TICK_OK)
            return rc;
        return tr_npc_projectile_from_npc(sim, npc, slot);
    }
}

enum {
    DROP_DOESNT_FILL = 0,
    DROP_FAILED_ROLL = 1,
    DROP_SUCCESS = 2
};

static int rect_intersects(int32_t ax, int32_t ay, int32_t aw, int32_t ah,
                           int32_t bx, int32_t by, int32_t bw, int32_t bh)
{
    return ax < bx + bw && bx < ax + aw && ay < by + bh && by < ay + ah;
}

static int dust_on_screen(const tr_tick_sim_t *sim, tr_tick_vec2_t pos)
{
    /* Dust.NewDust Dust.cs 161-165. */
    int32_t num;
    int32_t rx, ry, rw, rh;
    int32_t vx, vy;

    num = tr_f32_to_i32(400.0f * (1.0f - sim->world.dust_d_count));
    rx = tr_f32_to_i32(sim->world.screen_position.x - (float)num);
    ry = tr_f32_to_i32(sim->world.screen_position.y - (float)num);
    rw = sim->world.screen_width + num * 2;
    rh = sim->world.screen_height + num * 2;
    vx = tr_f32_to_i32(pos.x);
    vy = tr_f32_to_i32(pos.y);
    return rect_intersects(vx, vy, 10, 10, rx, ry, rw, rh);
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

static int zone_bit(const tr_tick_bits_byte_t *z, int bit)
{
    return (z->value & (uint8_t)(1u << bit)) ? 1 : 0;
}

static int has_player_target(const tr_tick_npc_t *npc)
{
    /* NPC.HasPlayerTarget NPC.cs 808-814. */
    return npc->target >= 0 && npc->target < 255;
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

static tr_ck_value_t *ck_obj_field(tr_ck_value_t *obj, const char *name)
{
    return tr_ck_obj_field_fast(obj, name);
}

static tr_ck_field_t *ck_find_field(tr_ck_section_t *sec, const char *name)
{
    return tr_ck_section_field_fast(sec, name);
}

static void set_event_flag_cleared(tr_tick_sim_t *sim, uint8_t *flag,
                                   int32_t game_event_id)
{
    /* NPC.SetEventFlagCleared NPC.cs 60087-60093. */
    uint8_t was = *flag;

    *flag = 1;
    if (*flag != was) {
        /* OnGameEventClearedForTheFirstTime NPC.cs 60095-60116.
         * gameEventId 4/21/22 skip lantern night. 10/16-18 also set it. */
        if (game_event_id != 4 && game_event_id != 21 && game_event_id != 22)
            sim->world.lantern_night_next_night_is_lantern_night = 1;
        /* CreditsRollEvent.TryStartingCreditsRoll. CreditsRollEvent.cs 13-21
         * (critters lane): 28800 frames, the recorded CreditsRollSky length. */
        if (game_event_id == 10) {
            sim->world.credits_roll_event_credits_roll_remaining_time = 28800;
            /* Strip 0107: the client's registered CreditsRollSky sets its
             * AmountOfTimeNeededForFullPlay (CreditsRollEvent.cs 16-17), which
             * is over 28800; UpdateTime's clamp (CreditsRollEvent.cs 31) then
             * gives 28800 at the end of this tick for any longer length. */
            if (sim->client_skies && sim->client.on)
                sim->world.credits_roll_event_credits_roll_remaining_time = 28801;
        }
    }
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

    cls = tr_npc_drops_rule_condition_class(rule);
    if (!cls)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented drop condition class NPC.cs 60187");
    /* Conditions.cs. Unknown classes stay fail-closed. */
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
        /* Conditions.cs 366-371: value > 0 && hardMode -> ZoneJungle. */
        *can = (npc->value > 0.0f && sim->world.hard_mode
                && zone_bit(&pl->zone1, 4)) ? 1 : 0;
        return TR_TICK_OK;
    }
    if (strcmp(cls, "Conditions.CorruptKeyCondition") == 0) {
        /* ZoneCorrupt zone1[1]. Player.cs 2356-2358. */
        *can = (npc->value > 0.0f && sim->world.hard_mode
                && zone_bit(&pl->zone1, 1)) ? 1 : 0;
        return TR_TICK_OK;
    }
    if (strcmp(cls, "Conditions.CrimsonKeyCondition") == 0) {
        /* ZoneCrimson zone1[6]. Player.cs 2401-2403. */
        *can = (npc->value > 0.0f && sim->world.hard_mode
                && zone_bit(&pl->zone1, 6)) ? 1 : 0;
        return TR_TICK_OK;
    }
    if (strcmp(cls, "Conditions.HallowKeyCondition") == 0) {
        /* ZoneHallow zone1[2]. Player.cs 2365-2367. */
        *can = (npc->value > 0.0f && sim->world.hard_mode
                && zone_bit(&pl->zone1, 2)) ? 1 : 0;
        return TR_TICK_OK;
    }
    if (strcmp(cls, "Conditions.FrozenKeyCondition") == 0) {
        /* ZoneSnow zone1[5]. Player.cs 2388-2390. */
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
        /* Conditions.cs 233-236: position.Y/16 vs worldSurface, Center.X/16
         * vs the 380-tile map edges. */
        float cx = npc->position.x + (float)npc->width / 2.0f;

        *can = 0;
        if (npc->value > 0.0f && sim->world.hard_mode
            && (double)(npc->position.y / 16.0f) < sim->world.world_surface + 10.0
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
        /* Conditions.cs 654-659. */
        *can = 0;
        if (sim->world.hard_mode && has_player_target(npc)
            && zone_bit(&pl->zone1, 5) && npc->life_max > 5 && !npc->friendly
            && npc->value > 0.0f)
            *can = 1;
        return TR_TICK_OK;
    }
    if (strcmp(cls, "Conditions.YoyosYelets") == 0) {
        /* Conditions.cs 663-668. */
        *can = 0;
        if (sim->world.hard_mode && zone_bit(&pl->zone1, 4)
            && sim->world.npc_downed_mech_boss_any && npc->life_max > 5
            && has_player_target(npc) && !npc->friendly && npc->value > 0.0f)
            *can = 1;
        return TR_TICK_OK;
    }
    if (strcmp(cls, "Conditions.YoyosKraken") == 0) {
        /* Conditions.cs 672-677: ZoneDungeon zone1[0]. */
        *can = 0;
        if (sim->world.hard_mode && zone_bit(&pl->zone1, 0)
            && sim->world.npc_downed_plant_boss && npc->life_max > 5
            && has_player_target(npc) && !npc->friendly && npc->value > 0.0f)
            *can = 1;
        return TR_TICK_OK;
    }
    if (strcmp(cls, "Conditions.YoyosHelFire") == 0) {
        /* Conditions.cs 681-687: !ZoneDungeon and the rock-layer depth. */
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
    if (strcmp(cls, "Conditions.SoulOfLight") == 0
        || strcmp(cls, "Conditions.SoulOfNight") == 0) {
        /* SoulOfWhateverConditionCanDrop Conditions.cs 804-829, then the
         * class's zone arm: Light -> ZoneHallow (479), Night ->
         * !ZoneCorrupt ? ZoneCrimson : true (461-466). */
        if (!soul_of_whatever_can_drop(sim, npc)) {
            *can = 0;
            return TR_TICK_OK;
        }
        if (strcmp(cls, "Conditions.SoulOfLight") == 0)
            *can = zone_bit(&pl->zone1, 2);
        else
            *can = (zone_bit(&pl->zone1, 1) || zone_bit(&pl->zone1, 6)) ? 1 : 0;
        return TR_TICK_OK;
    }
    if (strcmp(cls, "Conditions.LegacyHack_IsABoss") == 0) {
        /* Conditions.cs 356-358. */
        *can = npc->boss ? 1 : 0;
        return TR_TICK_OK;
    }
    if (strcmp(cls, "Conditions.NotExpert") == 0) {
        /* Conditions.cs 254. */
        *can = expert_mode(sim) ? 0 : 1;
        return TR_TICK_OK;
    }
    if (strcmp(cls, "Conditions.IsMasterMode") == 0) {
        /* Conditions.cs 379. */
        *can = master_mode(sim) ? 1 : 0;
        return TR_TICK_OK;
    }
    if (strcmp(cls, "Conditions.IsCrimsonAndNotExpert") == 0) {
        /* Conditions.cs 400-405. */
        *can = (sim->world.world_gen_crimson && !expert_mode(sim)) ? 1 : 0;
        return TR_TICK_OK;
    }
    if (strcmp(cls, "Conditions.IsCorruptionAndNotExpert") == 0) {
        /* Conditions.cs 422-425. */
        *can = (!sim->world.world_gen_crimson && !expert_mode(sim)) ? 1 : 0;
        return TR_TICK_OK;
    }
    if (strcmp(cls, "Conditions.LegacyHack_IsBossAndNotExpert") == 0) {
        /* Conditions.cs 345-349. */
        *can = (npc->boss && !expert_mode(sim)) ? 1 : 0;
        return TR_TICK_OK;
    }
    (void)pl;
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented drop condition %s Conditions.cs",
                            cls);
}

static int resolve_rule(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                        const tr_tick_player_t *pl, int32_t rule, int *state);

static int try_common_drop(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                           const tr_tick_player_t *pl, int32_t rule,
                           int scale_luck, int *state)
{
    int32_t den;
    int32_t num;
    int32_t amin;
    int32_t amax;
    int32_t item;
    int32_t roll = 0;
    int32_t stack;
    int rc;

    /* CommonDrop.TryDroppingItem CommonDrop.cs 32 / NotScaling 15. */
    den = tr_npc_drops_rule_chance_denominator(rule);
    num = tr_npc_drops_rule_chance_numerator(rule);
    amin = tr_npc_drops_rule_amount_dropped_minimum(rule);
    amax = tr_npc_drops_rule_amount_dropped_maximum(rule);
    item = tr_npc_drops_rule_item_id(rule);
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

static int try_one_from_options(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                                const tr_tick_player_t *pl, int32_t rule,
                                int *state)
{
    int32_t den;
    int32_t num;
    int32_t nids;
    int32_t roll = 0;
    int32_t pick;
    int32_t item;
    int rc;

    /* OneFromOptionsDropRule.TryDroppingItem OneFromOptionsDropRule.cs 23. */
    den = tr_npc_drops_rule_chance_denominator(rule);
    num = tr_npc_drops_rule_chance_numerator(rule);
    nids = tr_npc_drops_rule_drop_ids_count(rule);
    if (den <= 0 || nids <= 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented OneFromOptions den OneFromOptionsDropRule.cs 26");
    rc = roll_luck(sim, pl, den, 26u, &roll);
    if (rc != TR_TICK_OK)
        return rc;
    if (roll < num) {
        pick = tr_rng_next_max(&sim->main_rand, nids, 27u);
        item = tr_npc_drops_rule_drop_ids_at(rule, pick);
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
        if (npc->value > 0.0f && sim->world.hard_mode
            && (!sim->world.npc_downed_mech_boss1
                || !sim->world.npc_downed_mech_boss2
                || !sim->world.npc_downed_mech_boss3))
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented MechBossSpawners TryDropping MechBossSpawnersDropRule.cs 24");
        *state = DROP_DOESNT_FILL;
        return resolve_chains(sim, npc, pl, rule, *state);
    }
    if (strcmp(cls, "SlimeBodyItemDropRule") == 0) {
        /* SlimeBodyItemDropRule.CanDrop SlimeBodyItemDropRule.cs 15. */
        if (npc->type == 1 && npc->ai[1] > 0.0f)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented SlimeBodyItemDropRule TryDropping SlimeBodyItemDropRule.cs 23");
        *state = DROP_DOESNT_FILL;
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
        rc = try_one_from_options(sim, npc, pl, rule, state);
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

        /* DropBasedOnExpertMode INestedItemDropRule DropBasedOnExpertMode.cs 34.
         * Parent CanDrop is the child's CanDrop; DropNothing short-circuits. */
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
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented drop rule %s ItemDropResolver.cs 29",
                            cls);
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

static int any_interactions(const tr_tick_npc_t *npc, int32_t my_player)
{
    /* NPC.AnyInteractions NPC.cs 60058. netMode 0 reads myPlayer only. */
    if (my_player >= 0 && my_player < 256)
        return npc->player_interaction[my_player] ? 1 : 0;
    return 0;
}

static int player_ready_king_slime(tr_tick_sim_t *sim, int *ready)
{
    /* Main.AnyPlayerReadyToFightKingSlime Main.cs 56514-56524. */
    int32_t i;
    int32_t n;

    *ready = 0;
    n = sim->player_count;
    if (n > TR_TICK_SIM_PLAYER_CAP)
        n = TR_TICK_SIM_PLAYER_CAP;
    for (i = 0; i < n && i < 255; i++) {
        const tr_tick_player_t *p = &sim->players[i];

        if (!p->active)
            continue;
        if (p->consumed_life_crystals > 2 && tr_player_stat_defense(sim, p) > 8) {
            *ready = 1; /* Main.cs 56520 */
            return TR_TICK_OK;
        }
    }
    return TR_TICK_OK;
}

static int tile_in_world(const tr_world_t *w, int32_t x, int32_t y)
{
    if (!w || !w->tile_type || !w->wall_type || !w->liquid || !w->state)
        return 0;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    return 1;
}

static int tile_wall_at(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w;
    size_t id;

    if (!sim->ck || !sim->ck->world_owned)
        return 0;
    w = &sim->ck->world;
    if (!tile_in_world(w, x, y))
        return 0;
    id = tr_tile_id(w, x, y);
    return (int)w->wall_type[id];
}

static int wall_is_dungeon(const tr_tick_sim_t *sim, int32_t wall)
{
    if (wall < 0 || wall >= 348)
        return 0;
    return sim->world.wall_dungeon[wall] ? 1 : 0;
}

static int create_brick_box(tr_tick_sim_t *sim, const tr_tick_npc_t *npc)
{
    /* CreateBrickBoxForWallOfFlesh NPC.cs 60285-60304. */
    tr_world_t *w;
    int32_t num;
    int32_t num2;
    int32_t num3;
    int32_t i;
    int32_t j;
    int32_t brick;
    int rc;

    if (!sim->ck || !sim->ck->world_owned)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "CreateBrickBox missing tiles NPC.cs 60287");
    w = &sim->ck->world;
    num = tr_f32_to_i32(npc->position.x + (float)(npc->width / 2)) / 16;
    num2 = tr_f32_to_i32(npc->position.y + (float)(npc->height / 2)) / 16;
    num3 = npc->width / 2 / 16 + 1;
    brick = sim->world.world_gen_crimson ? 347 : 140;
    for (i = num - num3; i <= num + num3; i++) {
        for (j = num2 - num3; j <= num2 + num3; j++) {
            size_t id;

            if (!tile_in_world(w, i, j))
                continue;
            id = tr_tile_id(w, i, j);
            if ((i == num - num3 || i == num + num3 || j == num2 - num3
                 || j == num2 + num3)
                && (w->state[id].bits & TR_STATE_ACTIVE) == 0) {
                w->tile_type[id] = (uint16_t)brick;
                w->state[id].bits |= TR_STATE_ACTIVE;
            }
            w->liquid[id].amount = 0;
            w->liquid[id].flags = (uint8_t)(w->liquid[id].flags & (uint8_t)~0x3f);
            if (sim->world.net_mode != 2) {
                rc = tr_world_square_tile_frame(sim, i, j);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    }
    return TR_TICK_OK;
}

static int start_hardmode_on_wof(tr_tick_sim_t *sim)
{
    /* WorldGen.StartHardmode WorldGen.cs 19601-19606 plus SetEventFlagCleared
     * game event 19 NPC.cs 60650-60660. */
    uint8_t was = sim->world.hard_mode;

    if (sim->world.net_mode == 1)
        return TR_TICK_OK;
    /* WorldGen.StartHardmode: hardMode then smCallBack, synchronous in tape
     * mode since strip 0085 (critters lane). */
    {
        int rc = tr_world_start_hardmode(sim);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (sim->world.npc_downed_mech_boss1 && sim->world.npc_downed_mech_boss2
        && sim->world.npc_downed_mech_boss3 && !was) {
        /* Main.NewText Lang.misc[32] is presentation. */
    }
    if (!was)
        sim->world.lantern_night_next_night_is_lantern_night = 1;
    return TR_TICK_OK;
}

static int advance_slime_rain(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                              tr_tick_player_t *pl)
{
    /* DoDeathEvents_AdvanceSlimeRain NPC.cs 60319-60331. */
    int32_t num;
    int rc;

    if (!sim->world.slime_rain)
        return TR_TICK_OK;
    if (npc->type < 0 || npc->type >= 688 || !sim->world.slime_rain_npc[npc->type])
        return TR_TICK_OK;
    if (any_npcs_type(sim, 50))
        return TR_TICK_OK;
    num = 150;
    if (sim->world.npc_downed_slime_king)
        num /= 2;
    sim->world.slime_rain_kill_count++;
    if (sim->world.slime_rain_kill_count >= num) {
        rc = tr_npc_spawn_on_player(sim, pl->who_am_i, 50);
        if (rc != TR_TICK_OK)
            return rc;
        sim->world.slime_rain_kill_count = -num / 2;
    }
    return TR_TICK_OK;
}

static int summon_dungeon_spirit(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                                 tr_tick_player_t *pl)
{
    /* DoDeathEvents_SummonDungeonSpirit NPC.cs 60307-60316. */
    int32_t range;
    int32_t roll = 0;
    int32_t wall;
    int32_t cx;
    int32_t cy;
    int32_t slot = -1;
    int rc;
    tr_tick_vec2_t center;

    if (npc->life_max <= 100 || npc->type == 288 || npc->value <= 0.0f)
        return TR_TICK_OK;
    if (npc->target < 0 || npc->target >= 255)
        return TR_TICK_OK;
    if (!sim->world.hard_mode || !sim->world.npc_downed_plant_boss)
        return TR_TICK_OK;
    if (npc->target >= TR_TICK_SIM_PLAYER_CAP)
        return TR_TICK_OK;
    if ((sim->players[npc->target].zone1.value & (uint8_t)(1u << 0)) == 0)
        return TR_TICK_OK;
    range = 13;
    if (expert_mode(sim))
        range = 9;
    rc = roll_luck(sim, pl, range, 60314u, &roll);
    if (rc != TR_TICK_OK)
        return rc;
    if (roll != 0)
        return TR_TICK_OK;
    center.x = npc->position.x + (float)(npc->width / 2);
    center.y = npc->position.y + (float)(npc->height / 2);
    cx = tr_f32_to_i32(center.x);
    cy = tr_f32_to_i32(center.y);
    wall = tile_wall_at(sim, cx / 16, cy / 16);
    if (!wall_is_dungeon(sim, wall))
        return TR_TICK_OK;
    return tr_npc_new(sim, cx, cy, 288, 0, 0.0f, 0.0f, 0.0f, 0.0f, 255, &slot);
}

static int remix_king_slime(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                            tr_tick_player_t *pl)
{
    /* Remix King Slime spawn NPC.cs 60418. */
    int ready;
    int rc;

    if (!sim->world.remix_world || sim->world.npc_downed_slime_king)
        return TR_TICK_OK;
    if (!any_interactions(npc, sim->world.my_player))
        return TR_TICK_OK;
    rc = player_ready_king_slime(sim, &ready);
    if (rc != TR_TICK_OK)
        return rc;
    if (!ready || npc->type != 1 || any_npcs_type(sim, 50))
        return TR_TICK_OK;
    if (tr_rng_next_max(&sim->main_rand, 200, 60418u) != 0)
        return TR_TICK_OK;
    rc = tr_npc_spawn_on_player(sim, pl->who_am_i, 50);
    if (rc != TR_TICK_OK)
        return rc;
    return TR_TICK_OK;
}

static int drop_boss_potions_and_hearts(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t stack;
    int32_t num;
    int32_t num2;
    int32_t i;
    int rc;

    /* DoDeathEvents_DropBossPotionsAndHearts NPC.cs 60197-60243. */
    stack = tr_rng_next_range(&sim->main_rand, 5, 16, 60199u);
    num = 28;
    if (npc->type == 113)
        num = 188;
    else if (npc->type == 35)
        num = 188;
    else if (npc->type == 668)
        num = 188;
    else if (npc->type == 222)
        num = 1134;
    else if (npc->type == 657)
        num = 499;
    else if (npc->type > 113 && npc->type < 222)
        num = 499;
    else if (npc->type == 636)
        num = 499;
    else if (npc->type == 245 || npc->type == 262)
        num = 499;
    else if (npc->type == 370)
        num = 499;
    else if (npc->type == 395)
        num = 499;
    else if (npc->type == 439)
        num = 499;
    else if (npc->type == 398)
        num = 3544;
    rc = drop_item_npc_rect(sim, npc, num, stack);
    if (rc != TR_TICK_OK)
        return rc;
    num2 = tr_rng_next_max(&sim->main_rand, 5, 60229u) + 5;
    for (i = 0; i < num2; i++) {
        rc = drop_item_npc_rect(sim, npc, 58, 1);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (npc->type == 4)
        sim->world.npc_eo_c_killed_today = 1;
    else if (npc->type == 113)
        sim->world.npc_wo_f_killed_today = 1;
    if (sim->world.npc_eo_c_killed_today && sim->world.npc_wo_f_killed_today) {
        /* ResetBadgerHatTime NPC.cs 60190-60193 then item 5004. */
        sim->world.npc_eo_c_killed_today = 0;
        sim->world.npc_wo_f_killed_today = 0;
        rc = drop_item_npc_rect(sim, npc, 5004, 1);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static float rng_next_float(tr_tick_sim_t *sim, uint32_t site)
{
    /* Utils.NextFloat: (float)NextDouble. Utils.cs 754. */
    return (float)tr_rng_next_double(&sim->main_rand, site);
}

static tr_tick_vec2_t next_vector2_circular(tr_tick_sim_t *sim, float half_w,
                                            float half_h, uint32_t site)
{
    /* Utils.NextVector2Circular. Utils.cs 762-763. */
    float theta;
    float mag;
    tr_tick_vec2_t unit;

    theta = 0.0f + (float)3.14159265358979323846 * 2.0f * rng_next_float(sim, site);
    unit.x = (float)cos((double)theta) * half_w;
    unit.y = (float)sin((double)theta) * half_h;
    mag = rng_next_float(sim, site);
    unit.x *= mag;
    unit.y *= mag;
    return unit;
}

static int dust_dummy_perfect(tr_tick_sim_t *sim, float px, float py,
                              float vx, float vy)
{
    /* NewDustPerfect writes Main.dust[6000] after a culled NewDust.
     * Dust.cs 98-105. */
    tr_ck_field_t *f;
    tr_ck_value_t *arr;
    tr_ck_value_t *slot;
    tr_ck_value_t *v;

    f = ck_find_field(&sim->ck->bin_section[3], "Main.dust");
    if (!f || f->value.kind != TR_CK_KIND_ARRAY || f->value.n < 6001)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust missing NewDustPerfect Dust.cs 100");
    arr = &f->value;
    slot = &arr->u.seq.items[6000];
    if (slot->kind != TR_CK_KIND_OBJECT)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000] not an object");
    v = ck_obj_field(slot, "position");
    if (!v || v->kind != TR_CK_KIND_VEC2)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000].position");
    v->u.vec2.x = px;
    v->u.vec2.y = py;
    v = ck_obj_field(slot, "velocity");
    if (!v || v->kind != TR_CK_KIND_VEC2)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Main.dust[6000].velocity");
    v->u.vec2.x = vx;
    v->u.vec2.y = vy;
    return TR_TICK_OK;
}

enum { TR_DUST_DUMMY = 6000, TR_DUST_NEW_SITE = 161u };

static void ck_set_bool(tr_ck_value_t *obj, const char *name, int v)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);

    if (f && f->kind == TR_CK_KIND_BOOL)
        f->b = v ? 1u : 0u;
}

static void ck_set_i32(tr_ck_value_t *obj, const char *name, int32_t v)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);

    if (f && f->kind == TR_CK_KIND_I32)
        f->u.i32 = v;
}

static void ck_set_f32(tr_ck_value_t *obj, const char *name, float v)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);

    if (f && f->kind == TR_CK_KIND_F32)
        f->u.f32 = v;
}

static void ck_set_vec2(tr_ck_value_t *obj, const char *name, float x, float y)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);

    if (f && f->kind == TR_CK_KIND_VEC2) {
        f->u.vec2.x = x;
        f->u.vec2.y = y;
    }
}

static void ck_set_color(tr_ck_value_t *obj, const char *name, uint8_t r,
                         uint8_t g, uint8_t b, uint8_t a)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);

    if (f && f->kind == TR_CK_KIND_COLOR) {
        f->u.color.r = r;
        f->u.color.g = g;
        f->u.color.b = b;
        f->u.color.a = a;
    }
}

static void ck_set_rect(tr_ck_value_t *obj, const char *name, int32_t x,
                        int32_t y, int32_t w, int32_t h)
{
    tr_ck_value_t *f = ck_obj_field(obj, name);

    if (f && f->kind == TR_CK_KIND_RECT) {
        f->u.rect.x = x;
        f->u.rect.y = y;
        f->u.rect.w = w;
        f->u.rect.h = h;
    }
}

static tr_ck_value_t *dust_array_item(tr_tick_sim_t *sim, int32_t index)
{
    tr_ck_field_t *f;

    if (!sim->ck)
        return NULL;
    f = ck_find_field(&sim->ck->bin_section[TR_TICK_SEC_COLLECTIONS], "Main.dust");
    if (!f)
        f = ck_find_field(&sim->ck->bin_section[3], "Main.dust");
    if (!f || f->value.kind != TR_CK_KIND_ARRAY || !f->value.u.seq.items)
        return NULL;
    if (index < 0 || index >= f->value.n)
        return NULL;
    if (f->value.u.seq.items[index].kind != TR_CK_KIND_OBJECT)
        return NULL;
    return &f->value.u.seq.items[index];
}

static int dust_is_active(tr_ck_value_t *obj)
{
    tr_ck_value_t *f = ck_obj_field(obj, "active");

    return f && f->kind == TR_CK_KIND_BOOL && f->b;
}

static int dust_fill_slot(tr_tick_sim_t *sim, tr_ck_value_t *dust, int32_t index,
                          tr_tick_vec2_t pos, int32_t width, int32_t height,
                          int32_t type, float speed_x, float speed_y,
                          int32_t alpha, uint8_t cr, uint8_t cg, uint8_t cb,
                          uint8_t ca, float scale)
{
    /* Dust.NewDust Dust.cs 197-272. */
    int32_t num2 = width;
    int32_t num3 = height;
    int32_t num4;
    int32_t fx;
    int32_t fy;
    float vx;
    float vy;
    float sc;

    if (num2 < 5)
        num2 = 5;
    if (num3 < 5)
        num3 = 5;
    ck_set_f32(dust, "fadeIn", 0.0f);
    ck_set_bool(dust, "active", 1);
    ck_set_i32(dust, "type", type);
    ck_set_bool(dust, "noGravity", 0);
    ck_set_color(dust, "color", cr, cg, cb, ca);
    ck_set_i32(dust, "alpha", alpha);
    fx = tr_rng_next_max(&sim->main_rand, num2 - 4, TR_DUST_NEW_SITE);
    fy = tr_rng_next_max(&sim->main_rand, num3 - 4, TR_DUST_NEW_SITE);
    ck_set_vec2(dust, "position", pos.x + (float)fx + 4.0f,
                pos.y + (float)fy + 4.0f);
    vx = (float)tr_rng_next_range(&sim->main_rand, -20, 21, TR_DUST_NEW_SITE)
        * 0.1f + speed_x;
    vy = (float)tr_rng_next_range(&sim->main_rand, -20, 21, TR_DUST_NEW_SITE)
        * 0.1f + speed_y;
    ck_set_vec2(dust, "velocity", vx, vy);
    fy = 10 * tr_rng_next_max(&sim->main_rand, 3, TR_DUST_NEW_SITE);
    fx = 10 * type;
    num4 = type;
    while (num4 >= 100) {
        num4 -= 100;
        fx -= 1000;
        fy += 30;
    }
    ck_set_rect(dust, "frame", fx, fy, 8, 8);
    ck_set_bool(dust, "noLightEmittence", 0);
    ck_set_f32(dust, "rotation", 0.0f);
    sc = 1.0f
        + (float)tr_rng_next_range(&sim->main_rand, -20, 21, TR_DUST_NEW_SITE)
            * 0.01f;
    sc *= scale;
    ck_set_f32(dust, "scale", sc);
    ck_set_bool(dust, "noLight", 0);
    ck_set_bool(dust, "firstFrame", 1);
    ck_set_i32(dust, "dustIndex", index);
    /* Per-type tweaks. Dust.cs 235-270. */
    if (type == 228 || type == 279 || type == 269 || type == 135 || type == 6
        || type == 242 || type == 75 || type == 169 || type == 29
        || (type >= 59 && type <= 65) || type == 158 || type == 293 || type == 294
        || type == 295 || type == 296 || type == 297 || type == 298 || type == 302
        || type == 307 || type == 310) {
        vy = (float)tr_rng_next_range(&sim->main_rand, -10, 6, TR_DUST_NEW_SITE)
            * 0.1f;
        {
            tr_ck_value_t *vel = ck_obj_field(dust, "velocity");
            tr_ck_value_t *scf = ck_obj_field(dust, "scale");

            if (vel && vel->kind == TR_CK_KIND_VEC2) {
                vel->u.vec2.x *= 0.3f;
                vel->u.vec2.y = vy;
            }
            if (scf && scf->kind == TR_CK_KIND_F32)
                scf->u.f32 *= 0.7f;
        }
    }
    if (type == 127 || type == 187) {
        /* Dust.cs 241-244. */
        tr_ck_value_t *vel = ck_obj_field(dust, "velocity");
        tr_ck_value_t *scf = ck_obj_field(dust, "scale");

        if (vel && vel->kind == TR_CK_KIND_VEC2) {
            vel->u.vec2.x *= 0.3f;
            vel->u.vec2.y *= 0.3f;
        }
        if (scf && scf->kind == TR_CK_KIND_F32)
            scf->u.f32 *= 0.7f;
    }
    if (type == 308) {
        /* Dust.cs 246-249. */
        tr_ck_value_t *vel = ck_obj_field(dust, "velocity");

        if (vel && vel->kind == TR_CK_KIND_VEC2) {
            vel->u.vec2.x *= 0.5f;
            vel->u.vec2.y = vel->u.vec2.y * 0.5f + 1.0f;
        }
    }
    if (type == 33 || type == 52 || type == 266 || (type >= 98 && type <= 105)) {
        /* Dust.cs 251-255. */
        tr_ck_value_t *vel = ck_obj_field(dust, "velocity");

        ck_set_i32(dust, "alpha", 170);
        if (vel && vel->kind == TR_CK_KIND_VEC2) {
            vel->u.vec2.x *= 0.5f;
            vel->u.vec2.y = vel->u.vec2.y * 0.5f + 1.0f;
        }
    }
    if (type == 41)
        ck_set_vec2(dust, "velocity", 0.0f, 0.0f);
    if (type == 80)
        ck_set_i32(dust, "alpha", 50);
    if (type == 34 || type == 35 || type == 152) {
        /* Dust.cs 265-270. */
        tr_ck_value_t *vel = ck_obj_field(dust, "velocity");
        tr_ck_value_t *dpos = ck_obj_field(dust, "position");

        if (vel && vel->kind == TR_CK_KIND_VEC2) {
            vel->u.vec2.x *= 0.1f;
            vel->u.vec2.y *= 0.1f;
            vel->u.vec2.y = -0.5f;
        }
        if (type == 34 && dpos && dpos->kind == TR_CK_KIND_VEC2) {
            tr_vec2_t p;
            p.x = dpos->u.vec2.x;
            p.y = dpos->u.vec2.y - 8.0f;
            if (!tr_tick_wet_collision(sim, p, 4, 4))
                ck_set_bool(dust, "active", 0);
        }
    }
    return TR_TICK_OK;
}

static int dust_new(tr_tick_sim_t *sim, tr_tick_vec2_t pos, int32_t width,
                    int32_t height, int32_t type, float speed_x, float speed_y,
                    int32_t alpha, uint8_t cr, uint8_t cg, uint8_t cb, uint8_t ca,
                    float scale, int32_t *out_slot)
{
    /* Dust.NewDust Dust.cs 144-273. */
    int32_t i;
    int32_t maxd;
    tr_ck_value_t *dust;
    int rc;

    if (out_slot)
        *out_slot = TR_DUST_DUMMY;
    if (sim->world.game_menu || sim->world.game_paused || sim->world.world_gen_gen
        || sim->world.net_mode == 2)
        return TR_TICK_OK;
    if (!dust_on_screen(sim, pos))
        return TR_TICK_OK;
    maxd = sim->world.max_dust_to_draw;
    for (i = 0; i < TR_DUST_DUMMY; i++) {
        dust = dust_array_item(sim, i);
        if (!dust)
            break;
        if (dust_is_active(dust))
            continue;
        if (maxd > 0 && (double)i > (double)maxd * 0.9) {
            if (tr_rng_next_max(&sim->main_rand, 4, TR_DUST_NEW_SITE) != 0)
                return TR_TICK_OK;
        } else if (maxd > 0 && (double)i > (double)maxd * 0.8) {
            if (tr_rng_next_max(&sim->main_rand, 3, TR_DUST_NEW_SITE) != 0)
                return TR_TICK_OK;
        } else if (maxd > 0 && (double)i > (double)maxd * 0.7) {
            if (tr_rng_next_max(&sim->main_rand, 2, TR_DUST_NEW_SITE) == 0)
                return TR_TICK_OK;
        } else if (maxd > 0 && (double)i > (double)maxd * 0.6) {
            if (tr_rng_next_max(&sim->main_rand, 4, TR_DUST_NEW_SITE) == 0)
                return TR_TICK_OK;
        } else if (maxd > 0 && (double)i > (double)maxd * 0.5) {
            if (tr_rng_next_max(&sim->main_rand, 5, TR_DUST_NEW_SITE) == 0)
                return TR_TICK_OK;
        } else {
            sim->world.dust_d_count = 0.0f;
        }
        rc = dust_fill_slot(sim, dust, i, pos, width, height, type, speed_x,
                            speed_y, alpha, cr, cg, cb, ca, scale);
        if (rc != TR_TICK_OK)
            return rc;
        if (out_slot)
            *out_slot = i;
        return TR_TICK_OK;
    }
    return TR_TICK_OK;
}

static int dust_new_perfect(tr_tick_sim_t *sim, tr_tick_vec2_t pos, int32_t type,
                            float vx, float vy, int32_t alpha, uint8_t cr,
                            uint8_t cg, uint8_t cb, uint8_t ca, float scale)
{
    /* Dust.NewDustPerfect Dust.cs 98-105. */
    int32_t slot = TR_DUST_DUMMY;
    int rc;
    tr_ck_value_t *dust;

    rc = dust_new(sim, pos, 0, 0, type, 0.0f, 0.0f, alpha, cr, cg, cb, ca,
                  scale, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (slot == TR_DUST_DUMMY)
        return dust_dummy_perfect(sim, pos.x, pos.y, vx, vy);
    dust = dust_array_item(sim, slot);
    if (!dust)
        return dust_dummy_perfect(sim, pos.x, pos.y, vx, vy);
    ck_set_vec2(dust, "position", pos.x, pos.y);
    ck_set_vec2(dust, "velocity", vx, vy);
    return TR_TICK_OK;
}

static int nerdy_slime_effect(tr_tick_sim_t *sim, tr_tick_vec2_t pos,
                              tr_tick_vec2_t movement)
{
    /* Dedicated server skips SpawnParticlesDirect (ParticleOrchestrator.cs 59). */
    if (tr_tick_particle_server(sim))
        return TR_TICK_OK;
    int i;
    int rc;
    float last_vx = 0.0f;
    float last_vy = 0.0f;
    float scale;

    /* ParticleOrchestrator.NerdySlimeEffect ParticleOrchestrator.cs 370-376.
     * netMode 0 runs SpawnParticlesDirect. Off-screen NewDust returns 6000
     * before argument RNG; on-screen type 4 uses the common NewDust path. */
    for (i = 0; i < 60; i++) {
        tr_tick_vec2_t circ;
        float mag;

        circ = next_vector2_circular(sim, 6.0f, 6.0f, 374u);
        mag = rng_next_float(sim, 374u);
        last_vx = (movement.x * 0.75f + circ.x) * mag;
        last_vy = (movement.y * 0.75f + circ.y) * mag;
        scale = 0.6f + rng_next_float(sim, 374u) * 1.4f;
        rc = dust_new_perfect(sim, pos, 4, last_vx, last_vy, 175, 0, 80, 255,
                              100, scale);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

/* ParticleOrchestrator.CopperSlimeEffect ParticleOrchestrator.cs: 40 dust 43
 * around the position, Color.Lerp((183, 88, 25), White, NextFloat * 0.5),
 * fadeIn 1.5, a downward velocity flipped on Main.rand.Next(2) == 0,
 * noGravity. Off-screen dust lands in Main.dust[6000] as in C#. */
static int copper_slime_effect(tr_tick_sim_t *sim, tr_tick_vec2_t pos, tr_tick_vec2_t movement)
{
    int i;

    if (tr_tick_particle_server(sim))
        return TR_TICK_OK;
    for (i = 0; i < 40; i++) {
        tr_tick_vec2_t c1 = next_vector2_circular(sim, 20.0f, 20.0f, 0u);
        tr_tick_vec2_t c2 = next_vector2_circular(sim, 6.0f, 6.0f, 0u);
        float mag = rng_next_float(sim, 0u);
        float vx = (movement.x * 0.75f + c2.x) * mag;
        float vy = (movement.y * 0.75f + c2.y) * mag;
        float t = rng_next_float(sim, 0u) * 0.5f;
        float scale = 1.0f + rng_next_float(sim, 0u) * 1.4f;
        tr_tick_vec2_t p2;
        int32_t slot = TR_DUST_DUMMY;
        tr_ck_value_t *d;
        int rc;
        uint8_t cr, cg, cb;

        if (t < 0.0f) t = 0.0f;
        if (t > 1.0f) t = 1.0f;
        cr = (uint8_t)(int32_t)(183.0f + (255.0f - 183.0f) * t);
        cg = (uint8_t)(int32_t)(88.0f + (255.0f - 88.0f) * t);
        cb = (uint8_t)(int32_t)(25.0f + (255.0f - 25.0f) * t);
        p2.x = pos.x + c1.x;
        p2.y = pos.y + c1.y;
        rc = dust_new(sim, p2, 0, 0, 43, 0.0f, 0.0f, 26, cr, cg, cb, 255, scale, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        d = dust_array_item(sim, slot);
        if (!d)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "CopperSlimeEffect dust %d", (int)slot);
        ck_set_vec2(d, "position", p2.x, p2.y);
        ck_set_vec2(d, "velocity", vx, vy);
        ck_set_f32(d, "fadeIn", 1.5f);
        if (vy > 0.0f && tr_rng_next_max(&sim->main_rand, 2, 0u) == 0)
            ck_set_vec2(d, "velocity", vx, vy * -1.0f);
        ck_set_bool(d, "noGravity", 1);
    }
    return TR_TICK_OK;
}

/* NPC.TransformCopperSlime NPC.cs 12426-12447 (netMode 0), from the
 * dropped copper helmet (Item.cs 49883-49900). */
int tr_npc_transform_copper_slime(tr_tick_sim_t *sim, int32_t npc_index)
{
    tr_tick_npc_t *n;
    tr_tick_vec2_t vel, center, zero;
    int rc;

    if (sim->world.npc_unlocked_slime_copper_spawn || npc_index < 0 || npc_index >= 200
        || npc_index >= sim->npc_count)
        return TR_TICK_OK;
    n = &sim->npcs[npc_index];
    if (n->type < 0 || !tr_npc_sets_can_convert_into_copper_slime_town_npc(n->type))
        return TR_TICK_OK;
    sim->world.npc_unlocked_slime_copper_spawn = 1;
    vel = n->velocity;
    rc = tr_npc_transform(sim, n, 684);
    if (rc != TR_TICK_OK)
        return rc;
    n->net_update = 1;
    n->velocity = vel;
    /* BroadcastParticleSpawn(TownSlimeTransform, UniqueInfoPiece 1) loops
     * back on netMode 0 (ParticleOrchestrator.cs 34-38, 139-140, 339-349). */
    center.x = n->position.x + (float)(n->width / 2);
    center.y = n->position.y + (float)(n->height / 2);
    zero.x = 0.0f;
    zero.y = 0.0f;
    return copper_slime_effect(sim, center, zero);
}

static int violently_spawn_nerdy_slime(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t slot = -1;
    int32_t x;
    int32_t y;
    float dir;
    int rc;
    tr_tick_vec2_t center;
    tr_tick_vec2_t movement;

    /* ViolentlySpawnNerdySlime NPC.cs 60685-60697.
     * CheckAchievement_RealEstateAndTownSlimes is a no-op. */
    center.x = npc->position.x + (float)(npc->width / 2);
    center.y = npc->position.y + (float)(npc->height / 2);
    x = tr_f32_to_i32(center.x) - 10;
    y = tr_f32_to_i32(center.y);
    rc = tr_npc_new(sim, x, y, 670, 0, 0.0f, 0.0f, 0.0f, 0.0f, 255, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    if (slot < 0 || slot >= TR_TICK_SIM_NPC_CAP || slot >= 200)
        return TR_TICK_OK;
    /* NextFloatDirection Utils.cs 755. */
    dir = rng_next_float(sim, 60689u) * 2.0f - 1.0f;
    sim->npcs[slot].velocity.x = dir * 3.0f;
    sim->npcs[slot].velocity.y = -10.0f;
    sim->npcs[slot].net_update = 1;
    movement.x = sim->npcs[slot].velocity.x;
    movement.y = sim->npcs[slot].velocity.y;
    return nerdy_slime_effect(sim, center, movement);
}

int tr_npc_do_death_events(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                           tr_tick_player_t *pl)
{
    int rc;

    /* DoDeathEvents NPC.cs 60414-60683. */
    rc = advance_slime_rain(sim, npc, pl);
    if (rc != TR_TICK_OK)
        return rc;
    rc = summon_dungeon_spirit(sim, npc, pl);
    if (rc != TR_TICK_OK)
        return rc;
    rc = remix_king_slime(sim, npc, pl);
    if (rc != TR_TICK_OK)
        return rc;
    switch (npc->type) {
    case 4:
        /* NPC.cs 60616-60618. */
        set_event_flag_cleared(sim, &sim->world.npc_downed_boss1, 13);
        break;
    case 13:
    case 14:
    case 15:
    case 266:
        /* NPC.cs 60619-60628. */
        if (npc->boss) {
            if (!sim->world.npc_downed_boss2
                || tr_rng_next_max(&sim->main_rand, 2, 60624u) == 0)
                sim->world.world_gen_spawn_meteor = 1;
            set_event_flag_cleared(sim, &sim->world.npc_downed_boss2, 14);
        }
        break;
    case 35:
        /* NPC.cs 60630-60633. */
        if (npc->boss)
            set_event_flag_cleared(sim, &sim->world.npc_downed_boss3, 15);
        break;
    case 50:
        /* NPC.cs 60584-60596. */
        if (sim->world.slime_rain) {
            rc = tr_tick_time_stop_slime_rain(sim);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (sim->world.net_mode != 1
            && !sim->world.npc_unlocked_slime_blue_spawn) {
            sim->world.npc_unlocked_slime_blue_spawn = 1;
            rc = violently_spawn_nerdy_slime(sim, npc);
            if (rc != TR_TICK_OK)
                return rc;
        }
        set_event_flag_cleared(sim, &sim->world.npc_downed_slime_king, 11);
        break;
    case 125:
    case 126:
        /* The Twins. NPC.cs 60597-60602 (critters lane). */
        if (npc->boss) {
            set_event_flag_cleared(sim, &sim->world.npc_downed_mech_boss2, 17);
            sim->world.npc_downed_mech_boss_any = 1;
        }
        break;
    case 262:
        /* Plantera. NPC.cs 60603-60613 (critters lane); the first-kill
         * NewText is chat. */
        set_event_flag_cleared(sim, &sim->world.npc_downed_plant_boss, 12);
        break;
    case 245:
        /* Golem. NPC.cs 60537-60539 (critters lane). */
        set_event_flag_cleared(sim, &sim->world.npc_downed_golem_boss, 6);
        break;
    case 398:
        /* Moon Lord. NPC.cs 60580-60583 (critters lane). */
        set_event_flag_cleared(sim, &sim->world.npc_downed_moonlord, 10);
        sim->world.npc_lunar_apocalypse_is_up = 0;
        break;
    case 370:
        /* Duke Fishron. NPC.cs 60540-60542 (critters lane). */
        set_event_flag_cleared(sim, &sim->world.npc_downed_fishron, 7);
        break;
    case 657:
        /* Queen Slime. NPC.cs 60549-60551 (critters lane). */
        set_event_flag_cleared(sim, &sim->world.npc_downed_queen_slime, 24);
        break;
    case 412: case 413: case 414: case 415: case 416: case 417: case 418: case 419:
    case 518:
        rc = lunar_shield_drain(sim, npc, sim->world.npc_shield_strength_tower_solar, 517);
        if (rc != TR_TICK_OK)
            return rc;
        break;
    case 425: case 426: case 427: case 429:
        rc = lunar_shield_drain(sim, npc, sim->world.npc_shield_strength_tower_vortex, 422);
        if (rc != TR_TICK_OK)
            return rc;
        break;
    case 420: case 421: case 423: case 424:
        rc = lunar_shield_drain(sim, npc, sim->world.npc_shield_strength_tower_nebula, 507);
        if (rc != TR_TICK_OK)
            return rc;
        break;
    case 402: case 405: case 407: case 409: case 411:
        rc = lunar_shield_drain(sim, npc, sim->world.npc_shield_strength_tower_stardust, 493);
        if (rc != TR_TICK_OK)
            return rc;
        break;
    case 517:
    case 422:
    case 507:
    case 493:
        /* Pillar down. NPC.cs 60513-60536 (critters lane). */
        if (npc->type == 517) {
            sim->world.npc_downed_tower_solar = 1;
            sim->world.npc_tower_active_solar = 0;
        } else if (npc->type == 422) {
            sim->world.npc_downed_tower_vortex = 1;
            sim->world.npc_tower_active_vortex = 0;
        } else if (npc->type == 507) {
            sim->world.npc_downed_tower_nebula = 1;
            sim->world.npc_tower_active_nebula = 0;
        } else {
            sim->world.npc_downed_tower_stardust = 1;
            sim->world.npc_tower_active_stardust = 0;
        }
        update_lunar_apocalypse(sim);
        break;
    case 439:
        /* Lunatic Cultist. NPC.cs 60576-60579 (critters lane). */
        set_event_flag_cleared(sim, &sim->world.npc_downed_ancient_cultist, 9);
        rc = trigger_lunar_apocalypse(sim);
        if (rc != TR_TICK_OK)
            return rc;
        break;
    case 127:
        /* Skeletron Prime. NPC.cs 60634-60639 (critters lane). */
        if (npc->boss) {
            set_event_flag_cleared(sim, &sim->world.npc_downed_mech_boss3, 18);
            sim->world.npc_downed_mech_boss_any = 1;
        }
        break;
    case 134:
        /* The Destroyer. NPC.cs 60640-60645 (critters lane). */
        if (npc->boss) {
            set_event_flag_cleared(sim, &sim->world.npc_downed_mech_boss1, 16);
            sim->world.npc_downed_mech_boss_any = 1;
        }
        break;
    case 222:
        set_event_flag_cleared(sim, &sim->world.npc_downed_queen_bee, 8);
        break;
    case 668:
        set_event_flag_cleared(sim, &sim->world.npc_downed_deerclops, 25);
        break;
    case 22: {
        /* The Guide dying in lava summons the Wall of Flesh. NPC.cs 60553-60555. */
        tr_vec2_t pos;
        int lava;

        pos.x = npc->position.x;
        pos.y = npc->position.y;
        lava = tr_tick_lava_collision(sim, pos, npc->width, npc->height);
        if (lava < 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "Guide LavaCollision NPC.cs 60553");
        if (lava) {
            int rcw = tr_npc_spawn_wof(sim, npc->position.x, npc->position.y);

            if (rcw != TR_TICK_OK)
                return rcw;
        }
        break;
    }
    case 325:
        /* NPC.cs 60429-60431. */
        if (sim->world.pumpkin_moon)
            set_event_flag_cleared(sim, &sim->world.npc_downed_halloween_tree, 4);
        break;
    case 327:
        /* Pumpking. NPC.cs 60425-60427 (critters lane). */
        if (sim->world.pumpkin_moon)
            set_event_flag_cleared(sim, &sim->world.npc_downed_halloween_king, 5);
        break;
    case 344:
        /* Everscream. NPC.cs 60433-60435 (critters lane). */
        if (sim->world.snow_moon)
            set_event_flag_cleared(sim, &sim->world.npc_downed_christmas_tree, 21);
        break;
    case 346:
        /* Santa-NK1. NPC.cs 60441-60443 (critters lane). */
        if (sim->world.snow_moon)
            set_event_flag_cleared(sim, &sim->world.npc_downed_christmas_santank, 22);
        break;
    case 345:
        /* NPC.cs 60437-60439. */
        if (sim->world.snow_moon)
            set_event_flag_cleared(sim, &sim->world.npc_downed_christmas_ice_queen,
                                   20);
        break;
    case 636:
        /* NPC.cs 60543-60544. */
        set_event_flag_cleared(sim, &sim->world.npc_downed_empress_of_light, 23);
        break;
    case 113:
        /* NPC.cs 60646-60661. */
        if (sim->world.net_mode != 1) {
            rc = create_brick_box(sim, npc);
            if (rc != TR_TICK_OK)
                return rc;
            rc = start_hardmode_on_wof(sim);
            if (rc != TR_TICK_OK)
                return rc;
        }
        break;
    case 552:
    case 553:
    case 554:
    case 555: case 556: case 557: case 558: case 559: case 560: case 561:
    case 562: case 563: case 564: case 565: case 568: case 569: case 570:
    case 571: case 572: case 573: case 574: case 575: case 576: case 577:
    case 578: {
        /* Old One's Army deaths. NPC.cs 60445-60478. */
        int drop = 0;

        if (npc->type <= 554) {
            if (!sim->world.dd2_event_ongoing)
                break;
            rc = tr_dd2_announce_goblin_death(sim, npc);
            if (rc != TR_TICK_OK)
                return rc;
        }
        rc = tr_dd2_should_drop_crystals(sim, &drop);
        if (rc != TR_TICK_OK)
            return rc;
        if (drop) {
            rc = drop_item_npc_rect(sim, npc, 3822, 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
        break;
    }
    case 614: {
        /* Explosive Bunny leaves an explosion blast. Projectile.NewProjectile
         * passes ai[0]=-2, ai[1]=releaseOwner+1. NPC.cs 60556-60563. */
        int32_t dmg = 175;
        int32_t ps;

        if (npc->spawned_from_statue)
            dmg = 0;
        rc = tr_projectile_new(sim,
                               npc->position.x + (float)(npc->width / 2),
                               npc->position.y + (float)(npc->height / 2),
                               0.0f, 0.0f, 281, dmg, 0.0f, sim->world.my_player,
                               -2.0f, (float)npc->release_owner + 1.0f, 0.0f, &ps);
        if (rc != TR_TICK_OK)
            return rc;
        break;
    }
    case 109:
        /* Clown. NPC.cs 60564-60570. */
        sim->world.npc_downed_clown = 1;
        break;
    case 216: {
        /* Pirate Captain leaves the Pirate's Curse. NPC.SpawnBoss
         * NPC.cs 65168-65200 (no chat text for 662). */
        int32_t bs = 200;

        rc = tr_npc_new(sim, tr_f32_to_i32(npc->position.x),
                        tr_f32_to_i32(npc->position.y), 662, 1, 0.0f, 0.0f, 0.0f,
                        0.0f, 255, &bs);
        if (rc != TR_TICK_OK)
            return rc;
        if (bs >= 0 && bs < 200 && bs < sim->npc_count) {
            sim->npcs[bs].target = npc->target;
            sim->npcs[bs].time_left *= 20;
        }
        break;
    }
    case 661: {
        /* Empress Butterfly summons the Empress of Light. GetWereThereAnyInteractions
         * NPC.cs 60909-60915 (realLife >= 0 reads the host slot). NPC.cs 60663-60671. */
        const tr_tick_npc_t *src = npc;
        tr_tick_vec2_t off;
        int32_t bs = 200;
        int32_t vx;
        int32_t vy;

        if (sim->world.net_mode == 1)
            break;
        if (npc->real_life >= 0) {
            if (npc->real_life >= TR_TICK_SIM_NPC_CAP)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented realLife butterfly NPC.cs 60911");
            src = &sim->npcs[npc->real_life];
        }
        if (!any_interactions(src, sim->world.my_player))
            break;
        if (any_npcs_type(sim, 636))
            break;
        off = next_vector2_circular(sim, 50.0f, 50.0f, 60667u);
        vx = tr_f32_to_i32(npc->position.x + (float)(npc->width / 2) + off.x);
        vy = tr_f32_to_i32(npc->position.y + (float)(npc->height / 2) - 200.0f
                           + off.y);
        rc = tr_npc_new(sim, vx, vy, 636, 1, 0.0f, 0.0f, 0.0f, 0.0f,
                        pl->who_am_i, &bs);
        if (rc != TR_TICK_OK)
            return rc;
        if (bs >= 0 && bs < 200 && bs < sim->npc_count) {
            sim->npcs[bs].target = pl->who_am_i;
            sim->npcs[bs].time_left *= 20;
        }
        break;
    }
    default:
        /* Types with no case (Blue Slime 1) fall through. NPC.cs 60421. */
        break;
    }
    if (npc->boss) {
        rc = drop_boss_potions_and_hearts(sim, npc);
        if (rc != TR_TICK_OK)
            return rc;
        /* DoDeathEvents_CelebrateBossDeath NPC.cs 60246 is NewText. */
    }
    return TR_TICK_OK;
}

