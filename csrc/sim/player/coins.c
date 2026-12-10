/* Player.DoCoins and Item.NewItem coin stacks.
 * Oracle: Player.cs 32376 DoCoins, Item.cs 50475 NewItem stack assign used
 * by NPC.DropMoney (NPC.cs 60712). GrabItems / ItemSpace / PickupItem /
 * GetItem stay in item_pickup.c; this file owns the 100-coin roll.
 */

#include "terraria/player/player.h"

#include "terraria/item/item.h"

enum {
    TR_COIN_COPPER = 71,
    TR_COIN_SILVER = 72,
    TR_COIN_GOLD = 73,
    TR_COIN_PLATINUM = 74,
    TR_COIN_PLATINUM_SPLIT = 999
};

static int item_is_the_same_as(const tr_tick_item_t *a, const tr_tick_item_t *b)
{
    /* Item.cs 50699 */
    if (!a || !b)
        return 0;
    if (a->net_id == b->net_id)
        return a->type == b->type;
    return 0;
}

static void item_turn_to_air(tr_tick_item_t *it)
{
    /* Item.TurnToAir Item.cs 50735. fullReset is false. */
    it->type = 0;
    it->stack = 0;
    it->prefix = 0;
    it->net_id = 0;
    it->dye = 0;
    it->shoot = 0;
    it->mount_type = -1;
    it->active = 0;
}

static void item_setdefaults_netmode(tr_tick_sim_t *sim, tr_tick_item_t *it)
{
    /* Item.SetDefaults Item.cs 48332-48335. Tick identity is netMode 0. */
    if (sim->world.net_mode == 1 || sim->world.net_mode == 2)
        it->player_index_the_item_is_reserved_for = 255;
    else
        it->player_index_the_item_is_reserved_for = sim->world.my_player;
}

int tr_player_do_coins(tr_tick_sim_t *sim, tr_tick_player_t *p, int i)
{
    int32_t j;
    int rc;

    /* Player.cs 32376. Copper 71, silver 72, gold 73 roll at stack == 100.
     * Platinum 74 does not. */
    if (p->inventory[i].stack != 100
        || (p->inventory[i].type != TR_COIN_COPPER
            && p->inventory[i].type != TR_COIN_SILVER
            && p->inventory[i].type != TR_COIN_GOLD))
        return TR_TICK_OK;

    rc = tr_item_set_defaults_in_place(sim,&p->inventory[i],
                                       (uint32_t)(p->inventory[i].type + 1));
    if (rc != TR_TICK_OK)
        return rc;
    item_setdefaults_netmode(sim, &p->inventory[i]);
    for (j = 0; j < 54; j++) {
        if (item_is_the_same_as(&p->inventory[j], &p->inventory[i])
            && j != i
            && p->inventory[j].type == p->inventory[i].type
            && p->inventory[j].stack < p->inventory[j].max_stack) {
            p->inventory[j].stack++;
            rc = tr_item_set_defaults_in_place(sim,&p->inventory[i], 0);
            if (rc != TR_TICK_OK)
                return rc;
            item_setdefaults_netmode(sim, &p->inventory[i]);
            p->inventory[i].active = 0;
            item_turn_to_air(&p->inventory[i]);
            return tr_player_do_coins(sim, p, (int)j);
        }
    }
    return TR_TICK_OK;
}

int tr_item_new_coin(tr_tick_sim_t *sim, int32_t x, int32_t y,
                     int32_t width, int32_t height, int32_t type,
                     int32_t stack, int32_t *out_slot)
{
    /* DropMoney NPC.cs 60760-60813: platinum (74) splits stacks above 999
     * in the caller, then NewItem assigns stack as-is (Item.cs 50543). */
    if (!tr_item_is_a_coin(type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Item.NewItem non-coin type=%d Item.cs:50470",
                                (int)type);
    }
    (void)TR_COIN_PLATINUM_SPLIT;
    return tr_item_new_item(sim, x, y, width, height, type, stack, 0, out_slot);
}
