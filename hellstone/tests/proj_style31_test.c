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
    int32_t t;

    for (t = 145; t <= 149; t++)
        check(tr_projectile_style31_supported_type(t), "spray type");
    /* Sand/Snow/Dirt Spray (Projectile.cs 19910-19944). */
    check(tr_projectile_style31_supported_type(1015), "type 1015 open");
    check(tr_projectile_style31_supported_type(1016), "type 1016 open");
    check(tr_projectile_style31_supported_type(1017), "type 1017 open");
    check(!tr_projectile_style31_supported_type(0), "type 0 closed");
    check(!tr_projectile_style31_supported_type(1), "type 1 closed");
    check(!tr_projectile_style31_supported_type(144), "type 144 closed");
    check(!tr_projectile_style31_supported_type(150), "type 150 closed");
    /* 1018 is aiStyle 67 in the defaults table. */
    check(!tr_projectile_style31_supported_type(1018), "type 1018 closed");
    check(!tr_projectile_style31_supported_type(-1), "type -1 closed");

    rc = tr_tick_phase_resolve("projectile[0]", TR_TICK_SLOT_NONE, &info, &slot);
    check(rc == TR_TICK_OK && info && info->impl == TR_TICK_PHASE_BODY, "projectile body");
    check(slot == 0, "slot 0");
    rc = tr_tick_phase_run(NULL, "projectile[0]", TR_TICK_SLOT_NONE);
    check(rc == TR_TICK_ERR_ARG, "null sim");

    if (g_fails) {
        fprintf(stderr, "FAIL proj_style31_test %d\n", g_fails);
        return 1;
    }
    printf("PASS proj_style31_test types=5\n");
    return 0;
}
