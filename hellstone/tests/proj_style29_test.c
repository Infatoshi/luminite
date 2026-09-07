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

    for (t = 121; t <= 126; t++)
        check(tr_projectile_style29_supported_type(t), "gem bolt type");
    check(!tr_projectile_style29_supported_type(0), "type 0 closed");
    check(!tr_projectile_style29_supported_type(1), "type 1 closed");
    check(!tr_projectile_style29_supported_type(120), "type 120 closed");
    check(!tr_projectile_style29_supported_type(127), "type 127 closed");
    check(!tr_projectile_style29_supported_type(521), "type 521 closed");
    check(!tr_projectile_style29_supported_type(522), "type 522 closed");
    check(!tr_projectile_style29_supported_type(597), "type 597 closed");
    check(!tr_projectile_style29_supported_type(619), "type 619 closed");
    check(!tr_projectile_style29_supported_type(620), "type 620 closed");
    check(!tr_projectile_style29_supported_type(731), "type 731 closed");
    check(!tr_projectile_style29_supported_type(-1), "type -1 closed");

    rc = tr_tick_phase_resolve("projectile[0]", TR_TICK_SLOT_NONE, &info, &slot);
    check(rc == TR_TICK_OK && info && info->impl == TR_TICK_PHASE_BODY, "projectile body");
    check(slot == 0, "slot 0");
    rc = tr_tick_phase_run(NULL, "projectile[0]", TR_TICK_SLOT_NONE);
    check(rc == TR_TICK_ERR_ARG, "null sim");

    if (g_fails) {
        fprintf(stderr, "FAIL proj_style29_test %d\n", g_fails);
        return 1;
    }
    printf("PASS proj_style29_test types=6\n");
    return 0;
}
