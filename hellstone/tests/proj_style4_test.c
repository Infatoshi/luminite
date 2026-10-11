#include <stdio.h>

#include "terraria/projectile/projectile.h"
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

    check(tr_projectile_style4_supported_type(7), "vilethorn");
    check(tr_projectile_style4_supported_type(8), "vilethorn tip");
    check(tr_projectile_style4_supported_type(150), "nettle 150");
    check(tr_projectile_style4_supported_type(151), "nettle 151");
    check(tr_projectile_style4_supported_type(152), "nettle 152");
    check(tr_projectile_style4_supported_type(493), "crystal vile 493");
    check(tr_projectile_style4_supported_type(494), "crystal vile 494");
    check(tr_projectile_new_supported_type(7), "new type 7");
    check(tr_projectile_new_supported_type(8), "new type 8");
    check(tr_projectile_new_supported_type(494), "new type 494");
    check(!tr_projectile_style4_supported_type(0), "type 0 closed");
    check(!tr_projectile_style4_supported_type(1), "arrow closed");
    check(!tr_projectile_style4_supported_type(9), "star closed");
    check(!tr_projectile_style4_supported_type(153), "type 153 closed");
    check(!tr_projectile_style4_supported_type(-1), "type -1 closed");
    check(tr_projectile_new_supported_type(1), "new type 1 arrow");
    /* 708 (Sky Dragon's Fury T3, aiStyle 142 held arm) was admitted by the
     * npc lane. */
    check(tr_projectile_new_supported_type(708), "new type 708");
    /* 709 (Sky Dragon's Fury shot, aiStyle 1) was admitted by the npc lane. */
    check(tr_projectile_new_supported_type(709), "new type 709");

    rc = tr_tick_phase_resolve("projectile[0]", TR_TICK_SLOT_NONE, &info, &slot);
    check(rc == TR_TICK_OK && info && info->impl == TR_TICK_PHASE_BODY, "projectile body");
    check(slot == 0, "slot 0");
    rc = tr_tick_phase_run(NULL, "projectile[0]", TR_TICK_SLOT_NONE);
    check(rc == TR_TICK_ERR_ARG, "null sim");

    if (g_fails) {
        fprintf(stderr, "FAIL proj_style4_test %d\n", g_fails);
        return 1;
    }
    printf("PASS proj_style4_test types=7\n");
    return 0;
}
