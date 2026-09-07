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

    check(tr_projectile_style17_supported_type(43), "tombstone");
    check(tr_projectile_style17_supported_type(201), "grave marker");
    check(tr_projectile_style17_supported_type(205), "obelisk");
    check(tr_projectile_style17_supported_type(527), "rich gravestone 1");
    check(tr_projectile_style17_supported_type(531), "rich gravestone 5");
    check(!tr_projectile_style17_supported_type(0), "type 0 closed");
    check(!tr_projectile_style17_supported_type(1), "type 1 closed");
    check(!tr_projectile_style17_supported_type(24), "type 24 closed");
    check(!tr_projectile_style17_supported_type(200), "type 200 closed");
    check(!tr_projectile_style17_supported_type(206), "type 206 closed");
    check(!tr_projectile_style17_supported_type(526), "type 526 closed");
    check(!tr_projectile_style17_supported_type(532), "type 532 closed");
    check(!tr_projectile_style17_supported_type(-1), "type -1 closed");

    rc = tr_tick_phase_resolve("projectile[0]", TR_TICK_SLOT_NONE, &info, &slot);
    check(rc == TR_TICK_OK && info && info->impl == TR_TICK_PHASE_BODY, "projectile body");
    check(slot == 0, "slot 0");
    rc = tr_tick_phase_run(NULL, "projectile[0]", TR_TICK_SLOT_NONE);
    check(rc == TR_TICK_ERR_ARG, "null sim");

    if (g_fails) {
        fprintf(stderr, "FAIL proj_style17_test %d\n", g_fails);
        return 1;
    }
    printf("PASS proj_style17_test types=11\n");
    return 0;
}
