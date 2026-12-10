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

    check(tr_projectile_style15_supported_type(25), "ball o hurt");
    check(tr_projectile_style15_supported_type(26), "blue moon");
    check(tr_projectile_style15_supported_type(35), "sunfury");
    check(tr_projectile_style15_supported_type(63), "dao of pow");
    check(tr_projectile_style15_supported_type(154), "flower pow");
    check(tr_projectile_style15_supported_type(247), "flairon");
    check(tr_projectile_style15_supported_type(757), "solar eruption");
    check(tr_projectile_style15_supported_type(947), "cool whip");
    check(tr_projectile_style15_supported_type(948), "cool whip flaming");
    check(!tr_projectile_style15_supported_type(0), "type 0 closed");
    check(!tr_projectile_style15_supported_type(1), "arrow closed");
    check(!tr_projectile_style15_supported_type(24), "spiky ball closed");
    check(!tr_projectile_style15_supported_type(-1), "type -1 closed");
    check(!tr_projectile_style15_supported_type(1021), "type 1021 closed");

    rc = tr_tick_phase_resolve("projectile[0]", TR_TICK_SLOT_NONE, &info, &slot);
    check(rc == TR_TICK_OK && info && info->impl == TR_TICK_PHASE_BODY, "projectile body");
    check(slot == 0, "slot 0");
    rc = tr_tick_phase_run(NULL, "projectile[0]", TR_TICK_SLOT_NONE);
    check(rc == TR_TICK_ERR_ARG, "null sim");

    if (g_fails) {
        fprintf(stderr, "FAIL proj_style15_test %d\n", g_fails);
        return 1;
    }
    printf("PASS proj_style15_test types=9\n");
    return 0;
}
