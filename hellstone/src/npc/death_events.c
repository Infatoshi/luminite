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
 * Integrator keeps one copy of those symbols. WorldGen.StartHardmode stays
 * fail-closed. */

#include "terraria/npc/npc.h"

#include "terraria/item/item.h"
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
    /* Main.expertMode Main.cs 2661-2672. Classic fixtures: false. */
    if (sim->world.get_good_world)
        return 1;
    if (sim->world.override_for_expert_mode)
        return 1;
    return 0;
}

static int master_mode(const tr_tick_sim_t *sim)
{
    /* Main.masterMode. Classic fixtures: false. */
    if (sim->world.override_for_master_mode)
        return 1;
    return 0;
}

static tr_ck_value_t *ck_obj_field(tr_ck_value_t *obj, const char *name)
{
    int32_t i;

    if (!obj || obj->kind != TR_CK_KIND_OBJECT || !name)
        return NULL;
    for (i = 0; i < obj->n; i++) {
        if (obj->u.object.names[i] && strcmp(obj->u.object.names[i], name) == 0)
            return &obj->u.object.fields[i];
    }
    return NULL;
}

static tr_ck_field_t *ck_find_field(tr_ck_section_t *sec, const char *name)
{
    int32_t i;

    if (!sec || !name)
        return NULL;
    for (i = 0; i < sec->field_count; i++) {
        if (sec->fields[i].name && strcmp(sec->fields[i].name, name) == 0)
            return &sec->fields[i];
    }
    return NULL;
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
    }
}

static int roll_luck(tr_tick_sim_t *sim, const tr_tick_player_t *pl,
                     int32_t range, uint32_t site, int32_t *out)
{
    /* Player.RollLuck Player.cs 15501-15509. luck==0 is Next(range). */
    if (pl->luck != 0.0f)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented RollLuck luck Player.cs 15503");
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

    x = tr_f32_to_i32(npc->position.x + (float)npc->width / 2.0f);
    y = tr_f32_to_i32(npc->position.y + (float)npc->height / 2.0f);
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
    /* Conditions.cs. Unreached true-arms stay fail-closed. */
    if (strcmp(cls, "Conditions.HalloweenWeapons") == 0
        || strcmp(cls, "Conditions.JungleKeyCondition") == 0
        || strcmp(cls, "Conditions.CorruptKeyCondition") == 0
        || strcmp(cls, "Conditions.CrimsonKeyCondition") == 0
        || strcmp(cls, "Conditions.HallowKeyCondition") == 0
        || strcmp(cls, "Conditions.FrozenKeyCondition") == 0
        || strcmp(cls, "Conditions.DesertKeyCondition") == 0
        || strcmp(cls, "Conditions.HalloweenGoodieBagDrop") == 0
        || strcmp(cls, "Conditions.XmasPresentDrop") == 0
        || strcmp(cls, "Conditions.LivingFlames") == 0
        || strcmp(cls, "Conditions.PirateMap") == 0
        || strcmp(cls, "Conditions.YoyoCascade") == 0
        || strcmp(cls, "Conditions.YoyosAmarok") == 0
        || strcmp(cls, "Conditions.YoyosYelets") == 0
        || strcmp(cls, "Conditions.YoyosKraken") == 0
        || strcmp(cls, "Conditions.YoyosHelFire") == 0) {
        if (sim->world.halloween && strcmp(cls, "Conditions.HalloweenWeapons") == 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented HalloweenWeapons CanDrop Conditions.cs 447");
        if (sim->world.halloween && strcmp(cls, "Conditions.HalloweenGoodieBagDrop") == 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented HalloweenGoodieBag CanDrop Conditions.cs 500");
        if (sim->world.x_mas && strcmp(cls, "Conditions.XmasPresentDrop") == 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented XmasPresent CanDrop Conditions.cs 514");
        if (sim->world.hard_mode)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented hardMode drop condition %s Conditions.cs",
                                    cls);
        *can = 0;
        return TR_TICK_OK;
    }
    if (strcmp(cls, "Conditions.SoulOfLight") == 0
        || strcmp(cls, "Conditions.SoulOfNight") == 0) {
        /* SoulOfWhateverConditionCanDrop Conditions.cs 804-830. */
        if (npc->boss || tr_npc_sets_cannot_drop_souls(npc->type)) {
            *can = 0;
            return TR_TICK_OK;
        }
        if (sim->world.remix_world)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented remix SoulOfWhatever Conditions.cs 822");
        if (!sim->world.hard_mode || npc->life_max <= 1 || npc->friendly
            || npc->value < 1.0f) {
            *can = 0;
            return TR_TICK_OK;
        }
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented SoulOfWhatever CanDrop Conditions.cs 821");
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
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented WoFKilledToday NPC.cs 60237");
    if (sim->world.npc_eo_c_killed_today && npc->type == 113)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented BadgerHat drop NPC.cs 60239");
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

static int nerdy_slime_effect(tr_tick_sim_t *sim, tr_tick_vec2_t pos,
                              tr_tick_vec2_t movement)
{
    int i;
    int rc;
    float last_vx = 0.0f;
    float last_vy = 0.0f;

    /* ParticleOrchestrator.NerdySlimeEffect ParticleOrchestrator.cs 370-376.
     * netMode 0 runs SpawnParticlesDirect. Dust.NewDust is screen-culled
     * (10x10 at Center) so only argument RNG and the dummy slot remain. */
    if (dust_on_screen(sim, pos))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented NerdySlimeEffect Dust on-screen ParticleOrchestrator.cs 374");
    for (i = 0; i < 60; i++) {
        tr_tick_vec2_t circ;
        float mag;

        circ = next_vector2_circular(sim, 6.0f, 6.0f, 374u);
        mag = rng_next_float(sim, 374u);
        last_vx = (movement.x * 0.75f + circ.x) * mag;
        last_vy = (movement.y * 0.75f + circ.y) * mag;
        (void)rng_next_float(sim, 374u);
        rc = dust_dummy_perfect(sim, pos.x, pos.y, last_vx, last_vy);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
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
    (void)pl;
    /* DoDeathEvents_AdvanceSlimeRain NPC.cs 60319. */
    if (sim->world.slime_rain)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented slimeRain DoDeathEvents NPC.cs 60321");
    /* DoDeathEvents_SummonDungeonSpirit NPC.cs 60307. */
    if (npc->life_max > 100 && npc->type != 288 && npc->value > 0.0f
        && npc->target >= 0 && npc->target < 255 && sim->world.hard_mode
        && sim->world.npc_downed_plant_boss
        && npc->target < TR_TICK_SIM_PLAYER_CAP
        && (sim->players[npc->target].zone1.value & (uint8_t)(1u << 0)))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented hardMode DungeonSpirit NPC.cs 60309");
    /* Remix King Slime spawn NPC.cs 60418. Type 1 only, with Next(200). */
    if (sim->world.remix_world && !sim->world.npc_downed_slime_king
        && npc->type == 1)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented remix DoDeathEvents NPC.cs 60418");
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
        /* NPC.cs 60584-60596. slimeRain already fail-closed above. */
        if (sim->world.net_mode != 1
            && !sim->world.npc_unlocked_slime_blue_spawn) {
            sim->world.npc_unlocked_slime_blue_spawn = 1;
            rc = violently_spawn_nerdy_slime(sim, npc);
            if (rc != TR_TICK_OK)
                return rc;
        }
        set_event_flag_cleared(sim, &sim->world.npc_downed_slime_king, 11);
        break;
    case 222:
        set_event_flag_cleared(sim, &sim->world.npc_downed_queen_bee, 8);
        break;
    case 668:
        set_event_flag_cleared(sim, &sim->world.npc_downed_deerclops, 25);
        break;
    case 325:
        /* NPC.cs 60429-60431. */
        if (sim->world.pumpkin_moon)
            set_event_flag_cleared(sim, &sim->world.npc_downed_halloween_tree, 4);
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
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented WorldGen.StartHardmode NPC.cs 60652");
    default:
        /* Unreached switch arms stay fail-closed. Types with no case
         * (Blue Slime 1) fall through. */
        if (npc->type == 216 || npc->type == 327
            || npc->type == 344 || npc->type == 346
            || npc->type == 245 || npc->type == 370
            || npc->type == 657 || npc->type == 109 || npc->type == 439
            || npc->type == 398 || npc->type == 125 || npc->type == 126
            || npc->type == 262 || npc->type == 127 || npc->type == 134
            || npc->type == 661)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented DoDeathEvents type=%d NPC.cs 60421",
                                    (int)npc->type);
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

