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

    check(tr_projectile_style99_supported_type(534), "code 1");
    check(tr_projectile_style99_supported_type(541), "wood yoyo");
    check(tr_projectile_style99_supported_type(548), "rally");
    check(tr_projectile_style99_supported_type(555), "eye of cthulhu");
    check(tr_projectile_style99_supported_type(562), "format c");
    check(tr_projectile_style99_supported_type(564), "valor");
    check(tr_projectile_style99_supported_type(603), "terrarian");
    check(tr_projectile_style99_supported_type(999), "type 999");
    check(!tr_projectile_style99_supported_type(556), "black counterweight closed");
    check(!tr_projectile_style99_supported_type(561), "yellow counterweight closed");
    check(!tr_projectile_style99_supported_type(0), "type 0 closed");
    check(!tr_projectile_style99_supported_type(1), "arrow closed");
    check(!tr_projectile_style99_supported_type(6), "boomerang closed");
    check(!tr_projectile_style99_supported_type(-1), "type -1 closed");

    rc = tr_tick_phase_resolve("projectile[0]", TR_TICK_SLOT_NONE, &info, &slot);
    check(rc == TR_TICK_OK && info && info->impl == TR_TICK_PHASE_BODY, "projectile body");
    check(slot == 0, "slot 0");
    rc = tr_tick_phase_run(NULL, "projectile[0]", TR_TICK_SLOT_NONE);
    check(rc == TR_TICK_ERR_ARG, "null sim");

    if (g_fails) {
        fprintf(stderr, "FAIL proj_style99_test %d\n", g_fails);
        return 1;
    }
    printf("PASS proj_style99_test types=21\n");
    return 0;
}
