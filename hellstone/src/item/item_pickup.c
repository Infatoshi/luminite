/* Pickup helpers reached from Player.GrabItems / Item.FindOwner.
 * Census: Player.cs 28717 CanAcceptItemIntoInventory, 28725 GrabItems,
 * 28833 PickupItem, 28873 GetItem, 28903 GetItemGrabRange, 32298 ItemSpace.
 */

#include "terraria/item/item.h"
#include "terraria/player/player.h"

#include "terraria/player_helper.h"
#include "terraria/tables/item_sets.h"
#include "terraria/tables/recipes.h"

#include <math.h>
#include <string.h>

enum {
    TR_ITEM_WORLD_MAX = 400,
    TR_OWNED_CAP = 64,
    TR_BANK4_SLOTS = 40,
    TR_PLAYER_BUFF_CAP = 44,
    TR_VOID_BAG = 4131,
    TR_HEART_HEAL = 20,
    TR_STAR_MANA = 100,
    TR_CLOVER_MANA = 50,
    TR_NEBULA_BUFF_TIME = 480
};

typedef struct {
    int32_t net_id;
    int32_t stack;
} tr_owned_item_t;

int tr_item_is_a_coin(int32_t type)
{
    /* Item.cs 865-871: (uint)(type - 71) <= 3u */
    return ((uint32_t)type - 71u) <= 3u;
}

int tr_item_can_combine_stack_in_world(const tr_tick_item_t *it)
{
    int32_t t;
    if (!it)
        return 0;
    t = it->type;
    /* Item.cs 50037-50046 */
    if (t == 75)
        return 0;
    if (it->create_tile < 0 && it->create_wall <= 0
        && (it->ammo <= 0 || it->not_ammo)
        && !it->consumable
        && (t < 205 || t > 207)
        && t != 1128 && t != 530
        && it->dye <= 0
        && !(it->paint > 0 || it->paint_coating > 0))
        return it->material ? 1 : 0;
    return 1;
}

int tr_item_can_accept_into_inventory(const tr_tick_sim_t *sim, int32_t player_slot,
                                      const tr_tick_item_t *item)
{
    const tr_tick_player_t *p;
    if (!sim || !item)
        return 0;
    if (player_slot < 0 || player_slot >= sim->player_count
        || player_slot >= TR_TICK_SIM_PLAYER_CAP)
        return 0;
    p = &sim->players[player_slot];
    /* Player.cs 28717-28722 */
    if (p->prevent_all_item_pickups)
        return tr_item_sets_ignores_encumbering_stone(item->type);
    return 1;
}

int32_t tr_item_player_grab_range(const tr_tick_sim_t *sim, int32_t player_slot,
                                  const tr_tick_item_t *item)
{
    tr_player_grab_state_t st;
    const tr_tick_player_t *p;
    if (!sim || !item)
        return 0;
    if (player_slot < 0 || player_slot >= sim->player_count
        || player_slot >= TR_TICK_SIM_PLAYER_CAP)
        return 0;
    p = &sim->players[player_slot];
    st.gold_ring = p->gold_ring ? 1 : 0;
    st.mana_magnet = p->mana_magnet ? 1 : 0;
    st.life_magnet = p->life_magnet ? 1 : 0;
    st.treasure_magnet = p->treasure_magnet ? 1 : 0;
    st.difficulty = p->difficulty;
    return tr_player_get_item_grab_range(&st, item->type);
}

static int zone_bit(tr_tick_bits_byte_t b, int bit)
{
    return (int)((b.value >> bit) & 1u);
}

static int rect_intersects(int ax, int ay, int aw, int ah,
                           int bx, int by, int bw, int bh)
{
    /* Microsoft.Xna.Framework.Rectangle.Intersects */
    return ax < bx + bw && ax + aw > bx && ay < by + bh && ay + ah > by;
}

static int item_is_the_same_as(const tr_tick_item_t *a, const tr_tick_item_t *b)
{
    /* Item.cs 50699 */
    if (!a || !b)
        return 0;
    if (a->net_id == b->net_id)
        return a->type == b->type;
    return 0;
}

static int item_paint_or_coating(const tr_tick_item_t *it)
{
    /* Item.cs 834 */
    if (it->paint <= 0)
        return it->paint_coating > 0;
    return 1;
}

static int item_fits_ammo_slot(const tr_tick_item_t *it)
{
    /* Item.cs 3230 */
    if ((it->type != 0 && it->ammo <= 0 && it->bait <= 0 && it->type != 530
         && it->type != 849 && !item_paint_or_coating(it)) || it->not_ammo)
        return it->type == 353;
    return 1;
}

static int item_can_fill_empty_ammo_slot(const tr_tick_item_t *it)
{
    /* Item.cs 3238 */
    if (it->bait <= 0 && !item_paint_or_coating(it) && it->type != 353
        && it->type != 849 && it->type != 169 && it->type != 75 && it->type != 23
        && it->type != 408 && it->type != 370 && it->type != 1246)
        return !it->not_ammo;
    return 0;
}

static int item_can_stack(const tr_tick_item_t *dest, const tr_tick_item_t *src)
{
    /* ItemLoader.CanStack ItemLoader.cs 1520 */
    if (dest->prefix != src->prefix)
        return 0;
    return 1;
}

static int try_stack_items(tr_tick_item_t *dest, tr_tick_item_t *src, int32_t *ntrans)
{
    int32_t num;
    /* ItemLoader.TryStackItems ItemLoader.cs 1561 */
    if (!item_can_stack(dest, src))
        return 0;
    num = src->stack;
    if (num > dest->max_stack - dest->stack)
        num = dest->max_stack - dest->stack;
    /* World pickup never stacks onto Main.mouseItem, so the split-to-hand
     * exception in ItemLoader.StackItems does not apply. */
    if (src->favorited) {
        dest->favorited = 1;
        src->favorited = 0;
    }
    if (dest->shop_custom_price != src->shop_custom_price)
        dest->shop_custom_price = 0;
    dest->stack += num;
    src->stack -= num;
    if (ntrans)
        *ntrans = num;
    return 1;
}

static int can_item_slot_accept(const tr_tick_item_t *slot, const tr_tick_item_t *item)
{
    int vanilla;
    /* Player.cs 32353 */
    if (slot->type == 0)
        return 1;
    vanilla = 0;
    if (slot->stack < slot->max_stack && item_is_the_same_as(item, slot))
        vanilla = 1;
    if (vanilla && item_can_stack(slot, item))
        return 1;
    return 0;
}

static int can_go_into_ammo_on_pickup(const tr_tick_item_t *slot,
                                      const tr_tick_item_t *item)
{
    /* Player.cs 32368 */
    if (!item_can_fill_empty_ammo_slot(item) && slot->type == 0)
        return 0;
    return can_item_slot_accept(slot, item);
}

static int player_has_item(const tr_tick_player_t *p, int32_t type)
{
    int i;
    /* Player.cs 46199 */
    for (i = 0; i < 58; i++) {
        if (type == p->inventory[i].type && p->inventory[i].stack > 0)
            return 1;
    }
    return 0;
}

static int void_vault_enabled(const tr_tick_player_t *p)
{
    /* Player.IsVoidVaultEnabled Player.cs 2722. */
    return zone_bit(p->void_vault_info, 0);
}

static int can_void_vault_accept(const tr_tick_item_t *item)
{
    /* Player.CanVoidVaultAccept Player.cs 32551. */
    if (item->quest_item)
        return 0;
    if (item->type == 3822)
        return 0;
    return 1;
}

static int combat_text_new(tr_tick_sim_t *sim, const tr_tick_player_t *p)
{
    int32_t w;
    int32_t h;
    int32_t xmin;
    int32_t xmax;
    int32_t ymin;
    int32_t ymax;

    /* CombatText.NewText CombatText.cs 42-68. netMode 2 returns 100 with
     * no draws. The dedicated-server identity is netMode 0, so the two
     * Next draws still run. combatText is schema-skipped presentation. */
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

static int32_t clamp_nebula_level(int32_t v)
{
    float x;

    /* MathHelper.Clamp(v + 1, 0f, 3f) then (int). Player.cs 47526. */
    x = (float)(v + 1);
    if (x < 0.0f)
        return 0;
    if (x > 3.0f)
        return 3;
    return (int32_t)x;
}

static int nebula_levelup(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t type)
{
    int32_t i;
    int32_t time_to_add;

    /* Player.NebulaLevelup Player.cs 47513. */
    if (p->who_am_i != sim->world.my_player)
        return TR_TICK_OK;
    time_to_add = TR_NEBULA_BUFF_TIME;
    for (i = 0; i < TR_PLAYER_BUFF_CAP; i++) {
        if (p->buff_type[i] >= type && p->buff_type[i] < type + 3)
            tr_player_del_buff(p, i);
    }
    switch (type) {
    case 173:
        p->nebula_level_life = clamp_nebula_level(p->nebula_level_life);
        return tr_player_add_buff(sim, p, type + p->nebula_level_life - 1,
                                  time_to_add, 0);
    case 176:
        p->nebula_level_mana = clamp_nebula_level(p->nebula_level_mana);
        return tr_player_add_buff(sim, p, type + p->nebula_level_mana - 1,
                                  time_to_add, 0);
    case 179:
        p->nebula_level_damage = clamp_nebula_level(p->nebula_level_damage);
        return tr_player_add_buff(sim, p, type + p->nebula_level_damage - 1,
                                  time_to_add, 0);
    default:
        return TR_TICK_OK;
    }
}

static tr_ck_value_t *ck_named(tr_ck_section_t *sec, const char *name)
{
    int32_t i;
    if (!sec || !name)
        return NULL;
    for (i = 0; i < sec->field_count; i++) {
        if (sec->fields[i].name && strcmp(sec->fields[i].name, name) == 0)
            return &sec->fields[i].value;
    }
    return NULL;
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

static int guide_item_is_air(tr_tick_sim_t *sim)
{
    tr_ck_value_t *v;
    tr_ck_value_t *t;
    if (!sim->ck)
        return 1;
    v = ck_named(&sim->ck->bin_section[0], "Main.guideItem");
    if (!v || v->kind == TR_CK_KIND_NULL)
        return 1;
    t = ck_obj_field(v, "type");
    if (t && t->kind == TR_CK_KIND_I32 && t->u.i32 != 0)
        return 0;
    t = ck_obj_field(v, "stack");
    if (t && t->kind == TR_CK_KIND_I32 && t->u.i32 <= 0)
        return 1;
    t = ck_obj_field(v, "type");
    if (t && t->kind == TR_CK_KIND_I32)
        return t->u.i32 == 0;
    return 1;
}

static int owned_add(tr_owned_item_t *owned, int *n, int32_t net_id, int32_t stack)
{
    int i;
    if (stack <= 0)
        return 0;
    for (i = 0; i < *n; i++) {
        if (owned[i].net_id == net_id) {
            owned[i].stack += stack;
            return 0;
        }
    }
    if (*n >= TR_OWNED_CAP)
        return -1;
    owned[*n].net_id = net_id;
    owned[*n].stack = stack;
    (*n)++;
    return 0;
}

static int32_t owned_get(const tr_owned_item_t *owned, int n, int32_t net_id)
{
    int i;
    for (i = 0; i < n; i++) {
        if (owned[i].net_id == net_id)
            return owned[i].stack;
    }
    return 0;
}

static int recipe_find(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    tr_owned_item_t owned[TR_OWNED_CAP];
    int nowned = 0;
    int32_t old_recipe;
    float focus_y;
    int32_t i;
    int32_t j;
    int rc;

    /* Recipe.FindRecipes Recipe.cs 443. Popup is suppressed; recipes still
     * rewrite Main.availableRecipe. */
    if (p->chest != -1) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Recipe.FindRecipes open chest Recipe.cs:559");
    }
    if (!guide_item_is_air(sim)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Recipe.CollectGuideRecipes Recipe.cs:613");
    }
    old_recipe = sim->world.available_recipe[sim->world.focus_recipe];
    focus_y = sim->world.available_recipe_y[sim->world.focus_recipe];
    for (i = 0; i < 3000; i++)
        sim->world.available_recipe[i] = 0;
    sim->world.num_available_recipes = 0;

    for (i = 0; i < 58; i++) {
        if (p->inventory[i].stack > 0) {
            rc = owned_add(owned, &nowned, p->inventory[i].net_id, p->inventory[i].stack);
            if (rc != 0) {
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented Recipe.CollectItems overflow Recipe.cs:596");
            }
        }
    }
    /* Recipe.CollectItemsToCraftWithFrom Recipe.cs 555-556. */
    if (player_has_item(p, TR_VOID_BAG) && p->chest != -5) {
        for (i = 0; i < TR_BANK4_SLOTS; i++) {
            if (p->bank4_item[i].stack > 0) {
                rc = owned_add(owned, &nowned, p->bank4_item[i].net_id,
                               p->bank4_item[i].stack);
                if (rc != 0) {
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                            "unimplemented Recipe.CollectItems void bag overflow Recipe.cs:556");
                }
            }
        }
    }

    for (i = 0; i < TR_RECIPES_COUNT; i++) {
        int ok;
        if (tr_recipes_create_item_type(i) == 0)
            break;
        if (tr_recipes_disabled(i))
            continue;
        ok = 1;
        for (j = 0; j < tr_recipes_required_tile_count(i); j++) {
            int32_t tile = tr_recipes_required_tile_at(i, j);
            if (tile == -1)
                break;
            if (tile < 0 || tile >= 699 || !p->adj_tile[tile]) {
                ok = 0;
                break;
            }
        }
        if (!ok)
            continue;
        if (tr_recipes_need_water(i) && !p->adj_water)
            continue;
        if (tr_recipes_need_honey(i) && !p->adj_honey)
            continue;
        if (tr_recipes_need_lava(i) && !p->adj_lava)
            continue;
        if (tr_recipes_need_snow_biome(i) && !zone_bit(p->zone1, 5))
            continue;
        if (tr_recipes_need_graveyard_biome(i) && !zone_bit(p->zone4, 6))
            continue;
        if (tr_recipes_condition_names_count(i) > 0) {
            /* WorldZenith and other named conditions beyond the five
             * PlayerMeetsEnvironmentConditions flags. Recipe.cs 532. */
            int k;
            int extra = 0;
            for (k = 0; k < tr_recipes_condition_names_count(i); k++) {
                const char *nm = tr_recipes_condition_names_at(i, k);
                if (nm && strcmp(nm, "Conditions.WorldZenith") == 0) {
                    if (!(sim->world.remix_world && sim->world.get_good_world))
                        extra = 1;
                    continue;
                }
                if (nm && (strcmp(nm, "Conditions.NearWater") == 0
                           || strcmp(nm, "Conditions.NearHoney") == 0
                           || strcmp(nm, "Conditions.NearLava") == 0
                           || strcmp(nm, "Conditions.InSnow") == 0
                           || strcmp(nm, "Conditions.InGraveyard") == 0))
                    continue;
                extra = 1;
            }
            if (extra)
                continue;
        }
        for (j = 0; j < tr_recipes_required_item_count(i); j++) {
            int32_t need_type = tr_recipes_required_item_type(i, j);
            int32_t need_stack = tr_recipes_required_item_stack(i, j);
            if (need_type == 0)
                break;
            if (owned_get(owned, nowned, need_type) < need_stack) {
                ok = 0;
                break;
            }
        }
        if (!ok)
            continue;
        if (sim->world.num_available_recipes >= 3000) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented Recipe.AddToAvailableRecipes overflow Recipe.cs:482");
        }
        sim->world.available_recipe[sim->world.num_available_recipes] = i;
        sim->world.num_available_recipes++;
    }

    for (i = 0; i < sim->world.num_available_recipes; i++) {
        if (old_recipe == sim->world.available_recipe[i]) {
            sim->world.focus_recipe = i;
            break;
        }
    }
    if (sim->world.focus_recipe >= sim->world.num_available_recipes)
        sim->world.focus_recipe = sim->world.num_available_recipes - 1;
    if (sim->world.focus_recipe < 0)
        sim->world.focus_recipe = 0;
    {
        float num = sim->world.available_recipe_y[sim->world.focus_recipe] - focus_y;
        for (i = 0; i < 3000; i++)
            sim->world.available_recipe_y[i] -= num;
    }
    return TR_TICK_OK;
}

static int do_coins(tr_tick_sim_t *sim, tr_tick_player_t *p, int i)
{
    /* Player.cs 32376. Body lives in coins.c. */
    return tr_player_do_coins(sim, p, i);
}

int tr_item_player_item_space(tr_tick_sim_t *sim, int32_t player_slot,
                              const tr_tick_item_t *item, int *can_take,
                              int *to_void_vault)
{
    tr_tick_player_t *p;
    int32_t num;
    int32_t i;
    int take = 0;
    int vault = 0;

    if (!sim || !item || !can_take || !to_void_vault)
        return TR_TICK_ERR_ARG;
    if (player_slot < 0 || player_slot >= sim->player_count
        || player_slot >= TR_TICK_SIM_PLAYER_CAP)
        return TR_TICK_ERR_SLOT;
    p = &sim->players[player_slot];
    /* Player.cs 32298 */
    if (tr_item_sets_is_apickup(item->type)) {
        *can_take = 1;
        *to_void_vault = 0;
        return TR_TICK_OK;
    }
    if (item->unique_stack && player_has_item(p, item->type)) {
        *can_take = 0;
        *to_void_vault = 0;
        return TR_TICK_OK;
    }
    num = 50;
    if (tr_item_is_a_coin(item->type))
        num = 54;
    for (i = 0; i < num; i++) {
        if (can_item_slot_accept(&p->inventory[i], item)) {
            take = 1;
            break;
        }
    }
    if (!take && item->ammo > 0 && !item->not_ammo) {
        for (i = 54; i < 58; i++) {
            if (can_go_into_ammo_on_pickup(&p->inventory[i], item)) {
                take = 1;
                break;
            }
        }
    }
    if (!take) {
        for (i = 54; i < 58; i++) {
            if (p->inventory[i].type > 0
                && p->inventory[i].stack < p->inventory[i].max_stack
                && item_is_the_same_as(item, &p->inventory[i])
                && item_can_stack(&p->inventory[i], item)) {
                take = 1;
                break;
            }
        }
    }
    if (!take) {
        /* Player.ItemSpaceForCofveve Player.cs 32336. */
        if (void_vault_enabled(p) && can_void_vault_accept(item)) {
            for (i = 0; i < TR_BANK4_SLOTS; i++) {
                if (can_item_slot_accept(&p->bank4_item[i], item)) {
                    take = 1;
                    vault = 1;
                    break;
                }
            }
        }
    }
    *can_take = take;
    *to_void_vault = vault;
    return TR_TICK_OK;
}

static int fill_into_occupied(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t plr,
                              tr_tick_item_t *new_item, tr_tick_item_t *ret, int i,
                              int *done)
{
    int32_t ntrans = 0;
    int rc;
    *done = 0;
    /* Player.cs 32608 */
    if (!(p->inventory[i].type > 0 && p->inventory[i].stack < p->inventory[i].max_stack
          && item_is_the_same_as(ret, &p->inventory[i])))
        return TR_TICK_OK;
    if (!try_stack_items(&p->inventory[i], ret, &ntrans))
        return TR_TICK_OK;
    (void)new_item;
    (void)ntrans;
    rc = do_coins(sim, p, i);
    if (rc != TR_TICK_OK)
        return rc;
    if (plr == sim->world.my_player) {
        rc = recipe_find(sim, p);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (ret->stack <= 0)
        *done = 1;
    return TR_TICK_OK;
}

static int fill_empty(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t plr,
                      tr_tick_item_t *new_item, tr_tick_item_t *ret, int i,
                      int *done)
{
    int rc;
    *done = 0;
    /* Player.cs 32689 */
    if (p->inventory[i].type != 0)
        return TR_TICK_OK;
    if (new_item->type == 5095) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented LucyAxeMessage Player.cs:32709");
    }
    ret->shimmered = 0;
    p->inventory[i] = *ret;
    rc = do_coins(sim, p, i);
    if (rc != TR_TICK_OK)
        return rc;
    if (plr == sim->world.my_player) {
        rc = recipe_find(sim, p);
        if (rc != TR_TICK_OK)
            return rc;
    }
    *done = 1;
    return TR_TICK_OK;
}

static int fill_ammo(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t plr,
                     tr_tick_item_t *new_item, int *emptied)
{
    int32_t i;
    int32_t ntrans;
    int rc;
    *emptied = 0;
    /* Player.cs 32393 */
    for (i = 54; i < 58; i++) {
        if (p->inventory[i].type <= 0 || p->inventory[i].stack >= p->inventory[i].max_stack
            || !item_is_the_same_as(new_item, &p->inventory[i]))
            continue;
        if (!try_stack_items(&p->inventory[i], new_item, &ntrans))
            continue;
        rc = do_coins(sim, p, i);
        if (rc != TR_TICK_OK)
            return rc;
        if (plr == sim->world.my_player) {
            rc = recipe_find(sim, p);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (new_item->stack <= 0) {
            *emptied = 1;
            return TR_TICK_OK;
        }
    }
    if (item_can_fill_empty_ammo_slot(new_item)) {
        for (i = 54; i < 58; i++) {
            if (p->inventory[i].type == 0) {
                new_item->shimmered = 0;
                p->inventory[i] = *new_item;
                rc = do_coins(sim, p, i);
                if (rc != TR_TICK_OK)
                    return rc;
                if (plr == sim->world.my_player) {
                    rc = recipe_find(sim, p);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
                *emptied = 1;
                return TR_TICK_OK;
            }
        }
    }
    return TR_TICK_OK;
}

static int fill_into_occupied_void_bag(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                       tr_tick_item_t *ret, int i, int *done)
{
    int32_t ntrans = 0;

    *done = 0;
    /* Player.GetItem_FillIntoOccupiedSlot_VoidBag Player.cs 32563. */
    (void)sim;
    if (!(p->bank4_item[i].type > 0
          && p->bank4_item[i].stack < p->bank4_item[i].max_stack
          && item_is_the_same_as(ret, &p->bank4_item[i])))
        return TR_TICK_OK;
    if (!try_stack_items(&p->bank4_item[i], ret, &ntrans))
        return TR_TICK_OK;
    /* SoundEngine and PopupText are presentation; PickupItemFromWorld
     * HandlePostAction is null. No DoCoins / FindRecipes on this arm. */
    (void)ntrans;
    if (ret->stack <= 0)
        *done = 1;
    return TR_TICK_OK;
}

static int fill_empty_void_bag(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t plr,
                               tr_tick_item_t *new_item, tr_tick_item_t *ret, int i,
                               int *done)
{
    int rc;

    *done = 0;
    /* Player.GetItem_FillEmptyInventorySlot_VoidBag Player.cs 32665. */
    if (p->bank4_item[i].type != 0)
        return TR_TICK_OK;
    ret->shimmered = 0;
    p->bank4_item[i] = *ret;
    /* DoCoins(i) still indexes inventory, not bank4. Player.cs 32680. */
    rc = do_coins(sim, p, i);
    if (rc != TR_TICK_OK)
        return rc;
    if (plr == sim->world.my_player) {
        rc = recipe_find(sim, p);
        if (rc != TR_TICK_OK)
            return rc;
    }
    (void)new_item;
    *done = 1;
    return TR_TICK_OK;
}

static int get_item_void_vault(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t plr,
                               tr_tick_item_t *item, int *done)
{
    int32_t i;
    int rc;
    int slot_done;

    *done = 0;
    /* Player.GetItem_VoidVault Player.cs 32533. */
    if (!can_void_vault_accept(item))
        return TR_TICK_OK;
    for (i = 0; i < TR_BANK4_SLOTS; i++) {
        rc = fill_into_occupied_void_bag(sim, p, item, (int)i, &slot_done);
        if (rc != TR_TICK_OK)
            return rc;
        if (slot_done) {
            *done = 1;
            return TR_TICK_OK;
        }
    }
    for (i = 0; i < TR_BANK4_SLOTS; i++) {
        rc = fill_empty_void_bag(sim, p, plr, item, item, (int)i, &slot_done);
        if (rc != TR_TICK_OK)
            return rc;
        if (slot_done) {
            *done = 1;
            return TR_TICK_OK;
        }
    }
    return TR_TICK_OK;
}

static int get_item(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t plr,
                    tr_tick_item_t *new_item, int *consumed)
{
    int is_coin;
    int32_t num;
    int32_t num2;
    int32_t i;
    int done;
    int emptied;
    int rc;

    *consumed = 0;
    is_coin = tr_item_is_a_coin(new_item->type);
    /* Player.cs 32475. PickupItemFromWorld: NoText false, void vault true. */
    num = 50;
    if (new_item->no_grab_delay > 0)
        return TR_TICK_OK;
    num2 = 0;
    if (new_item->unique_stack && player_has_item(p, new_item->type))
        return TR_TICK_OK;
    if (is_coin) {
        num2 = -4;
        num = 54;
    }
    if (item_fits_ammo_slot(new_item)) {
        rc = fill_ammo(sim, p, plr, new_item, &emptied);
        if (rc != TR_TICK_OK)
            return rc;
        if (emptied || new_item->type == 0 || new_item->stack == 0) {
            *consumed = 1;
            return TR_TICK_OK;
        }
    }
    for (i = num2; i < 50; i++) {
        int32_t num3 = i;
        if (num3 < 0)
            num3 = 54 + i;
        rc = fill_into_occupied(sim, p, plr, new_item, new_item, num3, &done);
        if (rc != TR_TICK_OK)
            return rc;
        if (done) {
            *consumed = 1;
            return TR_TICK_OK;
        }
    }
    if (!is_coin && new_item->use_style != 0) {
        for (i = 0; i < 10; i++) {
            rc = fill_empty(sim, p, plr, new_item, new_item, i, &done);
            if (rc != TR_TICK_OK)
                return rc;
            if (done) {
                *consumed = 1;
                return TR_TICK_OK;
            }
        }
    }
    if (new_item->favorited) {
        for (i = 0; i < num; i++) {
            rc = fill_empty(sim, p, plr, new_item, new_item, i, &done);
            if (rc != TR_TICK_OK)
                return rc;
            if (done) {
                *consumed = 1;
                return TR_TICK_OK;
            }
        }
    } else {
        for (i = num - 1; i >= 0; i--) {
            rc = fill_empty(sim, p, plr, new_item, new_item, i, &done);
            if (rc != TR_TICK_OK)
                return rc;
            if (done) {
                *consumed = 1;
                return TR_TICK_OK;
            }
        }
    }
    if (void_vault_enabled(p) && can_void_vault_accept(new_item)) {
        rc = get_item_void_vault(sim, p, plr, new_item, &done);
        if (rc != TR_TICK_OK)
            return rc;
        if (done) {
            *consumed = 1;
            return TR_TICK_OK;
        }
    }
    return TR_TICK_OK;
}

int tr_item_player_pickup(tr_tick_sim_t *sim, int32_t player_slot, int32_t item_slot)
{
    tr_tick_player_t *p;
    tr_tick_item_t *it;
    int consumed = 0;
    int rc;

    if (!sim)
        return TR_TICK_ERR_ARG;
    if (player_slot < 0 || player_slot >= sim->player_count
        || player_slot >= TR_TICK_SIM_PLAYER_CAP)
        return TR_TICK_ERR_SLOT;
    if (item_slot < 0 || item_slot >= TR_ITEM_WORLD_MAX || item_slot >= sim->item_count)
        return TR_TICK_ERR_SLOT;
    p = &sim->players[player_slot];
    it = &sim->items[item_slot];
    /* Player.PickupItem Player.cs 28833. SoundEngine is a no-op under
     * Main.dedServ (SoundEngine.cs 87). The nebula arm replaces the local
     * item then falls through to the heart/star/clover/GetItem chain. */
    if (tr_item_sets_nebula_pickup(it->type)) {
        int32_t buff = it->buff_type;

        tr_item_construct_new(it);
        if (sim->world.net_mode == 1) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented Player.PickupItem nebula netMode 1 Player.cs:28839");
        }
        rc = nebula_levelup(sim, p, buff);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (it->type == 58 || it->type == 1734 || it->type == 1867) {
        /* Player.Heal Player.cs 28887 then HealEffect 3173. */
        p->stat_life += TR_HEART_HEAL;
        if (sim->world.my_player == p->who_am_i) {
            rc = combat_text_new(sim, p);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (p->stat_life > p->stat_life_max2)
            p->stat_life = p->stat_life_max2;
        tr_item_construct_new(it);
        return TR_TICK_OK;
    }
    if (it->type == 184 || it->type == 1735 || it->type == 1868) {
        p->stat_mana += TR_STAR_MANA;
        if (sim->world.my_player == p->who_am_i) {
            rc = combat_text_new(sim, p);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (p->stat_mana > p->stat_mana_max2)
            p->stat_mana = p->stat_mana_max2;
        tr_item_construct_new(it);
        return TR_TICK_OK;
    }
    if (it->type == 4143) {
        p->stat_mana += TR_CLOVER_MANA;
        if (sim->world.my_player == p->who_am_i) {
            rc = combat_text_new(sim, p);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (p->stat_mana > p->stat_mana_max2)
            p->stat_mana = p->stat_mana_max2;
        tr_item_construct_new(it);
        return TR_TICK_OK;
    }
    rc = get_item(sim, p, player_slot, it, &consumed);
    if (rc != TR_TICK_OK)
        return rc;
    if (consumed)
        tr_item_construct_new(it);
    return TR_TICK_OK;
}

static void pull_item_pickup(tr_tick_player_t *p, tr_tick_item_t *it, float speed, int acc)
{
    /* Player.cs 28821 */
    float vx = it->position.x + (float)(it->width / 2);
    float vy = it->position.y + (float)(it->height / 2);
    float num = (p->position.x + (float)(p->width / 2)) - vx;
    float num2 = (p->position.y + (float)(p->height / 2)) - vy;
    float num3 = sqrtf(num * num + num2 * num2);
    num3 = speed / num3;
    num *= num3;
    num2 *= num3;
    it->velocity.x = (it->velocity.x * (float)(acc - 1) + num) / (float)acc;
    it->velocity.y = (it->velocity.y * (float)(acc - 1) + num2) / (float)acc;
}

static void pull_item_common(tr_tick_sim_t *sim, tr_tick_player_t *p, tr_tick_item_t *it,
                             float x_pull)
{
    float grab = sim->world.player_item_grab_speed;
    float grab_max = sim->world.player_item_grab_speed_max;
    /* Player.cs 28787. Double compares match the oracle float order. */
    if ((double)p->position.x + (double)p->width * 0.5
        > (double)it->position.x + (double)it->width * 0.5) {
        if (it->velocity.x < grab_max + p->velocity.x)
            it->velocity.x += grab;
        if (it->velocity.x < 0.0f)
            it->velocity.x += grab * x_pull;
    } else {
        if (it->velocity.x > 0.0f - grab_max + p->velocity.x)
            it->velocity.x -= grab;
        if (it->velocity.x > 0.0f)
            it->velocity.x -= grab * x_pull;
    }
    if ((double)p->position.y + (double)p->height * 0.5
        > (double)it->position.y + (double)it->height * 0.5) {
        if (it->velocity.y < grab_max)
            it->velocity.y += grab;
        if (it->velocity.y < 0.0f)
            it->velocity.y += grab * x_pull;
    } else {
        if (it->velocity.y > 0.0f - grab_max)
            it->velocity.y -= grab;
        if (it->velocity.y > 0.0f)
            it->velocity.y -= grab * x_pull;
    }
}

int tr_tick_player_grab_items(tr_tick_sim_t *sim, int32_t slot)
{
    tr_tick_player_t *p;
    int32_t i;
    int32_t j;
    int32_t nitem;
    int rc;

    if (!sim)
        return TR_TICK_ERR_ARG;
    if (slot < 0 || slot >= sim->player_count || slot >= TR_TICK_SIM_PLAYER_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT, "player slot %d", (int)slot);
    p = &sim->players[slot];
    if (!p->active)
        return TR_TICK_OK;
    i = slot;
    nitem = sim->item_count;
    if (nitem > TR_ITEM_WORLD_MAX)
        nitem = TR_ITEM_WORLD_MAX;
    /* Player.cs 28725 */
    for (j = 0; j < nitem; j++) {
        tr_tick_item_t *item = &sim->items[j];
        int32_t grab_range;
        int can_take = 0;
        int to_vault = 0;
        float len;
        if (!item->active || item->shimmer_time != 0.0f || item->no_grab_delay != 0
            || item->player_index_the_item_is_reserved_for != i
            || !tr_item_can_accept_into_inventory(sim, i, item))
            continue;
        if (item->shimmered) {
            len = sqrtf(item->velocity.x * item->velocity.x
                        + item->velocity.y * item->velocity.y);
            if (!((double)len < 0.2))
                continue;
        }
        grab_range = tr_item_player_grab_range(sim, i, item);
        if (rect_intersects((int)p->position.x, (int)p->position.y, p->width, p->height,
                            (int)item->position.x, (int)item->position.y,
                            item->width, item->height)) {
            if (i == sim->world.my_player
                && (p->inventory[p->selected_item].type != 0 || p->item_animation <= 0)) {
                rc = tr_item_player_pickup(sim, i, j);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            continue;
        }
        if (!rect_intersects((int)p->position.x - grab_range,
                             (int)p->position.y - grab_range,
                             p->width + grab_range * 2,
                             p->height + grab_range * 2,
                             (int)item->position.x, (int)item->position.y,
                             item->width, item->height))
            continue;
        rc = tr_item_player_item_space(sim, i, item, &can_take, &to_vault);
        if (rc != TR_TICK_OK)
            return rc;
        if (!can_take)
            continue;
        if (!tr_item_can_accept_into_inventory(sim, i, item))
            continue;
        item->shimmered = 0;
        item->being_grabbed = 1;
        if (p->difficulty == 3) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented Player.GrabItems journey range Player.cs:28759");
        }
        if (p->mana_magnet && (item->type == 184 || item->type == 1735 || item->type == 1868))
            pull_item_pickup(p, item, 12.0f, 5);
        else if (p->life_magnet && (item->type == 58 || item->type == 1734 || item->type == 1867))
            pull_item_pickup(p, item, 15.0f, 5);
        else if (tr_item_sets_nebula_pickup(item->type))
            pull_item_pickup(p, item, 12.0f, 5);
        else if (to_vault)
            pull_item_pickup(p, item, 12.0f, 5);
        else if (p->gold_ring && tr_item_is_a_coin(item->type))
            pull_item_pickup(p, item, 12.0f, 5);
        else
            pull_item_common(sim, p, item, 0.75f);
    }
    return TR_TICK_OK;
}
