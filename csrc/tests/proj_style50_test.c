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

    check(tr_projectile_style50_supported_type(291), "type 291");
    check(tr_projectile_style50_supported_type(292), "type 292");
    check(tr_projectile_style50_supported_type(295), "type 295");
    check(tr_projectile_style50_supported_type(296), "type 296");
    check(!tr_projectile_style50_supported_type(0), "type 0 closed");
    check(!tr_projectile_style50_supported_type(1), "type 1 closed");
    check(!tr_projectile_style50_supported_type(290), "type 290 closed");
    check(!tr_projectile_style50_supported_type(293), "type 293 closed");
    check(!tr_projectile_style50_supported_type(294), "type 294 closed");
    check(!tr_projectile_style50_supported_type(297), "type 297 closed");
    check(!tr_projectile_style50_supported_type(-1), "type -1 closed");

    rc = tr_tick_phase_resolve("projectile[0]", TR_TICK_SLOT_NONE, &info, &slot);
    check(rc == TR_TICK_OK && info && info->impl == TR_TICK_PHASE_BODY, "projectile body");
    check(slot == 0, "slot 0");
    rc = tr_tick_phase_run(NULL, "projectile[0]", TR_TICK_SLOT_NONE);
    check(rc == TR_TICK_ERR_ARG, "null sim");

    if (g_fails) {
        fprintf(stderr, "FAIL proj_style50_test %d\n", g_fails);
        return 1;
    }
    printf("PASS proj_style50_test types=4\n");
    return 0;
}
