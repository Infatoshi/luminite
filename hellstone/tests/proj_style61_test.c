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

    check(tr_projectile_style61_supported_type(360), "wooden bobber");
    check(tr_projectile_style61_supported_type(366), "sitting duck bobber");
    check(tr_projectile_style61_supported_type(986), "gold bobber");
    check(tr_projectile_style61_supported_type(993), "glowing bobber");
    check(!tr_projectile_style61_supported_type(0), "type 0 closed");
    check(!tr_projectile_style61_supported_type(1), "type 1 closed");
    check(!tr_projectile_style61_supported_type(820), "chum closed");
    check(!tr_projectile_style61_supported_type(-1), "type -1 closed");
    check(!tr_projectile_style61_supported_type(1021), "type 1021 closed");

    rc = tr_tick_phase_resolve("projectile[0]", TR_TICK_SLOT_NONE, &info, &slot);
    check(rc == TR_TICK_OK && info && info->impl == TR_TICK_PHASE_BODY, "projectile body");
    check(slot == 0, "slot 0");
    rc = tr_tick_phase_run(NULL, "projectile[0]", TR_TICK_SLOT_NONE);
    check(rc == TR_TICK_ERR_ARG, "null sim");

    if (g_fails) {
        fprintf(stderr, "FAIL proj_style61_test %d\n", g_fails);
        return 1;
    }
    printf("PASS proj_style61_test types=4\n");
    return 0;
}
