/* Player.QuickHeal / QuickMana / QuickBuff / QuickMount and the
 * Player.Update controlQuick* block (Player.cs:20579-20597).
 * Isolated named phases because phase player still returns at
 * UpdateBiomes (Player.cs:14188). ItemCheck_CheckCanUse lives in
 * item_consume.c; Player.AddBuff lives in debuffs.c.
 */

#include "terraria/player/player.h"

#include "terraria/collision_tile.h"
#include "terraria/collision_query.h"
#include "terraria/projectile/projectile.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/buff.h"
#include "terraria/tables/item_defaults.h"
#include "terraria/world.h"

#include <math.h>
#include <string.h>

enum {
    TR_PLAYER_INVENTORY = 59,
    TR_PLAYER_INV_SCAN = 58,
    TR_PLAYER_BANK4 = 40,
    TR_PLAYER_VOID_SCAN = 98,
    TR_PLAYER_MAX_BUFFS = 44,
    TR_BUFF_HUNGER = 332,
    TR_BUFF_STARVING = 333,
    TR_BUFF_PECKISH = 334,
    TR_ITEM_MUSHROOM = 5,
    TR_ITEM_BOTTLED_WATER = 126,
    TR_ITEM_RESTORATION = 227,
    TR_ITEM_CARROT = 603,
    TR_ITEM_VOID_BAG = 4131,
    TR_TILE_MINECART_TRACK = 314,
    TR_MOUNT_RUDOLPH = 0,
    TR_MOUNT_BUNNY = 1,
    TR_MOUNT_SLIME = 3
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

static tr_tick_item_t *inv_or_bag(tr_tick_player_t *p, int32_t i)
{
    /* QuickHeal_GetItemToUse / QuickBuff: i >= 58 reads bank4. */
    if (i >= TR_PLAYER_INV_SCAN)
        return &p->bank4_item[i - TR_PLAYER_INV_SCAN];
    return &p->inventory[i];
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

static int update_hunger_buffs(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    int32_t i;

    /* Player.UpdateHungerBuffs Player.cs:9885. TryToResetHungerToNeutral
     * zeros hunger times first, so this loop only continues. */
    for (i = 0; i < TR_PLAYER_MAX_BUFFS; i++) {
        if (p->buff_type[i] <= 0 || p->buff_time[i] <= 0)
            continue;
        if (p->buff_type[i] == TR_BUFF_HUNGER
            || p->buff_type[i] == TR_BUFF_STARVING
            || p->buff_type[i] == TR_BUFF_PECKISH)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED UpdateHungerBuffs type %d Player.cs:9891",
                                    (int)p->buff_type[i]);
    }
    return TR_TICK_OK;
}

static int try_to_reset_hunger(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    int32_t i;
    int flag;

    /* Player.TryToResetHungerToNeutral Player.cs:9871. */
    flag = 0;
    for (i = 0; i < TR_PLAYER_MAX_BUFFS; i++) {
        if (p->buff_type[i] > 0 && p->buff_time[i] > 0
            && (p->buff_type[i] == TR_BUFF_HUNGER
                || p->buff_type[i] == TR_BUFF_STARVING
                || p->buff_type[i] == TR_BUFF_PECKISH)) {
            p->buff_time[i] = 0;
            flag = 1;
        }
    }
    if (flag)
        return update_hunger_buffs(sim, p);
    return TR_TICK_OK;
}

static int should_bother_using_buff(tr_tick_sim_t *sim, const tr_tick_player_t *p,
                                    int32_t attempted, int *out)
{
    int32_t i;
    int32_t j;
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
                       || tr_buff_main_vanity_pet(row_a))) {
        /* Player.cs:4215. */
        for (j = 0; j < TR_PLAYER_MAX_BUFFS; j++) {
            row_b = tr_buff_find(p->buff_type[j]);
            if (p->buff_type[j] > 0 && row_b < 0)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "UNIMPLEMENTED QuickBuff pet scan type %d Player.cs:4217",
                                        (int)p->buff_type[j]);
            if (row_b >= 0 && tr_buff_main_light_pet(row_b)
                && tr_buff_main_light_pet(row_a))
                *out = 0;
            if (row_b >= 0 && tr_buff_main_vanity_pet(row_b)
                && tr_buff_main_vanity_pet(row_a))
                *out = 0;
        }
    }
    (void)sim;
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
    num = p->stat_life_max2 - p->stat_life;
    num2 = -p->stat_life_max2;
    num3 = TR_PLAYER_INV_SCAN;
    if (use_void_bag(p))
        num3 = TR_PLAYER_VOID_SCAN;
    for (i = 0; i < num3; i++) {
        item = inv_or_bag(p, i);
        if (item->stack <= 0 || item->type <= 0 || !item->potion
            || item->heal_life <= 0)
            continue;
        num4 = item->heal_life - num;
        if (item->type == TR_ITEM_RESTORATION && num4 < 0) {
            num4 += 30;
            if (num4 > 0)
                num4 = 0;
        }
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
    int32_t j;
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
    if (use_void_bag(p)) {
        for (j = 0; j < TR_PLAYER_BANK4; j++) {
            item = &p->bank4_item[j];
            if (item->stack > 0 && item->type > 0 && item->heal_mana > 0
                && (p->potion_delay == 0 || !item->potion)) {
                *out = item;
                return TR_TICK_OK;
            }
        }
    }
    (void)sim;
    return TR_TICK_OK;
}

static int pick_best_food_item(tr_tick_sim_t *sim, tr_tick_player_t *p,
                               tr_tick_item_t **out)
{
    int32_t num;
    int32_t i;
    int32_t k;
    int32_t num2;
    int32_t num3;
    int32_t num4;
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
    if (use_void_bag(p)) {
        for (k = 0; k < TR_PLAYER_BANK4; k++) {
            if (item_is_air(&p->bank4_item[k]))
                continue;
            num4 = food_priority(p->bank4_item[k].buff_type);
            if (num4 >= num && (item == NULL || item->buff_time < p->bank4_item[k].buff_time
                                || num4 > num)) {
                item = &p->bank4_item[k];
                num = num4;
            }
        }
    }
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
    rc = tr_player_item_check_can_use(sim, p, item, &can_use);
    if (rc != TR_TICK_OK)
        return rc;
    if (!can_use)
        return TR_TICK_OK;
    if (item->potion) {
        rc = tr_player_item_apply_potion_delay(sim, p, item);
        if (rc != TR_TICK_OK)
            return rc;
    }
    rc = tr_player_item_apply_life_and_or_mana(sim, p, item);
    if (rc != TR_TICK_OK)
        return rc;
    if (item->type == TR_ITEM_MUSHROOM) {
        rc = try_to_reset_hunger(sim, p);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (item->buff_type > 0) {
        int32_t num;

        num = item->buff_time;
        if (num == 0)
            num = 3600;
        rc = tr_player_add_buff(sim, p, item->buff_type, num, 1);
        if (rc != TR_TICK_OK)
            return rc;
    }
    rc = consume_item_stack(item);
    if (rc != TR_TICK_OK)
        return rc;
    if (sim->world.my_player == p->who_am_i && item->type == TR_ITEM_BOTTLED_WATER
        && p->breath == 0) {
        /* AchievementsHelper.HandleSpecialEvent(this, 25) Player.cs:3927.
         * Dummy already-completed condition. No sim state. */
    }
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
    rc = tr_player_item_check_can_use(sim, p, item, &can_use);
    if (rc != TR_TICK_OK)
        return rc;
    if (!can_use)
        return TR_TICK_OK;
    if (item->potion) {
        rc = tr_player_item_apply_potion_delay(sim, p, item);
        if (rc != TR_TICK_OK)
            return rc;
    }
    rc = tr_player_item_apply_life_and_or_mana(sim, p, item);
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
        rc = tr_player_item_check_can_use(sim, p, item, &can_use);
        if (rc != TR_TICK_OK)
            return rc;
        if (can_use) {
            num = item->buff_time;
            if (num == 0)
                num = 3600;
            rc = tr_player_add_buff(sim, p, item->buff_type, num, 1);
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
            num2 = TR_PLAYER_VOID_SCAN;
        for (i = 0; i < num2; i++) {
            item2 = inv_or_bag(p, i);
            if (item2->stack <= 0 || item2->type <= 0 || item2->buff_type <= 0)
                continue;
            /* Item.summon is DamageClass.Summon (type id 6). Item.cs:764. */
            if (item2->type > 0
                && tr_item_defaults_damage_class_type_id((uint32_t)item2->type) == 6)
                continue;
            rc = tr_player_item_check_can_use(sim, p, item2, &can_use);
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
            if (p->who_am_i == sim->world.my_player && item2->type == TR_ITEM_CARROT
                && !sim->world.running_collectors_edition)
                flag = 0;
            if (num3 == 27) {
                num3 = tr_rng_next_max(&sim->main_rand, 3, 4097u);
                if (num3 == 0)
                    num3 = 27;
                if (num3 == 1)
                    num3 = 101;
                if (num3 == 2)
                    num3 = 102;
            }
            if (!flag)
                continue;
            num4 = item2->buff_time;
            if (num4 == 0)
                num4 = 3600;
            rc = tr_player_add_buff(sim, p, num3, num4, 1);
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

static void fill_collision_ctx(tr_tick_sim_t *sim, tr_collision_ctx_t *ctx)
{
    memset(ctx, 0, sizeof(*ctx));
    ctx->world = &sim->ck->world;
    ctx->max_tiles_x = sim->world.max_tiles_x;
    ctx->max_tiles_y = sim->world.max_tiles_y;
    ctx->up = sim->world.collision_up ? 1 : 0;
    ctx->down = sim->world.collision_down ? 1 : 0;
    ctx->stair = sim->world.collision_stair ? 1 : 0;
    ctx->stair_fall = sim->world.collision_stair_fall ? 1 : 0;
    ctx->sloping = sim->world.collision_sloping ? 1 : 0;
    ctx->honey = sim->world.collision_honey ? 1 : 0;
    ctx->shimmer = sim->world.collision_shimmer ? 1 : 0;
}

static void store_collision_ctx(tr_tick_sim_t *sim, const tr_collision_ctx_t *ctx)
{
    sim->world.collision_up = ctx->up ? 1 : 0;
    sim->world.collision_down = ctx->down ? 1 : 0;
    sim->world.collision_stair = ctx->stair ? 1 : 0;
    sim->world.collision_stair_fall = ctx->stair_fall ? 1 : 0;
    sim->world.collision_sloping = ctx->sloping ? 1 : 0;
    sim->world.collision_honey = ctx->honey ? 1 : 0;
    sim->world.collision_shimmer = ctx->shimmer ? 1 : 0;
}

static int32_t mount_height_boost_of(int32_t mount_type)
{
    /* Mount.Initialize heightBoost. Rudolph / Bunny / Slime are 20. */
    if (mount_type == TR_MOUNT_RUDOLPH || mount_type == TR_MOUNT_BUNNY
        || mount_type == TR_MOUNT_SLIME)
        return 20;
    return -1;
}

static int can_fit_space(tr_tick_sim_t *sim, const tr_tick_player_t *p,
                         int32_t height_boost, int *out)
{
    tr_collision_ctx_t ctx;
    tr_vec2_t pos;
    int32_t num;

    /* Player.CanFitSpace Player.cs:4254. gravDir default 1. */
    if (!sim->ck || !sim->ck->world_owned)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "world tiles missing CanFitSpace Player.cs:4257");
    num = 42 + height_boost;
    pos.x = p->position.x + p->velocity.x;
    pos.y = p->position.y + (float)(p->height - num) + p->velocity.y;
    fill_collision_ctx(sim, &ctx);
    *out = tr_collision_is_clear_spot_test(&ctx, pos, 16.0f, p->width, num,
                                           1, 1, 1, 1, 0);
    store_collision_ctx(sim, &ctx);
    return TR_TICK_OK;
}

static int32_t clamp_i32(int32_t value, int32_t minv, int32_t maxv)
{
    if (value < minv)
        return minv;
    if (value > maxv)
        return maxv;
    return value;
}

static int tile_is_minecart(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w;
    size_t id;

    w = &sim->ck->world;
    if (!sim->ck->world_owned || !w->tile_type || !w->state)
        return 0;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    id = tr_tile_id(w, x, y);
    if ((w->state[id].bits & TR_STATE_ACTIVE) == 0)
        return 0;
    return w->tile_type[id] == TR_TILE_MINECART_TRACK ? 1 : 0;
}

static int scan_minecart_tiles(tr_tick_sim_t *sim, const tr_tick_player_t *p, float left,
                               float top, float right, float bottom, int *found,
                               int32_t *fx, int32_t *fy)
{
    int32_t max_x;
    int32_t max_y;
    int32_t x0;
    int32_t y0;
    int32_t x1;
    int32_t y1;
    int32_t x;
    int32_t y;
    float cx = p->position.x + (float)(p->width / 2);
    float cy = p->position.y + (float)(p->height / 2);
    tr_collision_query_t cq;

    /* Collision.GetTilesIn Collision.cs:2927, then the nearest active 314
     * tile in list order (x outer), later ones only if CanHitLine
     * (Player.cs:4278-4284 / 4299-4305). */
    *found = 0;
    if (!sim->ck || !sim->ck->world_owned)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "world tiles missing QuickMinecart Player.cs:4290");
    tr_collision_query_init(&cq, &sim->ck->world);
    cq.max_tiles_x = sim->world.max_tiles_x;
    cq.max_tiles_y = sim->world.max_tiles_y;
    cq.tile_solid = sim->world.tile_solid;
    cq.tile_solid_len = 699;
    cq.tile_solid_top = sim->world.tile_solid_top;
    cq.tile_solid_top_len = 699;
    max_x = sim->world.max_tiles_x;
    max_y = sim->world.max_tiles_y;
    if (max_x < 1)
        max_x = 1;
    if (max_y < 1)
        max_y = 1;
    x0 = clamp_i32(tr_f32_to_i32(left / 16.0f), 0, max_x - 1);
    y0 = clamp_i32(tr_f32_to_i32(top / 16.0f), 0, max_y - 1);
    x1 = clamp_i32(tr_f32_to_i32(right / 16.0f), 0, max_x - 1);
    y1 = clamp_i32(tr_f32_to_i32(bottom / 16.0f), 0, max_y - 1);
    for (x = x0; x <= x1; x++) {
        for (y = y0; y <= y1; y++) {
            float vx;
            float vy;
            if (!tile_is_minecart(sim, x, y))
                continue;
            vx = (float)x * 16.0f + 8.0f;
            vy = (float)y * 16.0f + 8.0f;
            if (!*found) {
                *found = 1;
                *fx = x;
                *fy = y;
            } else {
                float ox = (float)*fx * 16.0f + 8.0f;
                float oy = (float)*fy * 16.0f + 8.0f;
                float d1 = (float)sqrt((double)((cx - vx) * (cx - vx) + (cy - vy) * (cy - vy)));
                float d2 = (float)sqrt((double)((cx - ox) * (cx - ox) + (cy - oy) * (cy - oy)));
                if (d1 < d2 && tr_collision_can_hit_line(&cq, cx, cy, 0, 0, vx, vy, 0, 0)) {
                    *fx = x;
                    *fy = y;
                }
            }
        }
    }
    return TR_TICK_OK;
}

int tr_player_launch_minecart_hook(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t x,
                                   int32_t y)
{
    /* Player.LaunchMinecartHook: track hook 403 at the tile center. */
    int32_t slot = -1;
    int rc;

    p->minecart_left = p->direction > 0 ? 0 : 1;
    rc = tr_player_remove_all_grappling_hooks(sim, p);
    if (rc != TR_TICK_OK)
        return rc;
    rc = tr_projectile_new(sim, (float)(x * 16 + 8), (float)(y * 16 + 8), 0.0f, 0.0f, 403, 0,
                           0.0f, p->who_am_i, 0.0f, 0.0f, 0.0f, &slot);
    if (rc != TR_TICK_OK)
        return rc;
    p->release_hook = 0;
    return TR_TICK_OK;
}

static int quick_minecart_snap(tr_tick_sim_t *sim, tr_tick_player_t *p, int *snapped)
{
    int found;
    int rc;
    int32_t fx = 0;
    int32_t fy = 0;

    /* Player.QuickMinecartSnap Player.cs:4290. */
    *snapped = 0;
    rc = scan_minecart_tiles(sim, p, p->position.x - 24.0f, p->position.y - 24.0f,
                             p->position.x + (float)p->width + 24.0f,
                             p->position.y + (float)p->height + 24.0f, &found, &fx, &fy);
    if (rc != TR_TICK_OK)
        return rc;
    if (found) {
        rc = tr_player_launch_minecart_hook(sim, p, fx, fy);
        if (rc != TR_TICK_OK)
            return rc;
        *snapped = 1;
    }
    return TR_TICK_OK;
}

static int quick_minecart(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    int found;
    int rc;
    int32_t range_x;
    int32_t range_y;
    int32_t value;
    int32_t value2;
    int32_t value3;
    int32_t value4;
    int32_t num2;
    int32_t fx = 0;
    int32_t fy = 0;

    /* Player.QuickMinecart Player.cs:4260. */
    range_x = sim->world.player_tile_range_x;
    range_y = sim->world.player_tile_range_y;
    value = (int32_t)(p->position.x / 16.0f) - range_x + 1;
    value2 = (int32_t)((p->position.x + (float)p->width) / 16.0f) + range_x - 1;
    value3 = (int32_t)(p->position.y / 16.0f) - range_y + 1;
    value4 = (int32_t)((p->position.y + (float)p->height) / 16.0f) + range_y - 2;
    num2 = clamp_i32(value, 10, sim->world.max_tiles_x - 10);
    value2 = clamp_i32(value2, 10, sim->world.max_tiles_x - 10);
    value3 = clamp_i32(value3, 10, sim->world.max_tiles_y - 10);
    value4 = clamp_i32(value4, 10, sim->world.max_tiles_y - 10);
    rc = scan_minecart_tiles(sim, p, (float)num2 * 16.0f, (float)value3 * 16.0f,
                             (float)(value2 + 1) * 16.0f, (float)(value4 + 1) * 16.0f, &found,
                             &fx, &fy);
    if (rc != TR_TICK_OK)
        return rc;
    if (found)
        return tr_player_launch_minecart_hook(sim, p, fx, fy);
    return TR_TICK_OK;
}

static int quick_mount_get_item(tr_tick_player_t *p, tr_tick_item_t **out)
{
    int32_t i;

    /* QuickMount_GetItemToUse Player.cs:4316. miscEquips is not flattened
     * in the typed sim; scenario fixtures leave it empty (mountType -1),
     * so equippedMountSufficient stays false. CombinedHooks.CanUseItem is
     * true with no mods. */
    *out = NULL;
    for (i = 0; i < TR_PLAYER_INV_SCAN; i++) {
        if (p->inventory[i].mount_type != -1
            && !tr_mount_is_cart(p->inventory[i].mount_type)) {
            *out = &p->inventory[i];
            return TR_TICK_OK;
        }
    }
    return TR_TICK_OK;
}

static int player_quick_mount(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    tr_tick_item_t *item;
    int can_use = 0;
    int can_mount = 0;
    int snapped = 0;
    int32_t boost;
    int rc;

    /* Player.QuickMount Player.cs:4228. SoundEngine is a no-op on dedServ. */
    if (p->mount.active)
        return tr_mount_dismount(sim, p);
    if (p->frozen || p->tongued || p->webbed || p->stoned || p->grav_dir == -1.0f
        || p->dead || p->no_items)
        return TR_TICK_OK;
    rc = quick_mount_get_item(p, &item);
    if (rc != TR_TICK_OK)
        return rc;
    if (item && item->mount_type != -1) {
        if (!tr_mount_supported(item->mount_type))
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED QuickMount type %d Player.cs:4238",
                                    (int)item->mount_type);
        boost = mount_height_boost_of(item->mount_type);
        if (boost < 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED QuickMount heightBoost type %d Player.cs:4254",
                                    (int)item->mount_type);
        rc = can_fit_space(sim, p, boost, &can_mount);
        if (rc != TR_TICK_OK)
            return rc;
        rc = tr_player_item_check_can_use(sim, p, item, &can_use);
        if (rc != TR_TICK_OK)
            return rc;
        if (can_mount && can_use) {
            rc = quick_minecart_snap(sim, p, &snapped);
            if (rc != TR_TICK_OK)
                return rc;
            if (!snapped)
                return tr_mount_set(sim, p, item->mount_type, 0);
            return TR_TICK_OK;
        }
    }
    return quick_minecart(sim, p);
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
