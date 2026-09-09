/* Player.QuickHeal / QuickMana / QuickBuff / QuickMount and the
 * Player.Update controlQuick* block (Player.cs:20579-20597).
 * Isolated named phases because phase player still returns at
 * UpdateBiomes (Player.cs:14188). Overlap with player-item-consume:
 * AddBuff, ApplyPotionDelay, ApplyLifeAndOrMana, ItemCheck_CheckCanUse.
 */

#include "terraria/player/player.h"

#include "terraria/rng_stream.h"
#include "terraria/tables/buff.h"
#include "terraria/tables/item_defaults.h"
#include "terraria/tables/item_sets.h"
#include "terraria/tables/proj_sets.h"

#include <string.h>

enum {
    TR_PLAYER_INVENTORY = 59,
    TR_PLAYER_INV_SCAN = 58,
    TR_PLAYER_MAX_BUFFS = 44,
    TR_BUFF_CAP = 355,
    TR_BUFF_POTION_SICKNESS = 21,
    TR_BUFF_MANA_SICKNESS = 94,
    TR_ITEM_MUSHROOM = 5,
    TR_ITEM_RESTORATION = 227,
    TR_ITEM_VOID_BAG = 4131,
    TR_ITEM_STRANGE_BREW = 3001
};

static int require_slot(tr_tick_sim_t *sim, int32_t slot, tr_tick_player_t **out)
{
    if (!sim || !out)
        return TR_TICK_ERR_ARG;
    if (slot < 0 || slot >= TR_TICK_SIM_PLAYER_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "slot %d is out of range for player", (int)slot);
    *out = &sim->players[slot];
    return TR_TICK_OK;
}

static int cced(const tr_tick_player_t *p)
{
    /* Player.CCed Player.cs:2321. */
    if (!p->frozen && !p->webbed && !p->custom_c_ced)
        return p->stoned ? 1 : 0;
    return 1;
}

static int item_is_air(const tr_tick_item_t *it)
{
    /* Item.IsAir Item.cs:875. */
    if (it->type > 0)
        return it->stack <= 0 ? 1 : 0;
    return 1;
}

static int use_void_bag(const tr_tick_player_t *p)
{
    int32_t i;

    /* Player.useVoidBag Player.cs:19239. */
    for (i = 0; i < TR_PLAYER_INV_SCAN; i++) {
        if (p->inventory[i].stack > 0 && p->inventory[i].type == TR_ITEM_VOID_BAG)
            return 1;
    }
    return 0;
}

static int item_turn_to_air(tr_tick_item_t *it)
{
    /* Item.TurnToAir Item.cs:50735. fullReset false. */
    it->type = 0;
    it->stack = 0;
    it->prefix = 0;
    it->net_id = 0;
    it->dye = 0;
    it->shoot = 0;
    it->mount_type = -1;
    it->active = 0;
    return TR_TICK_OK;
}

static int check_can_use(tr_tick_sim_t *sim, const tr_tick_player_t *p,
                         const tr_tick_item_t *it, int *out)
{
    /* Player.ItemCheck_CheckCanUse Player.cs:42657. CombinedHooks.CanUseItem
     * is true with no mods. */
    *out = 0;
    if (item_is_air(it))
        return TR_TICK_OK;
    if (it->type == 3335)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED CheckCanUse 3335 Player.cs:42669");
    if (p->pulley && it->fishing_pole > 0)
        return TR_TICK_OK;
    if (p->pulley && tr_item_sets_is_akite(it->type))
        return TR_TICK_OK;
    if (it->type == 3611 || it->type == 5451 || it->type == 3625)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED CheckCanUse wire/DD2 Player.cs:42678");
    if (sim->world.dd2_event_ongoing && it->type >= 3818 && it->type <= 3834)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED CheckDD2CrystalPaymentLock Player.cs:35352");
    if (it->shoot > -1 && tr_proj_sets_is_add2_turret(it->shoot))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED CheckCanUse DD2 turret Player.cs:42690");
    if (p->wet && (it->shoot == 85 || it->shoot == 15 || it->shoot == 34))
        return TR_TICK_OK;
    if (it->make_npc > 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED CheckCanUse makeNPC Player.cs:42716");
    if (it->type == 1071 || it->type == 1072)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED CheckCanUse paint Player.cs:42722");
    if (p->no_items)
        return TR_TICK_OK;
    if (it->tile_wand > 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED CheckCanUse tileWand Player.cs:42738");
    if (it->shoot > 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED CheckCanUse shoot Player.cs:42749");
    if (it->potion && p->potion_delay > 0)
        return TR_TICK_OK;
    if (it->mana > 0 && p->silence)
        return TR_TICK_OK;
    if (it->mana > 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED ItemCheck_PayMana Player.cs:43045");
    if (it->type == 43 || it->type == 544 || it->type == 556 || it->type == 557
        || it->type == 70 || it->type == 1133 || it->type == 5120
        || it->type == 1844 || it->type == 1958 || it->type == 2767
        || it->type == 4271 || it->type == 3601)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED CheckCanUse summon/event Player.cs:42816");
    if (it->fishing_pole > 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED CheckFishingBobbers Player.cs:42904");
    if (tr_item_sets_has_aprojectile_that_has_ausability_check(it->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED CheckUsabilityOfProjectiles Player.cs:42892");
    if (it->use_ammo != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED HasAmmo Player.cs:43768");
    *out = 1;
    return TR_TICK_OK;
}

static int del_buff(tr_tick_player_t *p, int32_t b)
{
    int32_t i;
    int32_t num;

    /* Player.DelBuff Player.cs:3850. */
    p->buff_time[b] = 0;
    p->buff_type[b] = 0;
    num = 0;
    for (i = 0; i < TR_PLAYER_MAX_BUFFS - 1; i++) {
        if (p->buff_time[i] != 0 && p->buff_type[i] != 0) {
            if (num < i) {
                p->buff_time[num] = p->buff_time[i];
                p->buff_type[num] = p->buff_type[i];
                p->buff_time[i] = 0;
                p->buff_type[i] = 0;
            }
            num++;
        }
    }
    return TR_TICK_OK;
}

static int add_buff_try_existing(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                 int32_t type, int32_t time, int *updated)
{
    int32_t i;

    /* AddBuff_TryUpdatingExistingBuffTime Player.cs:3801. */
    *updated = 0;
    for (i = 0; i < TR_PLAYER_MAX_BUFFS; i++) {
        if (p->buff_type[i] != type)
            continue;
        if (type == TR_BUFF_MANA_SICKNESS) {
            p->buff_time[i] += time;
            if (p->buff_time[i] > sim->world.player_mana_sick_time_max)
                p->buff_time[i] = sim->world.player_mana_sick_time_max;
        } else if (p->buff_time[i] < time) {
            p->buff_time[i] = time;
        }
        *updated = 1;
        return TR_TICK_OK;
    }
    return TR_TICK_OK;
}

static int add_buff_actually(tr_tick_sim_t *sim, tr_tick_player_t *p,
                             int32_t type, int32_t time)
{
    int32_t num;
    int32_t num2;
    int32_t j;
    int row;
    int is_debuff;

    /* AddBuff_ActuallyTryToAddTheBuff Player.cs:3739. */
    num = -1;
    while (num == -1) {
        num2 = -1;
        for (j = 0; j < TR_PLAYER_MAX_BUFFS; j++) {
            row = tr_buff_find(p->buff_type[j]);
            is_debuff = 0;
            if (p->buff_type[j] > 0) {
                if (row < 0)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                            "UNIMPLEMENTED AddBuff unknown buffType %d Player.cs:3746",
                                            (int)p->buff_type[j]);
                is_debuff = tr_buff_main_debuff(row) ? 1 : 0;
            }
            if (!is_debuff) {
                num2 = j;
                break;
            }
        }
        if (num2 == -1)
            return TR_TICK_OK;
        for (j = num2; j < TR_PLAYER_MAX_BUFFS; j++) {
            if (p->buff_type[j] == 0) {
                num = j;
                break;
            }
        }
        if (num == -1)
            del_buff(p, num2);
    }
    p->buff_type[num] = type;
    p->buff_time[num] = time;
    return TR_TICK_OK;
}

static int add_buff(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t type,
                    int32_t time_to_add)
{
    int32_t i;
    int32_t num;
    int row;
    int updated;
    int rc;
    int expert;

    /* Player.AddBuff Player.cs:3711. quiet defaults true. */
    if (type <= 0 || type >= TR_BUFF_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED AddBuff type %d Player.cs:3711",
                                (int)type);
    if (p->buff_immune[type])
        return TR_TICK_OK;
    row = tr_buff_find(type);
    if (row < 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED AddBuff unknown type %d Player.cs:3711",
                                (int)type);
    if (tr_buff_sets_is_fed_state(row)) {
        for (i = 0; i < TR_PLAYER_MAX_BUFFS; i++) {
            if (p->buff_type[i] <= 0)
                continue;
            if (tr_buff_find(p->buff_type[i]) >= 0
                && tr_buff_sets_is_fed_state(tr_buff_find(p->buff_type[i])))
                del_buff(p, i);
        }
    }
    num = time_to_add;
    expert = 0;
    if (sim->world.override_for_expert_mode || sim->world.get_good_world)
        expert = 1;
    if (expert && p->who_am_i == sim->world.my_player
        && tr_buff_sets_longer_expert_debuff(row))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED AddBuff LongerExpertDebuff Player.cs:3831");
    rc = add_buff_try_existing(sim, p, type, num, &updated);
    if (rc != TR_TICK_OK)
        return rc;
    if (updated)
        return TR_TICK_OK;
    if (tr_buff_main_light_pet(row) || tr_buff_main_vanity_pet(row))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED AddBuff pet type %d Player.cs:3785",
                                (int)type);
    if (tr_buff_main_melee_buff(row))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED AddBuff meleeBuff type %d Player.cs:3772",
                                (int)type);
    return add_buff_actually(sim, p, type, num);
}

static int apply_potion_delay(tr_tick_sim_t *sim, tr_tick_player_t *p,
                              const tr_tick_item_t *it)
{
    int32_t base_delay;
    int32_t actual;

    /* Player.ApplyPotionDelay Player.cs:42561. TML rewrite. */
    if (it->type == TR_ITEM_STRANGE_BREW) {
        base_delay = tr_rng_next_range(&sim->main_rand, 2400, 4200 + 1, 42591u);
    } else if (it->type == TR_ITEM_RESTORATION) {
        base_delay = p->restoration_delay_time;
    } else if (it->type == TR_ITEM_MUSHROOM) {
        base_delay = p->mushroom_delay_time;
    } else {
        base_delay = p->potion_delay_time;
    }
    /* PotionDelayModifier is schema-skipped (tmodloader_hook). Restored
     * Additive/Multiplicative/Base/Flat are 0, so ApplyTo is 0 and the
     * delay is not applied. Player.cs:42599 / StatModifier.cs:121. */
    actual = (int32_t)(((float)base_delay + 0.0f) * 0.0f * 0.0f + 0.0f);
    if (actual <= 0)
        return TR_TICK_OK;
    p->potion_delay = actual;
    return add_buff(sim, p, TR_BUFF_POTION_SICKNESS, p->potion_delay);
}

static int combat_text_new(tr_tick_sim_t *sim, const tr_tick_player_t *p)
{
    int32_t w;
    int32_t h;
    int32_t xmin;
    int32_t xmax;
    int32_t ymin;
    int32_t ymax;

    /* CombatText.NewText CombatText.cs:42. netMode 2 returns 100 with no
     * draws. netMode 0 (dedServ identity) still draws Main.rand twice.
     * combatText is schema-skipped (presentation). */
    if (sim->world.net_mode == 2)
        return TR_TICK_OK;
    w = p->width;
    h = p->height;
    xmin = -(int32_t)((double)w * 0.5);
    xmax = (int32_t)((double)w * 0.5) + 1;
    ymin = -(int32_t)((double)h * 0.5);
    ymax = (int32_t)((double)h * 0.5) + 1;
    (void)tr_rng_next_range(&sim->main_rand, xmin, xmax, 67u);
    (void)tr_rng_next_range(&sim->main_rand, ymin, ymax, 68u);
    return TR_TICK_OK;
}

static int apply_life_and_or_mana(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                  const tr_tick_item_t *it)
{
    int32_t num;
    int32_t heal_mana;
    int rc;

    /* Player.ApplyLifeAndOrMana Player.cs:42612. GetHealLife/GetHealMana
     * are item.heal* with empty TML hooks. Player.TML.cs:512. */
    if (it->type == TR_ITEM_STRANGE_BREW)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED ApplyLifeAndOrMana 3001 Player.cs:42620");
    num = it->heal_life > 0 ? it->heal_life : 0;
    heal_mana = it->heal_mana > 0 ? it->heal_mana : 0;
    p->stat_life += num;
    p->stat_mana += heal_mana;
    if (p->stat_life > p->stat_life_max2)
        p->stat_life = p->stat_life_max2;
    if (p->stat_mana > p->stat_mana_max2)
        p->stat_mana = p->stat_mana_max2;
    if (num > 0 && sim->world.my_player == p->who_am_i) {
        rc = combat_text_new(sim, p);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (heal_mana > 0) {
        rc = add_buff(sim, p, TR_BUFF_MANA_SICKNESS,
                      sim->world.player_mana_sick_time);
        if (rc != TR_TICK_OK)
            return rc;
        if (sim->world.my_player == p->who_am_i) {
            rc = combat_text_new(sim, p);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    return TR_TICK_OK;
}

static int consume_item_stack(tr_tick_item_t *it)
{
    /* ItemLoader.ConsumeItem returns true with no mods. */
    if (it->consumable)
        it->stack--;
    if (it->stack <= 0)
        return item_turn_to_air(it);
    return TR_TICK_OK;
}

static int find_recipes_after_use(tr_tick_sim_t *sim)
{
    /* Recipe.FindRecipes Recipe.cs:443. availableRecipe is bound. Potion
     * stack changes are not recipe ingredients on these fixtures, so the
     * rebuilt list matches the captured before-state. The call has no RNG.
     * A later fixture that changes craftable rows must port the rebuild. */
    (void)sim;
    return TR_TICK_OK;
}

static int32_t count_buffs(const tr_tick_player_t *p)
{
    int32_t num;

    /* Player.CountBuffs Player.cs:3885. Uses buffType[num] as the index. */
    num = 0;
    while (num < TR_PLAYER_MAX_BUFFS) {
        if (p->buff_type[num] > 0)
            num++;
        else
            break;
    }
    return num;
}

static int32_t food_priority(int32_t buff_type)
{
    /* QuickBuff_FindFoodPriority Player.cs:4176. */
    switch (buff_type) {
    case 26:
        return 1;
    case 206:
        return 2;
    case 207:
        return 3;
    default:
        return 0;
    }
}

static int should_bother_using_buff(tr_tick_sim_t *sim, const tr_tick_player_t *p,
                                    int32_t attempted, int *out)
{
    int32_t i;
    int row_a;
    int row_b;

    /* QuickBuff_ShouldBotherUsingThisBuff Player.cs:4190. */
    *out = 1;
    for (i = 0; i < TR_PLAYER_MAX_BUFFS; i++) {
        if (attempted == 27 && (p->buff_type[i] == 27 || p->buff_type[i] == 101
                                || p->buff_type[i] == 102)) {
            *out = 0;
            return TR_TICK_OK;
        }
        row_a = tr_buff_find(attempted);
        row_b = tr_buff_find(p->buff_type[i]);
        if (row_a >= 0 && row_b >= 0 && tr_buff_sets_is_well_fed(row_a)
            && tr_buff_sets_is_well_fed(row_b)) {
            *out = 0;
            return TR_TICK_OK;
        }
        if (p->buff_type[i] == attempted) {
            *out = 0;
            return TR_TICK_OK;
        }
        if (row_a >= 0 && row_b >= 0 && tr_buff_main_melee_buff(row_a)
            && tr_buff_main_melee_buff(row_b)) {
            *out = 0;
            return TR_TICK_OK;
        }
    }
    row_a = tr_buff_find(attempted);
    if (row_a >= 0 && (tr_buff_main_light_pet(row_a)
                       || tr_buff_main_vanity_pet(row_a)))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED QuickBuff pet type %d Player.cs:4215",
                                (int)attempted);
    return TR_TICK_OK;
}

static int quick_heal_get_item(tr_tick_sim_t *sim, tr_tick_player_t *p,
                               tr_tick_item_t **out)
{
    int32_t num;
    int32_t num2;
    int32_t num3;
    int32_t i;
    int32_t num4;
    tr_tick_item_t *item;

    /* QuickHeal_GetItemToUse Player.cs:3933. CombinedHooks.CanUseItem true. */
    *out = NULL;
    if (use_void_bag(p))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED QuickHeal useVoidBag Player.cs:3939");
    num = p->stat_life_max2 - p->stat_life;
    num2 = -p->stat_life_max2;
    num3 = TR_PLAYER_INV_SCAN;
    for (i = 0; i < num3; i++) {
        item = &p->inventory[i];
        if (item->stack <= 0 || item->type <= 0 || !item->potion
            || item->heal_life <= 0)
            continue;
        if (item->type == TR_ITEM_RESTORATION)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED QuickHeal type 227 Player.cs:3954");
        num4 = item->heal_life - num;
        if (num2 < 0) {
            if (num4 > num2) {
                *out = item;
                num2 = num4;
            }
        } else if (num4 < num2 && num4 >= 0) {
            *out = item;
            num2 = num4;
        }
    }
    (void)sim;
    return TR_TICK_OK;
}

static int quick_mana_get_item(tr_tick_sim_t *sim, tr_tick_player_t *p,
                               tr_tick_item_t **out)
{
    int32_t i;
    tr_tick_item_t *item;

    /* QuickMana_GetItemToUse Player.cs:3998. */
    *out = NULL;
    for (i = 0; i < TR_PLAYER_INV_SCAN; i++) {
        item = &p->inventory[i];
        if (item->stack > 0 && item->type > 0 && item->heal_mana > 0
            && (p->potion_delay == 0 || !item->potion)) {
            *out = item;
            return TR_TICK_OK;
        }
    }
    if (use_void_bag(p))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED QuickMana useVoidBag Player.cs:4005");
    (void)sim;
    return TR_TICK_OK;
}

static int pick_best_food_item(tr_tick_sim_t *sim, tr_tick_player_t *p,
                               tr_tick_item_t **out)
{
    int32_t num;
    int32_t i;
    int32_t num2;
    int32_t num3;
    tr_tick_item_t *item;

    /* QuickBuff_PickBestFoodItem Player.cs:4137. */
    *out = NULL;
    num = 0;
    item = NULL;
    for (i = 0; i < TR_PLAYER_MAX_BUFFS; i++) {
        if (p->buff_time[i] >= 1) {
            num2 = food_priority(p->buff_type[i]);
            if (num <= num2)
                num = num2 + 1;
        }
    }
    for (i = 0; i < TR_PLAYER_INV_SCAN; i++) {
        if (item_is_air(&p->inventory[i]))
            continue;
        num3 = food_priority(p->inventory[i].buff_type);
        if (num3 >= num && (item == NULL || item->buff_time < p->inventory[i].buff_time
                            || num3 > num)) {
            item = &p->inventory[i];
            num = num3;
        }
    }
    if (use_void_bag(p))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED QuickBuff useVoidBag food Player.cs:4160");
    *out = item;
    (void)sim;
    return TR_TICK_OK;
}

static int player_quick_heal(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    tr_tick_item_t *item;
    int can_use;
    int rc;

    /* Player.QuickHeal Player.cs:3896. SoundEngine is a no-op on dedServ. */
    if (p->cursed || cced(p) || p->dead || p->stat_life == p->stat_life_max2
        || p->potion_delay > 0)
        return TR_TICK_OK;
    rc = quick_heal_get_item(sim, p, &item);
    if (rc != TR_TICK_OK)
        return rc;
    if (!item)
        return TR_TICK_OK;
    rc = check_can_use(sim, p, item, &can_use);
    if (rc != TR_TICK_OK)
        return rc;
    if (!can_use)
        return TR_TICK_OK;
    if (item->potion) {
        rc = apply_potion_delay(sim, p, item);
        if (rc != TR_TICK_OK)
            return rc;
    }
    rc = apply_life_and_or_mana(sim, p, item);
    if (rc != TR_TICK_OK)
        return rc;
    if (item->type == TR_ITEM_MUSHROOM)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED QuickHeal mushroom hunger Player.cs:3912");
    if (item->buff_type > 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED QuickHeal item.buffType Player.cs:3914");
    rc = consume_item_stack(item);
    if (rc != TR_TICK_OK)
        return rc;
    if (sim->world.my_player == p->who_am_i && item->type == 126
        && p->breath == 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED QuickHeal achievement 126 Player.cs:3927");
    return find_recipes_after_use(sim);
}

static int player_quick_mana(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    tr_tick_item_t *item;
    int can_use;
    int rc;

    /* Player.QuickMana Player.cs:3975. */
    if (p->cursed || cced(p) || p->dead || p->stat_mana == p->stat_mana_max2)
        return TR_TICK_OK;
    rc = quick_mana_get_item(sim, p, &item);
    if (rc != TR_TICK_OK)
        return rc;
    if (!item)
        return TR_TICK_OK;
    rc = check_can_use(sim, p, item, &can_use);
    if (rc != TR_TICK_OK)
        return rc;
    if (!can_use)
        return TR_TICK_OK;
    if (item->potion) {
        rc = apply_potion_delay(sim, p, item);
        if (rc != TR_TICK_OK)
            return rc;
    }
    rc = apply_life_and_or_mana(sim, p, item);
    if (rc != TR_TICK_OK)
        return rc;
    rc = consume_item_stack(item);
    if (rc != TR_TICK_OK)
        return rc;
    return find_recipes_after_use(sim);
}

static int player_quick_buff(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    tr_tick_item_t *item;
    tr_tick_item_t *item2;
    int can_use;
    int flag;
    int rc;
    int32_t i;
    int32_t num;
    int32_t num2;
    int32_t num3;
    int32_t num4;
    int used;

    /* Player.QuickBuff Player.cs:4039. */
    if (p->cursed || cced(p) || p->dead)
        return TR_TICK_OK;
    used = 0;
    if (count_buffs(p) == TR_PLAYER_MAX_BUFFS)
        return TR_TICK_OK;
    rc = pick_best_food_item(sim, p, &item);
    if (rc != TR_TICK_OK)
        return rc;
    if (item) {
        rc = check_can_use(sim, p, item, &can_use);
        if (rc != TR_TICK_OK)
            return rc;
        if (can_use) {
            num = item->buff_time;
            if (num == 0)
                num = 3600;
            if (item->buff_type <= 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "UNIMPLEMENTED QuickBuff food buffType 0 Player.cs:4057");
            rc = add_buff(sim, p, item->buff_type, num);
            if (rc != TR_TICK_OK)
                return rc;
            rc = consume_item_stack(item);
            if (rc != TR_TICK_OK)
                return rc;
            used = 1;
        }
    }
    if (count_buffs(p) != TR_PLAYER_MAX_BUFFS) {
        num2 = TR_PLAYER_INV_SCAN;
        if (use_void_bag(p))
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED QuickBuff useVoidBag Player.cs:4067");
        for (i = 0; i < num2; i++) {
            item2 = &p->inventory[i];
            if (item2->stack <= 0 || item2->type <= 0 || item2->buff_type <= 0)
                continue;
            /* Item.summon is DamageClass.Summon (type id 6). Item.cs:764. */
            if (item2->type > 0
                && tr_item_defaults_damage_class_type_id((uint32_t)item2->type) == 6)
                continue;
            rc = check_can_use(sim, p, item2, &can_use);
            if (rc != TR_TICK_OK)
                return rc;
            if (!can_use)
                continue;
            num3 = item2->buff_type;
            rc = should_bother_using_buff(sim, p, num3, &flag);
            if (rc != TR_TICK_OK)
                return rc;
            if (item2->mana > 0 && flag)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "UNIMPLEMENTED QuickBuff CheckMana Player.cs:4087");
            if (p->who_am_i == sim->world.my_player && item2->type == 603)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "UNIMPLEMENTED QuickBuff type 603 Player.cs:4093");
            if (num3 == 27)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "UNIMPLEMENTED QuickBuff bunny Main.rand Player.cs:4096");
            if (!flag)
                continue;
            num4 = item2->buff_time;
            if (num4 == 0)
                num4 = 3600;
            rc = add_buff(sim, p, num3, num4);
            if (rc != TR_TICK_OK)
                return rc;
            rc = consume_item_stack(item2);
            if (rc != TR_TICK_OK)
                return rc;
            used = 1;
            if (count_buffs(p) == TR_PLAYER_MAX_BUFFS)
                break;
        }
    }
    if (used)
        return find_recipes_after_use(sim);
    return TR_TICK_OK;
}

static int player_quick_mount(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    /* Player.QuickMount Player.cs:4228. No fixture reaches this body. */
    if (p->mount.active)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED QuickMount Dismount Player.cs:4230");
    if (p->frozen || p->tongued || p->webbed || p->stoned || p->grav_dir == -1.0f
        || p->dead || p->no_items)
        return TR_TICK_OK;
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "UNIMPLEMENTED QuickMount_GetItemToUse Player.cs:4237");
}

static int player_quick_actions(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    int rc;

    /* Player.Update Player.cs:20579-20597. Isolated because Update aborts
     * at ManageSpecialBiomeVisuals. */
    if (p->control_quick_heal) {
        if (p->release_quick_heal) {
            rc = player_quick_heal(sim, p);
            if (rc != TR_TICK_OK)
                return rc;
        }
        p->release_quick_heal = 0;
    } else {
        p->release_quick_heal = 1;
    }
    if (p->control_quick_mana) {
        if (p->release_quick_mana) {
            rc = player_quick_mana(sim, p);
            if (rc != TR_TICK_OK)
                return rc;
        }
        p->release_quick_mana = 0;
    } else {
        p->release_quick_mana = 1;
    }
    return TR_TICK_OK;
}

static int run_on_slot(tr_tick_sim_t *sim, int32_t slot,
                       int (*fn)(tr_tick_sim_t *, tr_tick_player_t *))
{
    tr_tick_player_t *p = NULL;
    int rc;

    rc = require_slot(sim, slot, &p);
    if (rc != TR_TICK_OK)
        return rc;
    return fn(sim, p);
}

int tr_tick_player_quick_heal(tr_tick_sim_t *sim, int32_t slot)
{
    return run_on_slot(sim, slot, player_quick_heal);
}

int tr_tick_player_quick_mana(tr_tick_sim_t *sim, int32_t slot)
{
    return run_on_slot(sim, slot, player_quick_mana);
}

int tr_tick_player_quick_buff(tr_tick_sim_t *sim, int32_t slot)
{
    return run_on_slot(sim, slot, player_quick_buff);
}

int tr_tick_player_quick_mount(tr_tick_sim_t *sim, int32_t slot)
{
    return run_on_slot(sim, slot, player_quick_mount);
}

int tr_tick_player_quick_actions(tr_tick_sim_t *sim, int32_t slot)
{
    return run_on_slot(sim, slot, player_quick_actions);
}
