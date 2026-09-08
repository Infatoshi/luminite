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

    check(tr_projectile_style161_supported_type(802), "copper shortsword");
    check(tr_projectile_style161_supported_type(842), "terragrim");
    for (t = 938; t <= 945; t++)
        check(tr_projectile_style161_supported_type(t), "ore shortsword");
    check(!tr_projectile_style161_supported_type(0), "type 0 closed");
    check(!tr_projectile_style161_supported_type(1), "arrow closed");
    check(!tr_projectile_style161_supported_type(46), "spear closed");
    check(!tr_projectile_style161_supported_type(801), "type 801 closed");
    check(!tr_projectile_style161_supported_type(803), "type 803 closed");
    check(!tr_projectile_style161_supported_type(841), "type 841 closed");
    check(!tr_projectile_style161_supported_type(843), "type 843 closed");
    check(!tr_projectile_style161_supported_type(937), "type 937 closed");
    check(!tr_projectile_style161_supported_type(946), "type 946 closed");
    check(!tr_projectile_style161_supported_type(-1), "type -1 closed");

    rc = tr_tick_phase_resolve("projectile[0]", TR_TICK_SLOT_NONE, &info, &slot);
    check(rc == TR_TICK_OK && info && info->impl == TR_TICK_PHASE_BODY, "projectile body");
    check(slot == 0, "slot 0");
    rc = tr_tick_phase_run(NULL, "projectile[0]", TR_TICK_SLOT_NONE);
    check(rc == TR_TICK_ERR_ARG, "null sim");

    if (g_fails) {
        fprintf(stderr, "FAIL proj_style161_test %d\n", g_fails);
        return 1;
    }
    printf("PASS proj_style161_test types=10\n");
    return 0;
}
