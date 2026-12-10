/* Focused helpers for DropMoney / banners / drop rules. Does not prove parity.
 * Gate: make -C hellstone tick-accept-npc-drop-money-banners
 */

#include <stdio.h>

#include "terraria/npc/npc.h"
#include "terraria/tick_driver.h"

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
    const tr_tick_phase_info_t *info = NULL;
    int32_t slot = TR_TICK_SLOT_NONE;
    int rc;

    check(tr_item_npc_to_banner(1) == 69, "slime banner");
    check(tr_item_npc_to_banner(2) == 25, "demon eye banner");
    check(tr_item_npc_to_banner(3) == 87, "zombie banner");
    check(tr_item_npc_to_banner(21) == 67, "skeleton banner");
    check(tr_item_npc_to_banner(49) == 7, "cave bat banner");
    check(tr_item_banner_to_item(69) == 1683, "slime banner item");
    check(tr_item_banner_to_item(7) == 1621, "cave bat banner item");
    rc = tr_tick_phase_resolve("projectile[0]", TR_TICK_SLOT_NONE, &info, &slot);
    check(rc == TR_TICK_OK && info && info->impl == TR_TICK_PHASE_BODY,
          "projectile body");
    check(slot == 0, "slot 0");

    if (g_fails) {
        fprintf(stderr, "FAIL npc_drop_money_banners_test %d\n", g_fails);
        return 1;
    }
    printf("PASS npc_drop_money_banners_test\n");
    return 0;
}
