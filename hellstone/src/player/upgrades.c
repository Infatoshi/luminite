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
    /* Player.CCed Player.cs 2321. */
    if (!p->frozen && !p->webbed)
        return p->stoned ? 1 : 0;
    return 1;
}

static int item_is_air(const tr_tick_item_t *it)
{
    /* Item.IsAir Item.cs 875. */
    if (it->type > 0)
        return it->stack <= 0 ? 1 : 0;
    return 1;
}

static int item_not_same(const tr_tick_item_t *a, const tr_tick_item_t *b)
{
    /* Item.IsNotTheSameAs Item.cs 50709. */
    if (a->net_id == b->net_id && a->stack == b->stack)
        return a->prefix != b->prefix ? 1 : 0;
    return 1;
}

static int upgrade_family(const tr_tick_item_t *it)
{
    if (it->type == TR_ITEM_LIFE_CRYSTAL)
        return 1;
    if (it->type == TR_ITEM_MANA_CRYSTAL)
        return 1;
    if (it->type == TR_ITEM_LIFE_FRUIT)
        return 1;
    return 0;
}

static int32_t total_animation_time(const tr_tick_item_t *it)
{
    /* CombinedHooks.TotalAnimationTime CombinedHooks.cs 265 with
     * TotalUseSpeedMultiplier 1. */
    int32_t use_time;
    int32_t use_anim;
    int32_t multiplied;
    int32_t relative;
    float result;

    use_time = it->use_time;
    use_anim = it->use_animation;
    if (use_time < 1)
        use_time = 1;
    if (use_anim < 1)
        use_anim = 1;
    multiplied = use_time;
    if (multiplied < 1)
        multiplied = 1;
    relative = multiplied * use_anim / use_time;
    if (relative < 1)
        relative = 1;
    result = (float)relative / (float)use_anim;
    use_anim = tr_f32_to_i32((float)it->use_animation * result);
    if (use_anim < 1)
        use_anim = 1;
    return use_anim;
}

static int32_t total_use_time(const tr_tick_item_t *it)
{
    /* CombinedHooks.TotalUseTime CombinedHooks.cs 239. multiplier 1. */
    int32_t t;

    t = it->use_time;
    if (t < 1)
        t = 1;
    return t;
}

static int can_auto_reuse(tr_tick_sim_t *sim, const tr_tick_player_t *p,
                          const tr_tick_item_t *it, int *out)
{
    /* Player.CanAutoReuseItem Player.cs 43267. */
    *out = 0;
    if (it->auto_reuse) {
        *out = 1;
        return TR_TICK_OK;
    }
    if (p->auto_reuse_glove)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED CanAutoReuseItem glove Player.cs:43276");
    if (p->auto_reuse_all_weapons && it->damage > 0
        && (!it->channel || !p->channel))
        *out = 1;
    return TR_TICK_OK;
}

static int check_can_use(tr_tick_sim_t *sim, const tr_tick_player_t *p,
                         const tr_tick_item_t *it, int *out)
{
    /* Player.ItemCheck_CheckCanUse Player.cs 42657. Upgrade path. CombinedHooks
     * CanUseItem is true with no mods. Cap refusals live in UseLifeCrystal /
     * UseLifeFruit / UseManaCrystal, not here. */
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

static int start_actual_use(tr_tick_sim_t *sim, tr_tick_player_t *p,
                            tr_tick_item_t *it)
{
    int32_t i;
    int32_t frames;

    /* Player.ItemCheck_StartActualUse Player.cs 42426. */
    if (it->pick > 0 || it->axe > 0 || it->hammer > 0 || it->type == 4711)
        p->tool_time = 1;
    if (p->grappling[0] > -1) {
        p->pulley = 0;
        p->pulley_dir = 1;
    }
    if (p->grappling[0] > -1
        || tr_item_defaults_use_turn_on_animation_start((uint32_t)it->type)) {
        if (p->control_right)
            p->direction = 1;
        else if (p->control_left)
            p->direction = -1;
    }
    if (it->channel) {
        p->channel = 1;
        p->channel_shot_cache.projectile_type_expected = it->shoot;
    }
    p->attack_cd = 0;
    if (sim->world.my_player == p->who_am_i) {
        for (i = 0; i < TR_NPC_SLOTS; i++)
            p->melee_npc_hit_cooldown[i] = 0;
    }
    if (it->create_tile >= 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED ApplyItemAnimation tile Player.cs:3131");
    if (it->create_wall >= 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED ApplyItemAnimation wall Player.cs:3133");
    frames = total_animation_time(it);
    p->item_animation = frames;
    p->item_animation_max = frames;
    p->reuse_delay = it->reuse_delay;
    /* UseSound PlaySound is culled under Main.dedServ SoundEngine.cs 87. */
    (void)tr_item_sets_skips_initial_use_sound;
    return TR_TICK_OK;
}

static int owner_only_code(tr_tick_sim_t *sim, tr_tick_player_t *p,
                           tr_tick_item_t *it)
{
    float vx;
    float vy;
    float dx;
    float dy;
    float dist;
    float denom;
    int rc;

    /* ItemCheck_OwnerOnlyCode Player.cs 36234. */
    if (it->shoot > 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED ItemCheck_Shoot Player.cs:36292");
    if (p->who_am_i != sim->world.my_player)
        return TR_TICK_OK;
    if (it->type == 509 || it->type == 510 || it->type == 849 || it->type == 850
        || it->type == 851 || it->type == 3612 || it->type == 3620
        || it->type == 3625)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED UseWiringTools Player.cs:39046");
    if (it->type == 4049)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED UseLawnMower Player.cs:39213");
    vx = p->position.x + (float)p->width * 0.5f;
    vy = p->position.y + (float)p->height * 0.5f;
    dx = (float)sim->world.mouse_x + sim->world.screen_position.x - vx;
    dy = (float)sim->world.mouse_y + sim->world.screen_position.y - vy;
    dist = (float)sqrt((double)dx * (double)dx + (double)dy * (double)dy);
    denom = (float)sim->world.screen_height / 1.0f;
    dist /= denom / 2.0f;
    if (dist > 1.0f)
        dist = 1.0f;
    p->music_dist = dist;
    if (p->item_animation > 0 && p->item_time == 0
        && (it->type == 508 || it->type == 507))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED PlayInstruments harp Player.cs:38860");
    if ((it->type >= 205 && it->type <= 207) || it->type == 1128
        || it->type == 3031 || it->type == 3032 || it->type == 4820
        || it->type == 4872 || it->type == 5302 || it->type == 5303
        || it->type == 5304 || it->type == 5364)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED UseBuckets Player.cs:38698");
    if (!p->channel)
        p->tool_time = p->item_time;
    else
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED channel toolTime Player.cs:36306");
    if (it->pick > 0 || it->axe > 0 || it->hammer > 0 || it->type == 4711)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED UseMiningTools Player.cs:38092");
    if (it->type == 1326 || it->type == 5335)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED UseTeleportRod Player.cs:38011");
    rc = use_life_crystal(sim, p, it);
    if (rc != TR_TICK_OK)
        return rc;
    rc = use_life_fruit(sim, p, it);
    if (rc != TR_TICK_OK)
        return rc;
    rc = use_mana_crystal(sim, p, it);
    if (rc != TR_TICK_OK)
        return rc;
    if (it->type == 3335)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED UseDemonHeart Player.cs:37715");
    if (it->type == 5289)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED UseMinecartPowerUp Player.cs:37727");
    if (it->type == 5043)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED UseTorchGodsFavor Player.cs:37759");
    if (it->type == 5326)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED UseArtisanLoaf Player.cs:37750");
    if (it->create_tile >= 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED PlaceThing createTile Player.cs:32716");
    if (it->create_wall >= 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED PlaceThing createWall Player.cs:32716");
    if (it->make_npc > 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED ReleaseCritter Player.cs:36332");
    if (((it->damage < 0 || it->type <= 0 || it->no_melee)
         && it->type != 1450 && !tr_item_sets_catching_tool(it->type)
         && it->type != 3542 && it->type != 3779)
        || p->item_animation <= 0)
        return TR_TICK_OK;
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "UNIMPLEMENTED melee hitbox Player.cs:36354");
}

static int consume_stack(tr_tick_sim_t *sim, tr_tick_player_t *p,
                         tr_tick_item_t *it)
{
    int flag6;

    /* Player.cs 36142. */
    if (p->who_am_i != sim->world.my_player)
        return TR_TICK_OK;
    if (it->tile_wand > 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED tileWand consume Player.cs:36127");
    if (!(p->item_time_max != 0 && p->item_time == p->item_time_max
          && it->consumable))
        return TR_TICK_OK;
    flag6 = 1;
    if (p->huntress_ammo_cost90 || p->chloro_ammo_cost80 || p->ammo_cost80
        || p->ammo_cost75)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED ranged ammo cost Player.cs:36144");
    if (!tr_item_sets_force_consumption_is_null(it->type))
        flag6 = tr_item_sets_force_consumption(it->type);
    if (tr_item_sets_common_coin(it->type))
        flag6 = 1;
    if (!flag6)
        return TR_TICK_OK;
    if (it->stack > 0)
        it->stack--;
    if (it->stack <= 0) {
        p->item_time = p->item_animation;
        sim->world.block_mouse = 1;
    }
    return TR_TICK_OK;
}

static int item_check_inner(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    tr_tick_item_t *item;
    tr_tick_item_t *item2;
    int can_use;
    int rc;
    int auto_reuse;

    if (cced(p)) {
        p->channel = 0;
        p->item_animation = 0;
        p->item_animation_max = 0;
        return TR_TICK_OK;
    }
    if (p->selected_item < 0 || p->selected_item >= TR_PLAYER_INVENTORY)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "selectedItem out of range Player.cs:35562");
    item = &p->inventory[p->selected_item];
    if (p->mount.active)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED HeightOffsetHitboxCenter mount Player.cs:2241");
    if (p->portable_stool_info.is_in_use)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED HeightOffsetHitboxCenter stool Player.cs:2244");
    if (item->fishing_pole > 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED fishing cursor icon Player.cs:35571");
    if (item->type == 779 || item->type == 5134)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED ammo cursor icon Player.cs:35580");

    if (p->item_animation > 0)
        p->item_animation--;
    if (p->item_time > 0) {
        p->item_time--;
        if (p->item_time == 0 && p->who_am_i == sim->world.my_player
            && !p->just_dropped_an_item) {
            if (item->type == 65 || item->type == 724 || item->type == 989
                || item->type == 1226)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "UNIMPLEMENTED EmitMaxManaEffect Player.cs:35762");
        }
    }

    if (p->item_animation == 0 && p->reuse_delay == 0
        && (!p->control_use_item || p->select_item_on_next_use))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED SmartSelectLookup Player.cs:35653");
    if (p->mount.active)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED ItemCheck_HandleMount Player.cs:43294");
    rc = can_auto_reuse(sim, p, item, &auto_reuse);
    if (rc != TR_TICK_OK)
        return rc;
    if (auto_reuse)
        p->release_use_item = 1;
    if (item->fishing_pole > 0 || tr_item_sets_is_akite(item->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED HackHoldStyles Player.cs:43210");
    if (p->item_animation < 0)
        p->item_animation = 0;
    if (p->item_time < 0)
        p->item_time = 0;
    if (p->item_animation == 0 && p->reuse_delay > 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED ApplyReuseDelay Player.cs:35778");
    if (p->item_animation == 0 && p->alt_function_use == 2)
        p->alt_function_use = 0;
    if (p->grav_dir == -1.0f)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED golf club gravDir Player.cs:35685");
    if (p->control_use_item && p->release_use_item && p->item_animation == 0
        && item->use_style != 0) {
        if (!upgrade_family(item)) {
            if (item->potion || item->heal_life > 0 || item->heal_mana > 0
                || item->buff_type > 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "UNIMPLEMENTED ItemCheck consumable Player.cs:35688");
            if (item->shoot > 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "UNIMPLEMENTED ItemCheck shoot Player.cs:35688");
            if (item->create_tile >= 0 || item->create_wall >= 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "UNIMPLEMENTED ItemCheck place Player.cs:35688");
            if (item->damage > 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "UNIMPLEMENTED ItemCheck melee/swing Player.cs:35688");
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED ItemCheck type %d Player.cs:35688",
                                    (int)item->type);
        }
        if (p->alt_function_use == 1)
            p->alt_function_use = 2;
        if (item->shoot == 0)
            p->item_rotation = 0.0f;
        rc = check_can_use(sim, p, item, &can_use);
        if (rc != TR_TICK_OK)
            return rc;
        if (item->potion && can_use)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED ApplyPotionDelay Player.cs:35697");
        if (item->mana > 0 && can_use)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED item mana buff Player.cs:35699");
        if (item->buff_type != 0 && item->buff_time != 0
            && item->mana <= 0 && item->shoot <= 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED ApplyPetBuffs Player.cs:43450");
        if (p->who_am_i == sim->world.my_player && p->grav_dir == 1.0f
            && item->mount_type != -1)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED mount.SetMount Player.cs:35706");
        if (item->shoot >= 0
            && (tr_proj_sets_light_pet(item->shoot)
                || tr_proj_sets_main_proj_pet(item->shoot)))
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED FreeUpPetsAndMinions Player.cs:35709");
        if (can_use) {
            rc = start_actual_use(sim, p, item);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if (!p->control_use_item)
        p->channel = 0;
    item2 = (p->item_animation > 0) ? &p->last_visualized_selected_item : item;
    p->composite_front_arm.enabled = 0;
    p->composite_back_arm.enabled = 0;
    if (p->item_animation > 0) {
        if (item->mana > 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED ApplyManaRegenDelay Player.cs:35727");
        if (sim->world.ded_serv) {
            p->item_height = item->height;
            p->item_width = item->width;
        } else {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED GetDrawHitbox client Player.cs:35735");
        }
    }
    p->release_use_item = p->control_use_item ? 0 : 1;
    if (p->item_animation > 0) {
        /* ItemCheck_ApplyUseStyle_Inner Player.cs 41824. useStyle 4.
         * dedServ returns before the hold-up pose. */
        if (!sim->world.ded_serv)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED ApplyUseStyle client Player.cs:41824");
    } else if (p->is_petting_animal) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED ApplyHoldStyle petting Player.cs:41487");
    }
    (void)item2;
    if (!p->just_dropped_an_item) {
        if (tr_item_sets_torches(item->type)
            || tr_item_sets_water_torches(item->type))
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED EmitHeldItemLight torch Player.cs:41167");
        if (tr_item_sets_is_food(item->type) && p->item_animation >= 1)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED EmitFoodParticles Player.cs:36397");
        rc = owner_only_code(sim, p, item);
        if (rc != TR_TICK_OK)
            return rc;
        if (p->item_time == 0 && p->item_animation > 0) {
            if (item->hair_dye >= 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "UNIMPLEMENTED hairDye Player.cs:35789");
            if (item->heal_life > 0 || item->heal_mana > 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "UNIMPLEMENTED heal item Player.cs:35797");
            if (item->buff_type > 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "UNIMPLEMENTED buff item Player.cs:35804");
            if (item->type == 678 || item->type == 50 || item->type == 3124
                || item->type == 3199 || item->type == 5358 || item->type == 4263
                || item->type == 5360 || item->type == 4819 || item->type == 5361
                || item->type == 5359 || item->type == 2350 || item->type == 4870
                || item->type == 2351 || item->type == 2756)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "UNIMPLEMENTED recall/conch item Player.cs:35811");
        }
        if (p->who_am_i == sim->world.my_player) {
            if ((p->item_time_max != 0 && p->item_time == p->item_time_max)
                || (!item_is_air(item)
                    && item_not_same(item, &p->last_visualized_selected_item)))
                p->last_visualized_selected_item = *item;
        } else {
            p->last_visualized_selected_item = *item;
        }
        rc = consume_stack(sim, p, item);
        if (rc != TR_TICK_OK)
            return rc;
        if (item->stack <= 0 && p->item_animation == 0)
            memset(item, 0, sizeof(*item));
        if (p->selected_item == 58 && p->item_animation != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED mouseItem clone Player.cs:36188");
    }
    if (p->item_animation == 0)
        p->just_dropped_an_item = 0;
    return TR_TICK_OK;
}

int tr_tick_player_item_check(tr_tick_sim_t *sim, int32_t slot)
{
    tr_tick_player_t *p = NULL;
    int rc;

    rc = require_slot(sim, slot, &p);
    if (rc != TR_TICK_OK)
        return rc;
    /* Player.ItemCheck Player.cs 35545. PlayerLoader.PreItemCheck is true. */
    return item_check_inner(sim, p);
}
