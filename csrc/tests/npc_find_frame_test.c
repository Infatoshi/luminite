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

    check(tr_npc_find_frame_owned(1), "type 1 slime owned");
    check(tr_npc_find_frame_owned(2), "type 2 demon eye owned");
    check(tr_npc_find_frame_owned(3), "type 3 zombie owned");
    check(tr_npc_find_frame_owned(22), "type 22 guide owned");
    check(tr_npc_find_frame_owned(49), "type 49 cave bat owned");
    check(!tr_npc_find_frame_owned(0), "type 0 closed");
    check(!tr_npc_find_frame_owned(16), "type 16 closed");
    check(!tr_npc_find_frame_owned(37), "type 37 closed");
    check(!tr_npc_find_frame_owned(-1), "type -1 closed");

    rc = tr_tick_phase_resolve("npc[0]", TR_TICK_SLOT_NONE, &info, &slot);
    check(rc == TR_TICK_OK && info && info->impl == TR_TICK_PHASE_BODY, "npc body");
    rc = tr_tick_phase_run(NULL, "npc[0]", TR_TICK_SLOT_NONE);
    check(rc == TR_TICK_ERR_ARG, "null sim");

    if (g_fails) {
        fprintf(stderr, "FAIL npc_find_frame_test %d\n", g_fails);
        return 1;
    }
    printf("PASS npc_find_frame_test types=1,2,3,22,49\n");
    return 0;
}
