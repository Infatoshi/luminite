/* Focused helpers for NPC.CheckActive. Does not prove parity.
 * Gate: make -C hellstone tick-accept-npc-despawn
 */

#include "terraria/npc/npc.h"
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

int main(void)
{
    const tr_tick_phase_info_t *info = NULL;
    int32_t slot = TR_TICK_SLOT_NONE;
    int rc;

    rc = tr_tick_phase_resolve("npc[0]", TR_TICK_SLOT_NONE, &info, &slot);
    check(rc == TR_TICK_OK && info && info->impl == TR_TICK_PHASE_BODY
          && slot == 0, "npc[0] is a body on slot 0");
    rc = tr_tick_phase_resolve("npc", 0, &info, &slot);
    check(rc == TR_TICK_OK && info && strcmp(info->key, "npc") == 0
          && slot == 0, "npc slot 0 aliases npc");
    check(tr_npc_style1_supported_type(1), "slime type 1 is style-1");
    check(tr_npc_style2_supported_type(2), "demon eye type 2 is style-2");

    if (g_fails) {
        fprintf(stderr, "FAIL npc_despawn_test %d\n", g_fails);
        return 1;
    }
    printf("PASS npc_despawn_test\n");
    return 0;
}
