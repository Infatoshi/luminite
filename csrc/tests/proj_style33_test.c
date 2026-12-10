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

    check(tr_projectile_style33_supported_type(163), "flare");
    check(tr_projectile_style33_supported_type(310), "blue flare");
    check(tr_projectile_style33_supported_type(1008), "spelunker flare");
    check(tr_projectile_style33_supported_type(1009), "cursed flare");
    check(tr_projectile_style33_supported_type(1010), "rainbow flare");
    check(tr_projectile_style33_supported_type(1011), "shimmer flare");
    check(!tr_projectile_style33_supported_type(0), "type 0 closed");
    check(!tr_projectile_style33_supported_type(1), "type 1 closed");
    check(!tr_projectile_style33_supported_type(15), "type 15 closed");
    check(!tr_projectile_style33_supported_type(24), "type 24 closed");
    check(!tr_projectile_style33_supported_type(-1), "type -1 closed");
    check(!tr_projectile_style33_supported_type(162), "type 162 closed");
    check(!tr_projectile_style33_supported_type(1012), "type 1012 closed");

    rc = tr_tick_phase_resolve("projectile[0]", TR_TICK_SLOT_NONE, &info, &slot);
    check(rc == TR_TICK_OK && info && info->impl == TR_TICK_PHASE_BODY, "projectile body");
    check(slot == 0, "slot 0");
    rc = tr_tick_phase_run(NULL, "projectile[0]", TR_TICK_SLOT_NONE);
    check(rc == TR_TICK_ERR_ARG, "null sim");

    if (g_fails) {
        fprintf(stderr, "FAIL proj_style33_test %d\n", g_fails);
        return 1;
    }
    printf("PASS proj_style33_test types=6\n");
    return 0;
}
