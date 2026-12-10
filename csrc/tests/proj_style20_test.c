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

    check(tr_projectile_style20_supported_type(57), "copper drill 57");
    check(tr_projectile_style20_supported_type(60), "type 60");
    check(tr_projectile_style20_supported_type(107), "hamdrax 107");
    check(tr_projectile_style20_supported_type(252), "type 252");
    check(tr_projectile_style20_supported_type(509), "type 509");
    check(tr_projectile_style20_supported_type(427), "type 427");
    check(tr_projectile_style20_supported_type(610), "type 610");
    check(!tr_projectile_style20_supported_type(0), "type 0 closed");
    check(!tr_projectile_style20_supported_type(1), "arrow closed");
    check(!tr_projectile_style20_supported_type(46), "spear closed");
    check(!tr_projectile_style20_supported_type(56), "type 56 closed");
    check(!tr_projectile_style20_supported_type(63), "type 63 closed");
    check(!tr_projectile_style20_supported_type(-1), "type -1 closed");
    check(!tr_projectile_style20_supported_type(1021), "type 1021 closed");

    rc = tr_tick_phase_resolve("projectile[0]", TR_TICK_SLOT_NONE, &info, &slot);
    check(rc == TR_TICK_OK && info && info->impl == TR_TICK_PHASE_BODY, "projectile body");
    check(slot == 0, "slot 0");
    rc = tr_tick_phase_run(NULL, "projectile[0]", TR_TICK_SLOT_NONE);
    check(rc == TR_TICK_ERR_ARG, "null sim");

    if (g_fails) {
        fprintf(stderr, "FAIL proj_style20_test %d\n", g_fails);
        return 1;
    }
    printf("PASS proj_style20_test types=26\n");
    return 0;
}
