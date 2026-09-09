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

    check(tr_projectile_style190_supported_type(972), "nights edge");
    check(tr_projectile_style190_supported_type(982), "terra blade");
    check(!tr_projectile_style190_supported_type(983), "true excalibur closed");
    check(!tr_projectile_style190_supported_type(984), "horseman closed");
    check(!tr_projectile_style190_supported_type(997), "excalibur closed");
    check(!tr_projectile_style190_supported_type(0), "type 0 closed");
    check(!tr_projectile_style190_supported_type(1), "arrow closed");
    check(!tr_projectile_style190_supported_type(971), "type 971 closed");
    check(!tr_projectile_style190_supported_type(973), "type 973 closed");
    check(!tr_projectile_style190_supported_type(981), "type 981 closed");
    check(!tr_projectile_style190_supported_type(998), "type 998 closed");
    check(!tr_projectile_style190_supported_type(-1), "type -1 closed");

    rc = tr_tick_phase_resolve("projectile[0]", TR_TICK_SLOT_NONE, &info, &slot);
    check(rc == TR_TICK_OK && info && info->impl == TR_TICK_PHASE_BODY, "projectile body");
    check(slot == 0, "slot 0");
    rc = tr_tick_phase_run(NULL, "projectile[0]", TR_TICK_SLOT_NONE);
    check(rc == TR_TICK_ERR_ARG, "null sim");

    if (g_fails) {
        fprintf(stderr, "FAIL proj_style190_test %d\n", g_fails);
        return 1;
    }
    printf("PASS proj_style190_test types=2\n");
    return 0;
}
