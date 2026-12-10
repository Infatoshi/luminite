#define _POSIX_C_SOURCE 200809L
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "terraria/tick_driver.h"
#include "terraria/world/update_world.h"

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
    rc = tr_tick_phase_resolve("world", TR_TICK_SLOT_NONE, &info, &slot);
    check(rc == TR_TICK_OK && info && info->impl == TR_TICK_PHASE_BODY,
          "world phase is BODY");
    rc = tr_tick_phase_resolve("world", 0, &info, &slot);
    check(rc == TR_TICK_ERR_SLOT, "world rejects slot");
    if (g_fails) {
        fprintf(stderr, "FAIL update_world_test %d\n", g_fails);
        return 1;
    }
    printf("PASS update_world_test\n");
    return 0;
}
