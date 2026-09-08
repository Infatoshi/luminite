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
        552, 553, 554, 555, 556, 557, 561, 562, 563, 566, 567, 568, 569, 570,
        571, 572, 573, 576, 577, 620
    };
    size_t i;
    const tr_tick_phase_info_t *info = NULL;
    int32_t slot = TR_TICK_SLOT_NONE;
    int rc;

    check(sizeof(types) / sizeof(types[0]) == 20, "census style-107 type count");
    for (i = 0; i < sizeof(types) / sizeof(types[0]); i++)
        check(tr_npc_style107_supported_type(types[i]), "supported type");
    check(!tr_npc_style107_supported_type(0), "type 0 closed");
    check(!tr_npc_style107_supported_type(1), "type 1 closed");
    check(!tr_npc_style107_supported_type(3), "type 3 closed");
    check(!tr_npc_style107_supported_type(548), "type 548 closed");
    check(!tr_npc_style107_supported_type(558), "type 558 closed");
    check(!tr_npc_style107_supported_type(-1), "type -1 closed");

    rc = tr_tick_phase_resolve("npc[0]", TR_TICK_SLOT_NONE, &info, &slot);
    check(rc == TR_TICK_OK && info && info->impl == TR_TICK_PHASE_BODY, "npc body");
    rc = tr_tick_phase_run(NULL, "npc[0]", TR_TICK_SLOT_NONE);
    check(rc == TR_TICK_ERR_ARG, "null sim");

    if (g_fails) {
        fprintf(stderr, "FAIL npc_style107_test %d\n", g_fails);
        return 1;
    }
    printf("PASS npc_style107_test types=20\n");
    return 0;
}
