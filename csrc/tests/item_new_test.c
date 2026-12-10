/* Focused helpers for Item.NewItem slot rules. Does not prove parity.
 * Gate: make -C hellstone tick-accept-item-new-item
 */

#include "terraria/item/item.h"
#include "terraria/tables/item_defaults.h"
#include "terraria/tables/item_sets.h"
#include "terraria/tick_driver.h"

#include <stdio.h>
#include <string.h>

static int g_fails;

static void check(int ok, const char *name)
{
    if (!ok) {
        fprintf(stderr, "FAIL %s\n", name);
        g_fails++;
    }
}

static void check_i32(int32_t got, int32_t want, const char *name)
{
    if (got != want) {
        fprintf(stderr, "FAIL %s got=%d want=%d\n", name, (int)got, (int)want);
        g_fails++;
    }
}

int main(void)
{
    tr_tick_item_t fresh;
    const tr_tick_phase_info_t *info = NULL;
    int32_t slot = TR_TICK_SLOT_NONE;
    int rc;

    tr_item_construct_new(&fresh);
    check_i32(fresh.direction, 1, "new Item direction");
    check_i32(fresh.player_index_the_item_is_reserved_for, 255,
              "new Item reserved");
    check_i32(fresh.no_grab_delay, 0, "new Item noGrabDelay");
    check(fresh.active == 0, "new Item inactive");

    check_i32(tr_item_defaults_max_stack(23u), 9999, "gel maxStack");
    check_i32(tr_item_defaults_max_stack(24u), 1, "wooden sword maxStack");
    check_i32(tr_item_defaults_max_stack(2u), 9999, "dirt maxStack");
    check_i32(tr_item_defaults_max_stack(71u), 100, "copper coin maxStack");
    check(!tr_item_sets_never_appears_as_new_in_inventory(23),
          "gel can be newAndShiny");
    check(!tr_item_sets_nebula_pickup(23), "gel not nebula");
    check(tr_item_defaults_max_stack(23u) > 1, "gel Prefix(-1) skips RNG");

    rc = tr_item_new_item(NULL, 0, 0, 1, 1, 23, 1, 0, NULL);
    check(rc == TR_TICK_ERR_ARG, "null sim");

    rc = tr_tick_phase_resolve("item[0]", TR_TICK_SLOT_NONE, &info, &slot);
    check(rc == TR_TICK_OK && info && info->impl == TR_TICK_PHASE_BODY,
          "item body");
    check_i32(slot, 0, "slot 0");

    if (g_fails) {
        fprintf(stderr, "FAIL item_new_test %d\n", g_fails);
        return 1;
    }
    printf("PASS item_new_test\n");
    return 0;
}
