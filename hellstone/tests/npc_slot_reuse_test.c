/* Focused helpers for NPC slot lifecycle. Does not prove parity.
 * Gate: make -C hellstone tick-accept-npc-slot-reuse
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
    tr_tick_npc_t npc;
    const tr_tick_phase_info_t *info = NULL;
    int32_t slot = TR_TICK_SLOT_NONE;
    int rc;

    memset(&npc, 0, sizeof(npc));
    npc.time_left = 750;
    tr_npc_encourage_despawn(&npc, 10);
    check(npc.time_left == 10 && npc.despawn_encouraged, "EncourageDespawn clamps");
    tr_npc_encourage_despawn(&npc, 20);
    check(npc.time_left == 10 && npc.despawn_encouraged, "EncourageDespawn keeps lower");
    tr_npc_discourage_despawn(&npc, 100);
    check(npc.time_left == 100 && !npc.despawn_encouraged, "DiscourageDespawn raises");
    tr_npc_discourage_despawn(&npc, 50);
    check(npc.time_left == 100 && !npc.despawn_encouraged, "DiscourageDespawn keeps higher");

    rc = tr_tick_phase_resolve("npc[0]", TR_TICK_SLOT_NONE, &info, &slot);
    check(rc == TR_TICK_OK && info && info->impl == TR_TICK_PHASE_BODY, "npc body");
    rc = tr_tick_phase_resolve("npc-spawn", TR_TICK_SLOT_NONE, &info, &slot);
    check(rc == TR_TICK_OK && info && strcmp(info->key, "spawn_npc") == 0,
          "npc-spawn aliases spawn_npc");
    rc = tr_npc_check_active(NULL, &npc);
    check(rc == TR_TICK_ERR_ARG, "CheckActive null sim");

    if (g_fails) {
        fprintf(stderr, "FAIL npc_slot_reuse_test %d\n", g_fails);
        return 1;
    }
    printf("PASS npc_slot_reuse_test\n");
    return 0;
}
