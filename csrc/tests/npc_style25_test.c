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
        85, 341, 629
    };
    size_t i;
    const tr_tick_phase_info_t *info = NULL;
    int32_t slot = TR_TICK_SLOT_NONE;
    int rc;

    check(sizeof(types) / sizeof(types[0]) == 3, "census style-25 type count");
    for (i = 0; i < sizeof(types) / sizeof(types[0]); i++)
        check(tr_npc_style25_supported_type(types[i]), "supported type");
    check(!tr_npc_style25_supported_type(0), "type 0 closed");
    check(!tr_npc_style25_supported_type(1), "type 1 closed");
    check(!tr_npc_style25_supported_type(3), "type 3 closed");
    check(!tr_npc_style25_supported_type(74), "type 74 closed");
    check(!tr_npc_style25_supported_type(86), "type 86 closed");
    check(!tr_npc_style25_supported_type(473), "type 473 closed");
    check(!tr_npc_style25_supported_type(474), "type 474 closed");
    check(!tr_npc_style25_supported_type(475), "type 475 closed");
    check(!tr_npc_style25_supported_type(476), "type 476 closed");
    check(!tr_npc_style25_supported_type(-1), "type -1 closed");

    rc = tr_tick_phase_resolve("npc[0]", TR_TICK_SLOT_NONE, &info, &slot);
    check(rc == TR_TICK_OK && info && info->impl == TR_TICK_PHASE_BODY, "npc body");
    rc = tr_tick_phase_run(NULL, "npc[0]", TR_TICK_SLOT_NONE);
    check(rc == TR_TICK_ERR_ARG, "null sim");

    if (g_fails) {
        fprintf(stderr, "FAIL npc_style25_test %d\n", g_fails);
        return 1;
    }
    printf("PASS npc_style25_test types=3\n");
    return 0;
}
