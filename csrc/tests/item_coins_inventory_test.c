/* Focused helpers for Player.DoCoins / GetItem coin arm. Does not prove parity.
 * Gate: make -C hellstone tick-accept-item-coins-inventory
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
    check(tr_item_is_a_coin(73), "gold coin");
    check(tr_item_is_a_coin(74), "platinum coin");
    check(!tr_item_is_a_coin(70), "type 70 is not coin");
    check(!tr_item_is_a_coin(75), "type 75 is not coin");
    check(!tr_item_is_a_coin(23), "gel is not coin");
    check(tr_item_defaults_max_stack(71u) == 100, "copper maxStack 100");
    check(tr_item_defaults_max_stack(72u) == 100, "silver maxStack 100");
    check(tr_item_defaults_max_stack(73u) == 100, "gold maxStack 100");
    check(tr_item_defaults_max_stack(74u) == 9999, "platinum maxStack 9999");
    check(!tr_item_sets_is_apickup(71), "coin is not IsAPickup");
    if (g_fails) {
        fprintf(stderr, "FAIL item_coins_inventory_test %d\n", g_fails);
        return 1;
    }
    printf("PASS item_coins_inventory_test\n");
    return 0;
}
