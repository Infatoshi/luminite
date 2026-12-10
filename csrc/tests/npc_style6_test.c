#include <stdio.h>

#include "terraria/npc/npc.h"
#include "terraria/npc/npc_ai.h"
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
    static const int32_t types[] = {
        7, 8, 9, 10, 11, 12, 13, 14, 15, 39, 40, 41, 87, 88, 89, 90, 91, 92,
        95, 96, 97, 98, 99, 100, 117, 118, 119, 375, 402, 412, 413, 414, 454,
        455, 456, 457, 458, 459, 510, 511, 512, 513, 514, 515, 621, 622, 623
    };
    size_t i;
    const tr_tick_phase_info_t *info = NULL;
    int32_t slot = TR_TICK_SLOT_NONE;
    int rc;

    check(sizeof(types) / sizeof(types[0]) == 47, "census style-6 type count");
    for (i = 0; i < sizeof(types) / sizeof(types[0]); i++)
        check(tr_npc_style6_supported_type(types[i]), "supported type");
    check(!tr_npc_style6_supported_type(0), "type 0 closed");
    check(!tr_npc_style6_supported_type(1), "type 1 closed");
    check(!tr_npc_style6_supported_type(2), "type 2 closed");
    check(!tr_npc_style6_supported_type(37), "type 37 closed");
    check(!tr_npc_style6_supported_type(-1), "type -1 closed");

    rc = tr_tick_phase_resolve("npc[0]", TR_TICK_SLOT_NONE, &info, &slot);
    check(rc == TR_TICK_OK && info && info->impl == TR_TICK_PHASE_BODY, "npc body");
    rc = tr_tick_phase_run(NULL, "npc[0]", TR_TICK_SLOT_NONE);
    check(rc == TR_TICK_ERR_ARG, "null sim");

    if (g_fails) {
        fprintf(stderr, "FAIL npc_style6_test %d\n", g_fails);
        return 1;
    }
    printf("PASS npc_style6_test types=47\n");
    return 0;
}
