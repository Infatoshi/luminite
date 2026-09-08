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

    check(tr_projectile_style131_supported_type(664), "type 664");
    check(tr_projectile_style131_supported_type(666), "type 666");
    check(tr_projectile_style131_supported_type(668), "type 668");
    check(!tr_projectile_style131_supported_type(0), "type 0 closed");
    check(!tr_projectile_style131_supported_type(1), "type 1 closed");
    check(!tr_projectile_style131_supported_type(663), "type 663 closed");
    check(!tr_projectile_style131_supported_type(665), "type 665 closed");
    check(!tr_projectile_style131_supported_type(667), "type 667 closed");
    check(!tr_projectile_style131_supported_type(706), "type 706 closed");
    check(!tr_projectile_style131_supported_type(-1), "type -1 closed");

    rc = tr_tick_phase_resolve("projectile[0]", TR_TICK_SLOT_NONE, &info, &slot);
    check(rc == TR_TICK_OK && info && info->impl == TR_TICK_PHASE_BODY, "projectile body");
    check(slot == 0, "slot 0");
    rc = tr_tick_phase_run(NULL, "projectile[0]", TR_TICK_SLOT_NONE);
    check(rc == TR_TICK_ERR_ARG, "null sim");

    if (g_fails) {
        fprintf(stderr, "FAIL proj_style131_test %d\n", g_fails);
        return 1;
    }
    printf("PASS proj_style131_test types=3\n");
    return 0;
}
