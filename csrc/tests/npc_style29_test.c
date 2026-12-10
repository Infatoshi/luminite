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
        115
    };
    size_t i;
    const tr_tick_phase_info_t *info = NULL;
    int32_t slot = TR_TICK_SLOT_NONE;
    int rc;

    check(sizeof(types) / sizeof(types[0]) == 1, "census style-29 type count");
    for (i = 0; i < sizeof(types) / sizeof(types[0]); i++)
        check(tr_npc_style29_supported_type(types[i]), "supported type");
    check(!tr_npc_style29_supported_type(0), "type 0 closed");
    check(!tr_npc_style29_supported_type(1), "type 1 closed");
    check(!tr_npc_style29_supported_type(113), "type 113 closed");
    check(!tr_npc_style29_supported_type(114), "type 114 closed");
    check(!tr_npc_style29_supported_type(116), "type 116 closed");
    check(!tr_npc_style29_supported_type(-1), "type -1 closed");

    rc = tr_tick_phase_resolve("npc[0]", TR_TICK_SLOT_NONE, &info, &slot);
    check(rc == TR_TICK_OK && info && info->impl == TR_TICK_PHASE_BODY, "npc body");
    rc = tr_tick_phase_run(NULL, "npc[0]", TR_TICK_SLOT_NONE);
    check(rc == TR_TICK_ERR_ARG, "null sim");

    if (g_fails) {
        fprintf(stderr, "FAIL npc_style29_test %d\n", g_fails);
        return 1;
    }
    printf("PASS npc_style29_test types=1\n");
    return 0;
}
