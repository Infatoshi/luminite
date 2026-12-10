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
    const tr_tick_phase_info_t *info = NULL;
    int32_t slot = TR_TICK_SLOT_NONE;
    int rc;

    check(tr_npc_town_attack_supported_type(19), "type 19 Arms Dealer");
    check(tr_npc_town_attack_supported_type(22), "type 22 Guide");
    check(!tr_npc_town_attack_supported_type(37), "type 37 still style7");
    check(!tr_npc_town_attack_supported_type(1), "type 1 closed");
    check(!tr_npc_town_attack_supported_type(0), "type 0 closed");
    check(!tr_npc_town_attack_supported_type(-1), "type -1 closed");
    check(tr_npc_style7_supported_type(37), "style7 still type 37");

    rc = tr_tick_phase_resolve("npc[0]", TR_TICK_SLOT_NONE, &info, &slot);
    check(rc == TR_TICK_OK && info && info->impl == TR_TICK_PHASE_BODY, "npc body");
    rc = tr_tick_phase_run(NULL, "npc[0]", TR_TICK_SLOT_NONE);
    check(rc == TR_TICK_ERR_ARG, "null sim");

    if (g_fails) {
        fprintf(stderr, "FAIL npc_town_attack_test %d\n", g_fails);
        return 1;
    }
    printf("PASS npc_town_attack_test type=19,22\n");
    return 0;
}
