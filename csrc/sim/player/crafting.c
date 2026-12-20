/* Crafting replay unit: Player.AdjTiles, Recipe.FindRecipes, Recipe.Create,
 * Main.CraftItem, Player.GetItem. Owned by this lane.
 *
 * Oracle call chain (LuminiteTickPhases.InvokeCraft):
 *   Player.AdjTiles Player.cs:29389
 *   Recipe.FindRecipes Recipe.cs:443
 *   Main.HoverOverCraftingItemButton Main.cs:36069
 *     -> TryAllowingToCraftRecipe Main.cs:36115 (empty mouse, netMode 0)
 *     -> CraftItem Main.cs:36400
 *          createItem.Clone, Prefix(-1) Item.cs:1013 (no-op if maxStack > 1)
 *          Recipe.Create Recipe.cs:155
 *          stack onto Main.mouseItem
 *   Player.GetItem Player.cs:32475 InventoryEntityToPlayerInventorySettings
 *
 * Overlap with item-pickup: GetItem / FindRecipes. Recipe.FindRecipes lives
 * in find_recipes.c so chest / void-bag / adj-tile / liquid collection is
 * shared. Recipe.Create still fail-closes those consume paths.
 */

#include "terraria/player/player.h"

#include "terraria/item/item.h"
#include "terraria/tables/item_defaults.h"
#include "terraria/tables/recipes.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/world.h"

enum {
    TR_CRAFT_INV = 59,
    TR_CRAFT_ADJ = 699,
    TR_CRAFT_VOID_BAG = 4131
};

static int item_is_air(const tr_tick_item_t *it)
{
    /* Item.IsAir Item.cs:875 */
    if (!it)
        return 1;
    if (it->type > 0)
        return it->stack <= 0;
    return 1;
}

static int item_is_the_same_as(const tr_tick_item_t *a, const tr_tick_item_t *b)
{
    /* Item.IsTheSameAs Item.cs:50699 */
    if (!a || !b)
        return 0;
    if (a->net_id == b->net_id)
        return a->type == b->type;
    return 0;
}

static void item_turn_to_air(tr_tick_item_t *it)
{
    /* Item.TurnToAir Item.cs:50735 fullReset false */
    if (!it)
        return;
    it->type = 0;
    it->stack = 0;
    it->prefix = 0;
    it->net_id = 0;
    it->dye = 0;
    it->shoot = 0;
    it->mount_type = -1;
    it->active = 0;
}

static int item_paint_or_coating(const tr_tick_item_t *it)
{
    if (it->paint <= 0)
        return it->paint_coating > 0;
    return 1;
}

static int item_fits_ammo_slot(const tr_tick_item_t *it)
{
    /* Item.FitsAmmoSlot Item.cs:3230 */
    if ((it->type != 0 && it->ammo <= 0 && it->bait <= 0 && it->type != 530
         && it->type != 849 && !item_paint_or_coating(it)) || it->not_ammo)
        return 0;
    return 1;
}

static int player_has_item(const tr_tick_player_t *p, int32_t type)
{
    int i;
    for (i = 0; i < 58; i++) {
        if (p->inventory[i].stack > 0 && p->inventory[i].type == type)
            return 1;
    }
    return 0;
}

/* RecipeGroup.ValidItems for the vanilla groups this lane's fixtures reach.
 * Wood is RegisteredId 19 (SetupRecipeGroups Recipe.cs:711). Unknown groups
 * count as zero usable items. */
static int group_contains(int32_t group_id, int32_t type)
{
    static const int32_t wood[] = {9, 619, 620, 621, 911, 1729, 2504, 2503, 5215};
    static const int32_t sand[] = {169, 408, 1246, 370, 3272, 3338, 3274, 3275};
    static const int32_t iron[] = {22, 704};
    static const int32_t frag[] = {3458, 3456, 3457, 3459};
    static const int32_t plate[] = {852, 543, 542, 541, 1151, 529, 853, 4261};
    const int32_t *ids = NULL;
    int n = 0;
    int i;
    switch (group_id) {
    case 19:
        ids = wood;
        n = (int)(sizeof(wood) / sizeof(wood[0]));
        break;
    case 20:
        ids = sand;
        n = (int)(sizeof(sand) / sizeof(sand[0]));
        break;
    case 21:
        ids = iron;
        n = (int)(sizeof(iron) / sizeof(iron[0]));
        break;
    case 22:
        ids = frag;
        n = (int)(sizeof(frag) / sizeof(frag[0]));
        break;
    case 23:
        ids = plate;
        n = (int)(sizeof(plate) / sizeof(plate[0]));
        break;
    default:
        return 0;
    }
    for (i = 0; i < n; i++) {
        if (ids[i] == type)
            return 1;
    }
    return 0;
}

static int accepted_by_groups(int row, int32_t inv_type, int32_t req_type)
{
    int i;
    int n = tr_recipes_accepted_groups_count(row);
    for (i = 0; i < n; i++) {
        int32_t g = tr_recipes_accepted_groups_at(row, i);
        if (g < 0)
            break;
        if (group_contains(g, inv_type) && group_contains(g, req_type))
            return 1;
    }
    return 0;
}

static int recipe_find(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    /* Recipe.FindRecipes Recipe.cs:443. Body in find_recipes.c. */
    return tr_recipe_find_recipes(sim, p);
}

static int tile_at(const tr_tick_sim_t *sim, int32_t x, int32_t y,
                   uint16_t *type_out, int *active_out, uint8_t *liq_out,
                   uint8_t *liq_type_out)
{
    const tr_world_t *w;
    size_t id;
    if (!sim || !sim->ck || !type_out || !active_out)
        return -1;
    w = &sim->ck->world;
    if (!sim->ck->world_owned || !w->tile_type || !w->state)
        return -1;
    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return -1;
    id = tr_tile_id(w, x, y);
    *type_out = w->tile_type[id];
    *active_out = (w->state[id].bits & TR_STATE_ACTIVE) != 0;
    if (liq_out)
        *liq_out = w->liquid ? w->liquid[id].amount : 0;
    if (liq_type_out)
        *liq_type_out = w->liquid ? (uint8_t)(w->liquid[id].flags & TR_LIQUID_TYPE_MASK) : 0;
    return 0;
}

static int adj_tiles(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    int num = 4;
    int num2 = 3;
    int32_t num3;
    int32_t num4;
    int32_t j;
    int32_t k;
    int i;
    int flag;
    int rc;

    /* Player.AdjTiles Player.cs 29396-29491 (29389 is the signature). */
    if (p->ate_artisan_bread) {
        num += 4;
        num2 += 4;
    }
    for (i = 0; i < TR_CRAFT_ADJ; i++) {
        p->old_adj_tile[i] = p->adj_tile[i];
        p->adj_tile[i] = 0;
    }
    p->old_adj_water = p->adj_water;
    p->adj_water = 0;
    p->old_adj_honey = p->adj_honey;
    p->adj_honey = 0;
    p->old_adj_lava = p->adj_lava;
    p->adj_lava = 0;
    p->old_adj_shimmer = p->adj_shimmer;
    p->adj_shimmer = 0;
    p->alchemy_table = 0;
    num3 = (int32_t)((p->position.x + (float)(p->width / 2)) / 16.0f);
    num4 = (int32_t)((p->position.y + (float)p->height) / 16.0f);
    for (j = num3 - num; j <= num3 + num; j++) {
        for (k = num4 - num2; k < num4 + num2; k++) {
            uint16_t type = 0;
            int active = 0;
            uint8_t liq = 0;
            uint8_t liq_type = 0;
            if (tile_at(sim, j, k, &type, &active, &liq, &liq_type) != 0)
                continue;
            if (active) {
                if (type >= TR_CRAFT_ADJ) {
                    /* adjTile has TileLoader.TileCount entries; no vanilla
                     * tile type reaches 699. */
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                            "Player.AdjTiles tile type %d out of range",
                                            (int)type);
                }
                p->adj_tile[type] = 1;
                switch (type) {
                case 77:
                case 302:
                    p->adj_tile[17] = 1;
                    break;
                case 133:
                    p->adj_tile[17] = 1;
                    p->adj_tile[77] = 1;
                    break;
                case 134:
                    p->adj_tile[16] = 1;
                    break;
                case 354:
                case 469:
                case 487:
                    p->adj_tile[14] = 1;
                    break;
                case 355:
                    p->adj_tile[13] = 1;
                    p->adj_tile[14] = 1;
                    p->alchemy_table = 1;
                    break;
                default:
                    break;
                }
            }
            if ((liq > 200 && liq_type == 0) || tr_tile_sets_counts_as_water_source((int32_t)type))
                p->adj_water = 1;
            if ((liq > 200 && liq_type == 2) || tr_tile_sets_counts_as_honey_source((int32_t)type))
                p->adj_honey = 1;
            if ((liq > 200 && liq_type == 1) || tr_tile_sets_counts_as_lava_source((int32_t)type))
                p->adj_lava = 1;
            if ((liq > 200 && liq_type == 3) || tr_tile_sets_counts_as_shimmer_source((int32_t)type))
                p->adj_shimmer = 1;
        }
    }
    if (!sim->world.player_inventory)
        return TR_TICK_OK;
    flag = 0;
    for (i = 0; i < TR_CRAFT_ADJ; i++) {
        if (p->old_adj_tile[i] != p->adj_tile[i]) {
            flag = 1;
            break;
        }
    }
    if (p->adj_water != p->old_adj_water)
        flag = 1;
    if (p->adj_honey != p->old_adj_honey)
        flag = 1;
    if (p->adj_lava != p->old_adj_lava)
        flag = 1;
    if (p->adj_shimmer != p->old_adj_shimmer)
        flag = 1;
    if (flag) {
        rc = recipe_find(sim, p);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int consume_for_craft(tr_tick_item_t *item, int row, int req_i, int32_t *need)
{
    int32_t req_type;
    int32_t take;
    /* Recipe.ConsumeForCraft Recipe.cs:315 */
    if (!item || !need)
        return 0;
    req_type = tr_recipes_required_item_type(row, req_i);
    if (item->stack == 0)
        return 0;
    if (!(item->net_id == req_type && item->type == req_type)
        && !accepted_by_groups(row, item->type, req_type))
        return 0;
    take = item->stack < *need ? item->stack : *need;
    item->stack -= take;
    *need -= take;
    if (item->stack == 0)
        item_turn_to_air(item);
    return 1;
}

static int recipe_create(tr_tick_sim_t *sim, tr_tick_player_t *p, int row)
{
    int req_i;
    int k;
    int rc;

    /* Recipe.Create Recipe.cs:155. ConsumeIngredientHooks are vanilla
     * no-ops unless alchemyTable; alchemy recipes then draw Main.rand.
     * Terraria consumes from player.inventory[0..57] first and only touches
     * the open chest (Recipe.cs:213) if ingredients remain needed. */
    if (player_has_item(p, TR_CRAFT_VOID_BAG)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED Recipe.Create void bag Recipe.cs:255");
    }
    if (tr_recipes_alchemy(row) && p->alchemy_table) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED Recipe.ConsumeIngredient alchemy Recipe.TML.cs:32");
    }
    for (req_i = 0; req_i < tr_recipes_required_item_count(row); req_i++) {
        int32_t need = tr_recipes_required_item_stack(row, req_i);
        if (tr_recipes_required_item_type(row, req_i) == 0)
            break;
        if (need <= 0)
            continue;
        for (k = 0; k < 58; k++) {
            if (need <= 0)
                break;
            consume_for_craft(&p->inventory[k], row, req_i, &need);
        }
        if (need > 0 && p->chest != -1) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED Recipe.Create open chest Recipe.cs:213");
        }
        if (need > 0) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED Recipe.Create leftover ingredients Recipe.cs:186");
        }
    }
    rc = recipe_find(sim, p);
    if (rc != TR_TICK_OK)
        return rc;
    return TR_TICK_OK;
}

static int do_coins(tr_tick_sim_t *sim, tr_tick_player_t *p, int i)
{
    /* Player.DoCoins Player.cs:32376. Fixtures keep coin stacks below 100. */
    if (p->inventory[i].stack == 100
        && (p->inventory[i].type == 71 || p->inventory[i].type == 72
            || p->inventory[i].type == 73)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED Player.DoCoins Player.cs:32376");
    }
    return TR_TICK_OK;
}

static int try_stack_items(tr_tick_item_t *dst, tr_tick_item_t *src, int32_t *ntrans)
{
    int32_t room;
    int32_t take;
    /* ItemLoader.CanStack prefix check then StackItems ItemLoader.cs:1520 */
    if (dst->prefix != src->prefix)
        return 0;
    room = dst->max_stack - dst->stack;
    if (room <= 0)
        return 0;
    take = src->stack < room ? src->stack : room;
    dst->stack += take;
    src->stack -= take;
    *ntrans = take;
    return 1;
}

static int fill_into_occupied(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t plr,
                              tr_tick_item_t *ret, int i, int *done)
{
    int32_t ntrans = 0;
    int rc;
    *done = 0;
    /* Player.GetItem_FillIntoOccupiedSlot Player.cs:32608 */
    if (!(p->inventory[i].type > 0 && p->inventory[i].stack < p->inventory[i].max_stack
          && item_is_the_same_as(ret, &p->inventory[i])))
        return TR_TICK_OK;
    if (!try_stack_items(&p->inventory[i], ret, &ntrans))
        return TR_TICK_OK;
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
                      tr_tick_item_t *new_item, tr_tick_item_t *ret, int i, int *done)
{
    int rc;
    *done = 0;
    /* Player.GetItem_FillEmptyInventorySlot Player.cs:32689 */
    if (p->inventory[i].type != 0)
        return TR_TICK_OK;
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
    /* Player.cs 32709: AchievementsHelper.NotifyItemPickup has no tick
     * state; LucyAxeMessage.Create(PickedUp, Top, (0, -7)). */
    if (plr == sim->world.my_player && new_item->type == 5095) {
        rc = tr_player_lucy_create(sim, p);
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
    /* Player.FillAmmo Player.cs:32393 */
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

    /* Player.GetItem Player.cs:32475. InventoryEntityToPlayerInventorySettings:
     * NoText true, CanGoIntoVoidVault false. */
    *consumed = 0;
    is_coin = tr_item_is_a_coin(new_item->type);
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
        rc = fill_into_occupied(sim, p, plr, new_item, num3, &done);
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
    return TR_TICK_OK;
}

static int can_stack_mouse(const tr_tick_item_t *mouse, int row)
{
    /* ItemLoader.CanStack ItemLoader.cs:1520 plus CraftItem Main.cs:36412 */
    if (mouse->prefix != 0)
        return 0;
    if (mouse->type != tr_recipes_create_item_type(row))
        return 0;
    if (mouse->net_id != mouse->type)
        return 0;
    return 1;
}

static int craft_item(tr_tick_sim_t *sim, tr_tick_player_t *p, int32_t slot, int row)
{
    tr_tick_item_t *mouse = &sim->world.mouse_item;
    tr_tick_item_t crafted;
    int32_t create_type;
    int32_t create_stack;
    int rc;
    int consumed = 0;

    create_type = tr_recipes_create_item_type(row);
    create_stack = tr_recipes_create_item_stack(row);
    /* Main.CraftItem Main.cs:36400 */
    if (mouse->stack > 0 && !can_stack_mouse(mouse, row))
        return TR_TICK_OK;
    if (create_type <= 0 || create_type >= TR_ITEM_DEFAULTS_COUNT) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED CraftItem type=%d Main.cs:36415",
                                (int)create_type);
    }
    rc = tr_item_set_defaults(sim,&crafted, create_type);
    if (rc != TR_TICK_OK)
        return rc;
    crafted.stack = create_stack;
    /* CraftItem Main.cs:36400: createItem.Clone then Item.Prefix(-1)
     * (Item.cs 1013; stackable items return before any RNG, Item.cs:1028),
     * before Recipe.Create. tr_item_prefix is the item.Prefix phase
     * (oracle/tick/confs/item-prefix). No recorded stream crafts a maxStack 1 item
     * yet, so this composition has unit evidence only. */
    rc = tr_item_prefix(sim, &crafted, -1);
    if (rc != TR_TICK_OK)
        return rc;
    rc = recipe_create(sim, p, row);
    if (rc != TR_TICK_OK)
        return rc;
    if (mouse->stack > 0) {
        int32_t ntrans = 0;
        if (!try_stack_items(mouse, &crafted, &ntrans)) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED CraftItem StackItems Main.cs:36421");
        }
        (void)ntrans;
    } else {
        *mouse = crafted;
    }
    mouse->position.x = p->position.x + (float)(p->width / 2) - (float)(mouse->width / 2);
    mouse->position.y = p->position.y + (float)(p->height / 2) - (float)(mouse->height / 2);
    /* PopupText / SoundEngine are presentation; showItemText is false. */
    rc = get_item(sim, p, slot, mouse, &consumed);
    if (rc != TR_TICK_OK)
        return rc;
    if (consumed)
        tr_item_construct_new(mouse);
    return TR_TICK_OK;
}

int tr_tick_player_craft(tr_tick_sim_t *sim, int32_t slot)
{
    tr_tick_player_t *p;
    int rc;
    int32_t i;
    int recipe_row = -1;
    uint8_t show;

    if (!sim)
        return TR_TICK_ERR_ARG;
    if (slot < 0 || slot >= sim->player_count || slot >= TR_TICK_SIM_PLAYER_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "slot %d is out of range for player.Craft", (int)slot);
    p = &sim->players[slot];
    if (sim->craft_item_id <= 0) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG,
                                "craft item id is required");
    }
    show = sim->world.show_item_text;
    sim->world.show_item_text = 0;
    rc = adj_tiles(sim, p);
    if (rc != TR_TICK_OK) {
        sim->world.show_item_text = show;
        return rc;
    }
    rc = recipe_find(sim, p);
    if (rc != TR_TICK_OK) {
        sim->world.show_item_text = show;
        return rc;
    }
    for (i = 0; i < sim->world.num_available_recipes; i++) {
        int32_t ri = sim->world.available_recipe[i];
        if (ri < 0 || ri >= TR_RECIPES_COUNT)
            continue;
        if (tr_recipes_create_item_type(ri) == sim->craft_item_id) {
            recipe_row = ri;
            break;
        }
    }
    if (recipe_row < 0) {
        sim->world.show_item_text = show;
        return TR_TICK_OK;
    }
    if (!item_is_air(&sim->world.mouse_item)) {
        sim->world.show_item_text = show;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED TryAllowingToCraftRecipe mouse occupied Main.cs:36118");
    }
    rc = craft_item(sim, p, slot, recipe_row);
    sim->world.show_item_text = show;
    return rc;
}
