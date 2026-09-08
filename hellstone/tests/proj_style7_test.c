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

    check(tr_projectile_style7_supported_type(13), "grappling hook");
    check(tr_projectile_style7_supported_type(32), "ivy whip");
    check(tr_projectile_style7_supported_type(73), "dual hook");
    check(tr_projectile_style7_supported_type(74), "dual hook gem");
    check(tr_projectile_style7_supported_type(165), "web sling");
    check(tr_projectile_style7_supported_type(230), "amethyst hook");
    check(tr_projectile_style7_supported_type(256), "fish hook");
    check(tr_projectile_style7_supported_type(315), "bat hook");
    check(tr_projectile_style7_supported_type(322), "spooky hook");
    check(tr_projectile_style7_supported_type(331), "christmas hook");
    check(tr_projectile_style7_supported_type(332), "lunar hook");
    check(tr_projectile_style7_supported_type(372), "static hook");
    check(tr_projectile_style7_supported_type(396), "slingshot hook");
    check(tr_projectile_style7_supported_type(403), "minecart hook");
    check(tr_projectile_style7_supported_type(446), "anti-gravity hook");
    check(tr_projectile_style7_supported_type(486), "lunar hook nebula");
    check(tr_projectile_style7_supported_type(646), "lunar hook solar");
    check(tr_projectile_style7_supported_type(652), "tendon hook");
    check(tr_projectile_style7_supported_type(753), "hook of dissonance");
    check(tr_projectile_style7_supported_type(865), "squirrel hook");
    check(tr_projectile_style7_supported_type(935), "queen slime hook");
    check(!tr_projectile_style7_supported_type(0), "type 0 closed");
    check(!tr_projectile_style7_supported_type(1), "type 1 closed");
    check(!tr_projectile_style7_supported_type(15), "type 15 closed");
    check(!tr_projectile_style7_supported_type(-1), "type -1 closed");

    rc = tr_tick_phase_resolve("projectile[0]", TR_TICK_SLOT_NONE, &info, &slot);
    check(rc == TR_TICK_OK && info && info->impl == TR_TICK_PHASE_BODY, "projectile body");
    check(slot == 0, "slot 0");
    rc = tr_tick_phase_run(NULL, "projectile[0]", TR_TICK_SLOT_NONE);
    check(rc == TR_TICK_ERR_ARG, "null sim");

    if (g_fails) {
        fprintf(stderr, "FAIL proj_style7_test %d\n", g_fails);
        return 1;
    }
    printf("PASS proj_style7_test types=32\n");
    return 0;
}
