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

    check(tr_projectile_style52_supported_type(298), "type 298 spectre heal");
    check(tr_projectile_style52_supported_type(305), "type 305 vampire heal");
    check(!tr_projectile_style52_supported_type(0), "type 0 closed");
    check(!tr_projectile_style52_supported_type(1), "type 1 closed");
    check(!tr_projectile_style52_supported_type(297), "type 297 closed");
    check(!tr_projectile_style52_supported_type(299), "type 299 closed");
    check(!tr_projectile_style52_supported_type(304), "type 304 closed");
    check(!tr_projectile_style52_supported_type(306), "type 306 closed");
    check(!tr_projectile_style52_supported_type(-1), "type -1 closed");

    rc = tr_tick_phase_resolve("projectile[0]", TR_TICK_SLOT_NONE, &info, &slot);
    check(rc == TR_TICK_OK && info && info->impl == TR_TICK_PHASE_BODY, "projectile body");
    check(slot == 0, "slot 0");
    rc = tr_tick_phase_run(NULL, "projectile[0]", TR_TICK_SLOT_NONE);
    check(rc == TR_TICK_ERR_ARG, "null sim");

    if (g_fails) {
        fprintf(stderr, "FAIL proj_style52_test %d\n", g_fails);
        return 1;
    }
    printf("PASS proj_style52_test types=2\n");
    return 0;
}
