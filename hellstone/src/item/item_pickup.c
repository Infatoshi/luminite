/* Pickup helpers reached from Player.GrabItems / Item.FindOwner.
 * Item.UpdateItem does not call these (Item.cs 49300-49473). They fail
 * closed when they would need unbound player inventory.
 * Census: Player.cs 28717 CanAcceptItemIntoInventory, 28725 GrabItems,
 * 28833 PickupItem, 28873 GetItem, 28903 GetItemGrabRange, 32298 ItemSpace.
 */

#include "terraria/item/item.h"

#include "terraria/player_helper.h"
#include "terraria/tables/item_sets.h"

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

int tr_item_player_item_space(tr_tick_sim_t *sim, int32_t player_slot,
                              const tr_tick_item_t *item, int *can_take,
                              int *to_void_vault)
{
    (void)player_slot;
    (void)item;
    (void)can_take;
    (void)to_void_vault;
    /* Player.inventory is unbound in tick_sim_layout.inc. ItemSpace walks
     * those slots (Player.cs 32298). */
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented Player.ItemSpace Player.cs:32298");
}

int tr_item_player_pickup(tr_tick_sim_t *sim, int32_t player_slot,
                          int32_t item_slot)
{
    (void)player_slot;
    (void)item_slot;
    /* Player.cs 28833 PickupItem -> 28873 GetItem. UpdateItem does not
     * call this path. */
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented Player.PickupItem Player.cs:28833");
}
