#include <stddef.h>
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
    static const int32_t open[] = {
        17, 18, 19, 20, 22, 38, 54, 107, 108, 124, 142, 160, 178, 207, 208, 209,
        227, 228, 229, 353, 368, 369, 441, 453, 550, 588, 614, 633, 663
    };
    size_t i;
    const tr_tick_phase_info_t *info = NULL;
    int32_t slot = TR_TICK_SLOT_NONE;
    int rc;

    for (i = 0; i < sizeof(open) / sizeof(open[0]); i++)
        check(tr_npc_town_attack_supported_type(open[i]), "open type");
    check(!tr_npc_town_attack_supported_type(37), "type 37 still style7");
    check(!tr_npc_town_attack_supported_type(1), "type 1 closed");
    check(!tr_npc_town_attack_supported_type(0), "type 0 closed");
    check(!tr_npc_town_attack_supported_type(-1), "type -1 closed");
    check(tr_npc_style7_supported_type(37), "style7 still type 37");

    rc = tr_tick_phase_resolve("npc[0]", TR_TICK_SLOT_NONE, &info, &slot);
    check(rc == TR_TICK_OK && info && info->impl == TR_TICK_PHASE_BODY, "npc body");

    if (g_fails) {
        fprintf(stderr, "FAIL npc_town_attack_residues_test %d\n", g_fails);
        return 1;
    }
    printf("PASS npc_town_attack_residues_test types=29\n");
    return 0;
}
