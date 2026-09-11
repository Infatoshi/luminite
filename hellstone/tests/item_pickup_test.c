/* Focused helpers for Player.GrabItems / GetItem. Does not prove parity.
 * Gate: make -C hellstone tick-accept-item-pickup
 */

#include "terraria/item/item.h"
#include "terraria/tables/item_defaults.h"
#include "terraria/tables/item_sets.h"

#include <stdio.h>

static int g_fails;

static void check(int ok, const char *name)
{
    if (!ok) {
        fprintf(stderr, "FAIL %s\n", name);
        g_fails++;
    }
}

int main(void)
{
    check(tr_item_is_a_coin(71), "copper coin");
    check(tr_item_is_a_coin(72), "silver coin");
    check(!tr_item_is_a_coin(23), "gel is not coin");
    check(!tr_item_is_a_coin(40), "arrow is not coin");
    check(tr_item_sets_is_apickup(58), "heart is pickup");
    check(tr_item_sets_is_apickup(184), "star is pickup");
    check(tr_item_sets_is_apickup(3453), "nebula is pickup");
    check(!tr_item_sets_is_apickup(4143), "mana clover is not IsAPickup");
    check(tr_item_sets_nebula_pickup(3453), "3453 nebula");
    check(tr_item_sets_nebula_pickup(3454), "3454 nebula");
    check(tr_item_sets_nebula_pickup(3455), "3455 nebula");
    check(!tr_item_sets_nebula_pickup(58), "heart not nebula");
    check(!tr_item_sets_is_apickup(23), "gel is not pickup");
    check(!tr_item_sets_is_apickup(71), "coin is not pickup");
    check(tr_item_defaults_ammo(40u) > 0, "wooden arrow ammo");
    check(tr_item_defaults_ammo(23u) > 0, "gel is flamethrower ammo");
    check(tr_item_sets_is_apickup(23) == 0, "gel is not IsAPickup");
    check(tr_item_defaults_max_stack(23u) > 1, "gel stacks");
    check(tr_item_defaults_max_stack(71u) > 1, "coin stacks");
    if (g_fails) {
        fprintf(stderr, "FAIL item_pickup_test %d\n", g_fails);
        return 1;
    }
    printf("PASS item_pickup_test\n");
    return 0;
}
