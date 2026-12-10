/* Focused helpers for Item.UpdateItem liquid arms. Does not prove parity.
 * Gate: make -C hellstone tick-accept-item-update-liquids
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
    check(tr_item_defaults_rare(2u) == 0, "dirt rare 0");
    check(tr_item_defaults_rare(9u) == 0, "wood rare 0");
    check(tr_item_defaults_rare(23u) == 0, "gel rare 0");
    check(!tr_item_sets_is_lava_immune_regardless_of_rarity(2), "dirt burns");
    check(!tr_item_sets_is_lava_immune_regardless_of_rarity(9), "wood burns");
    check(!tr_item_sets_is_lava_immune_regardless_of_rarity(23), "gel burns");
    check(!tr_item_sets_item_no_gravity(2), "dirt has gravity");
    check(!tr_item_sets_item_no_gravity(9), "wood has gravity");
    check(!tr_item_sets_item_no_gravity(23), "gel has gravity");
    check(tr_item_defaults_width(2u) > 0, "dirt width");
    check(tr_item_defaults_height(2u) > 0, "dirt height");
    check(tr_item_defaults_width(9u) > 0, "wood width");
    check(tr_item_defaults_height(23u) > 0, "gel height");

    if (g_fails) {
        fprintf(stderr, "FAIL item_update_liquids_test %d\n", g_fails);
        return 1;
    }
    printf("PASS item_update_liquids_test\n");
    return 0;
}
