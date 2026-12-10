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

    for (t = 167; t <= 170; t++)
        check(tr_projectile_style34_supported_type(t), "firework rocket type");
    for (t = 415; t <= 418; t++)
        check(tr_projectile_style34_supported_type(t), "fireworks box rocket type");
    check(!tr_projectile_style34_supported_type(0), "type 0 closed");
    check(!tr_projectile_style34_supported_type(1), "type 1 closed");
    check(!tr_projectile_style34_supported_type(166), "type 166 closed");
    check(!tr_projectile_style34_supported_type(171), "type 171 closed");
    check(!tr_projectile_style34_supported_type(414), "type 414 closed");
    check(!tr_projectile_style34_supported_type(419), "type 419 closed");
    check(!tr_projectile_style34_supported_type(-1), "type -1 closed");

    rc = tr_tick_phase_resolve("projectile[0]", TR_TICK_SLOT_NONE, &info, &slot);
    check(rc == TR_TICK_OK && info && info->impl == TR_TICK_PHASE_BODY, "projectile body");
    check(slot == 0, "slot 0");
    rc = tr_tick_phase_run(NULL, "projectile[0]", TR_TICK_SLOT_NONE);
    check(rc == TR_TICK_ERR_ARG, "null sim");

    if (g_fails) {
        fprintf(stderr, "FAIL proj_style34_test %d\n", g_fails);
        return 1;
    }
    printf("PASS proj_style34_test types=8\n");
    return 0;
}
