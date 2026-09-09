/* Focused helpers for NPC combat hit-side. Does not prove parity.
 * Gate: make -C hellstone tick-accept-npc-combat-strike
 */

#include "terraria/npc/combat.h"
#include "terraria/projectile/projectile.h"
#include "terraria/tick_driver.h"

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
    const tr_tick_phase_info_t *info = NULL;
    int32_t slot = TR_TICK_SLOT_NONE;
    int rc;

    check(tr_projectile_style1_supported_type(1), "wooden arrow");
    check(tr_projectile_style2_supported_type(3), "shuriken");
    rc = tr_tick_phase_resolve("projectile[0]", TR_TICK_SLOT_NONE, &info, &slot);
    check(rc == TR_TICK_OK && info && info->impl == TR_TICK_PHASE_BODY,
          "projectile body");
    check(slot == 0, "slot 0");
    rc = tr_tick_phase_run(NULL, "projectile[0]", TR_TICK_SLOT_NONE);
    check(rc == TR_TICK_ERR_ARG, "null sim");

    if (g_fails) {
        fprintf(stderr, "FAIL npc_combat_strike_test %d\n", g_fails);
        return 1;
    }
    printf("PASS npc_combat_strike_test\n");
    return 0;
}
