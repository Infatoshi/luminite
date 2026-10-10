/* Player.ItemCheck permanent stat upgrades: Life Crystal, Mana Crystal,
 * Life Fruit. Oracle: Player.cs ItemCheck 35545, ItemCheck_Inner 35553,
 * ItemCheck_CheckCanUse 42657, ItemCheck_OwnerOnlyCode 36234,
 * ItemCheck_UseLifeCrystal 37864, ItemCheck_UseLifeFruit 37842,
 * ItemCheck_UseManaCrystal 37805, UseHealthMaxIncreasingItem 37828,
 * UseManaMaxIncreasingItem 37791, stack decrement 36142.
 * Dedicated-server netMode 0. Melee/shoot/place/potion stay fail-closed.
 *
 * Overlap with player-item-swing / player-item-consume: this file owns the
 * ItemCheck entry (item_check.c / item_consume.c are not in this tree).
 */

#include "terraria/player/player.h"

#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/item_defaults.h"
#include "terraria/tables/item_sets.h"
#include "terraria/tables/proj_sets.h"

#include <math.h>
#include <string.h>

enum {
    TR_PLAYER_INVENTORY = 59,
    TR_NPC_SLOTS = 200,
    TR_ITEM_LIFE_CRYSTAL = 29,
    TR_ITEM_MANA_CRYSTAL = 109,
    TR_ITEM_LIFE_FRUIT = 1291,
    TR_LIFE_CRYSTAL_MAX = 15,
    TR_LIFE_FRUIT_MAX = 20,
    TR_MANA_CRYSTAL_MAX = 9
};

static int32_t total_use_time(const tr_tick_item_t *it)
{
    /* CombinedHooks.TotalUseTime CombinedHooks.cs 239. multiplier 1. */
    int32_t t;

    t = it->use_time;
    if (t < 1)
        t = 1;
    return t;
}

static int apply_item_time(tr_tick_item_t *it, tr_tick_player_t *p)
{
    int32_t frames;

    /* Player.ApplyItemTime Player.cs 3082 / SetItemTime 3058.
     * ItemLoader.UseItem is null with no mods. ItemUsesThisAnimation is
     * schema-skipped (compiler-generated backing field). */
    frames = total_use_time(it);
    p->item_time = frames;
    p->item_time_max = frames;
    return TR_TICK_OK;
}

static int combat_text_heal(tr_tick_sim_t *sim, const tr_tick_player_t *p)
{
    int32_t w;
    int32_t h;
    int32_t xmin;
    int32_t xmax;
    int32_t ymin;
    int32_t ymax;

    /* CombatText.NewText CombatText.cs 42. netMode 0 so the slot writes
     * run; combatText is schema-skipped (presentation). The two Next
     * draws still happen. Culled HealEffect / ManaEffect site. */
    if (tr_tick_cosmetic_server(sim))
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

static int use_health_max_increasing_item(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                          int32_t increase)
{
    /* Player.UseHealthMaxIncreasingItem Player.cs 37828. Vanilla comments
     * at UseLifeCrystal 37873: statLifeMax += 20; statLife += 20. */
    if (increase < 0)
        increase = 0;
    p->stat_life_max += increase;
    p->stat_life_max2 += increase;
    p->stat_life += increase;
    if (sim->world.my_player == p->who_am_i)
        return combat_text_heal(sim, p);
    return TR_TICK_OK;
}

static int use_mana_max_increasing_item(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                        int32_t increase)
{
    /* Player.UseManaMaxIncreasingItem Player.cs 37791. */
    if (increase < 0)
        increase = 0;
    p->stat_mana_max += increase;
    p->stat_mana_max2 += increase;
    p->stat_mana += increase;
    if (sim->world.my_player == p->who_am_i)
        return combat_text_heal(sim, p);
    return TR_TICK_OK;
}

static int use_life_crystal(tr_tick_sim_t *sim, tr_tick_player_t *p,
                            tr_tick_item_t *it)
{
    int rc;

    /* Player.ItemCheck_UseLifeCrystal Player.cs 37864.
     * Vanilla gate (commented): type == 29 && itemAnimation > 0 &&
     * statLifeMax < 400 && ItemTimeIsZero. TML: ConsumedLifeCrystals < 15. */
    if (it->type != TR_ITEM_LIFE_CRYSTAL || p->item_animation <= 0)
        return TR_TICK_OK;
    if (p->consumed_life_crystals >= TR_LIFE_CRYSTAL_MAX || p->item_time != 0)
        return TR_TICK_OK;
    rc = apply_item_time(it, p);
    if (rc != TR_TICK_OK)
        return rc;
    rc = use_health_max_increasing_item(sim, p, 20);
    if (rc != TR_TICK_OK)
        return rc;
    p->consumed_life_crystals++;
    /* AchievementsHelper.HandleSpecialEvent(this, 0) Player.cs 37882.
     * Achievement state is not in the tick schema. No-op. */
    return TR_TICK_OK;
}

static int use_life_fruit(tr_tick_sim_t *sim, tr_tick_player_t *p,
                          tr_tick_item_t *it)
{
    int rc;

    /* Player.ItemCheck_UseLifeFruit Player.cs 37842.
     * Vanilla gate (commented): type == 1291 && itemAnimation > 0 &&
     * statLifeMax >= 400 && statLifeMax < 500 && ItemTimeIsZero.
     * TML: ConsumedLifeCrystals == 15 && ConsumedLifeFruit < 20. */
    if (it->type != TR_ITEM_LIFE_FRUIT || p->item_animation <= 0)
        return TR_TICK_OK;
    if (p->consumed_life_crystals != TR_LIFE_CRYSTAL_MAX
        || p->consumed_life_fruit >= TR_LIFE_FRUIT_MAX || p->item_time != 0)
        return TR_TICK_OK;
    rc = apply_item_time(it, p);
    if (rc != TR_TICK_OK)
        return rc;
    rc = use_health_max_increasing_item(sim, p, 5);
    if (rc != TR_TICK_OK)
        return rc;
    p->consumed_life_fruit++;
    /* AchievementsHelper.HandleSpecialEvent(this, 2) Player.cs 37860. No-op. */
    return TR_TICK_OK;
}

static int use_mana_crystal(tr_tick_sim_t *sim, tr_tick_player_t *p,
                            tr_tick_item_t *it)
{
    int rc;

    /* Player.ItemCheck_UseManaCrystal Player.cs 37805.
     * Vanilla gate (commented): type == 109 && itemAnimation > 0 &&
     * statManaMax < 200 && ItemTimeIsZero. TML: ConsumedManaCrystals < 9. */
    if (it->type != TR_ITEM_MANA_CRYSTAL || p->item_animation <= 0)
        return TR_TICK_OK;
    if (p->consumed_mana_crystals >= TR_MANA_CRYSTAL_MAX || p->item_time != 0)
        return TR_TICK_OK;
    rc = apply_item_time(it, p);
    if (rc != TR_TICK_OK)
        return rc;
    rc = use_mana_max_increasing_item(sim, p, 20);
    if (rc != TR_TICK_OK)
        return rc;
    p->consumed_mana_crystals++;
    /* AchievementsHelper.HandleSpecialEvent(this, 1) Player.cs 37823. No-op. */
    return TR_TICK_OK;
}

int tr_player_item_check_use_life_mana_crystals(tr_tick_sim_t *sim,
                                                tr_tick_player_t *p,
                                                tr_tick_item_t *it)
{
    int rc;

    rc = use_life_crystal(sim, p, it);
    if (rc != TR_TICK_OK)
        return rc;
    rc = use_life_fruit(sim, p, it);
    if (rc != TR_TICK_OK)
        return rc;
    return use_mana_crystal(sim, p, it);
}

