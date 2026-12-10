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

    check(tr_projectile_style36_supported_type(181), "type 181 Bee");
    check(tr_projectile_style36_supported_type(189), "type 189 Wasp");
    check(tr_projectile_style36_supported_type(307), "type 307 Tiny Eater");
    check(tr_projectile_style36_supported_type(316), "type 316 Bat");
    check(tr_projectile_style36_supported_type(566), "type 566 Giant Bee");
    check(!tr_projectile_style36_supported_type(0), "type 0 closed");
    check(!tr_projectile_style36_supported_type(1), "type 1 closed");
    check(!tr_projectile_style36_supported_type(180), "type 180 closed");
    check(!tr_projectile_style36_supported_type(182), "type 182 closed");
    check(!tr_projectile_style36_supported_type(357), "type 357 closed");
    check(!tr_projectile_style36_supported_type(-1), "type -1 closed");

    rc = tr_tick_phase_resolve("projectile[0]", TR_TICK_SLOT_NONE, &info, &slot);
    check(rc == TR_TICK_OK && info && info->impl == TR_TICK_PHASE_BODY, "projectile body");
    check(slot == 0, "slot 0");
    rc = tr_tick_phase_run(NULL, "projectile[0]", TR_TICK_SLOT_NONE);
    check(rc == TR_TICK_ERR_ARG, "null sim");

    if (g_fails) {
        fprintf(stderr, "FAIL proj_style36_test %d\n", g_fails);
        return 1;
    }
    printf("PASS proj_style36_test types=5\n");
    return 0;
}
