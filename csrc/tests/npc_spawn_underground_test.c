/* Focused helpers for NPC.SpawnNPC night / underground / cavern tables.
 * Does not prove parity. Gate: make -C hellstone tick-accept-npc-spawn-underground
 */

#include "terraria/npc/npc.h"
#include "terraria/npc/npc_spawn.h"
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

    rc = tr_tick_phase_resolve("spawn_npc", TR_TICK_SLOT_NONE, &info, &slot);
    check(rc == TR_TICK_OK && info && info->impl == TR_TICK_PHASE_BODY,
          "spawn_npc is a body");
    rc = tr_tick_phase_resolve("npc-spawn", TR_TICK_SLOT_NONE, &info, &slot);
    check(rc == TR_TICK_OK && info && strcmp(info->key, "spawn_npc") == 0,
          "npc-spawn aliases spawn_npc");
    rc = tr_tick_phase_resolve("spawn_npc", 0, &info, &slot);
    check(rc == TR_TICK_ERR_SLOT, "spawn_npc rejects a slot");

    if (g_fails) {
        fprintf(stderr, "FAIL npc_spawn_underground_test %d\n", g_fails);
        return 1;
    }
    printf("PASS npc_spawn_underground_test\n");
    return 0;
}
