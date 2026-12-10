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

    check(tr_projectile_style139_supported_type(694), "type 694");
    check(tr_projectile_style139_supported_type(695), "type 695");
    check(tr_projectile_style139_supported_type(696), "type 696");
    check(!tr_projectile_style139_supported_type(0), "type 0 closed");
    check(!tr_projectile_style139_supported_type(1), "arrow closed");
    check(!tr_projectile_style139_supported_type(29), "bomb closed");
    check(!tr_projectile_style139_supported_type(691), "trap 691 closed");
    check(!tr_projectile_style139_supported_type(693), "trap 693 closed");
    check(!tr_projectile_style139_supported_type(697), "type 697 closed");
    check(!tr_projectile_style139_supported_type(-1), "type -1 closed");

    rc = tr_tick_phase_resolve("projectile[0]", TR_TICK_SLOT_NONE, &info, &slot);
    check(rc == TR_TICK_OK && info && info->impl == TR_TICK_PHASE_BODY, "projectile body");
    check(slot == 0, "slot 0");
    rc = tr_tick_phase_run(NULL, "projectile[0]", TR_TICK_SLOT_NONE);
    check(rc == TR_TICK_ERR_ARG, "null sim");

    if (g_fails) {
        fprintf(stderr, "FAIL proj_style139_test %d\n", g_fails);
        return 1;
    }
    printf("PASS proj_style139_test types=3\n");
    return 0;
}
