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
    static const int32_t types[] = {
        841, 847, 848, 849, 912, 913, 914, 915, 952
    };
    size_t i;

    for (i = 0; i < sizeof(types) / sizeof(types[0]); i++)
        check(tr_projectile_style165_supported_type(types[i]), "whip type");
    check(!tr_projectile_style165_supported_type(0), "type 0 closed");
    check(!tr_projectile_style165_supported_type(1), "arrow closed");
    check(!tr_projectile_style165_supported_type(840), "type 840 closed");
    check(!tr_projectile_style165_supported_type(842), "type 842 closed");
    check(!tr_projectile_style165_supported_type(846), "type 846 closed");
    check(!tr_projectile_style165_supported_type(850), "type 850 closed");
    check(!tr_projectile_style165_supported_type(911), "type 911 closed");
    check(!tr_projectile_style165_supported_type(916), "type 916 closed");
    check(!tr_projectile_style165_supported_type(951), "type 951 closed");
    check(!tr_projectile_style165_supported_type(953), "type 953 closed");
    check(!tr_projectile_style165_supported_type(-1), "type -1 closed");

    rc = tr_tick_phase_resolve("projectile[0]", TR_TICK_SLOT_NONE, &info, &slot);
    check(rc == TR_TICK_OK && info && info->impl == TR_TICK_PHASE_BODY, "projectile body");
    check(slot == 0, "slot 0");
    rc = tr_tick_phase_run(NULL, "projectile[0]", TR_TICK_SLOT_NONE);
    check(rc == TR_TICK_ERR_ARG, "null sim");

    if (g_fails) {
        fprintf(stderr, "FAIL proj_style165_test %d\n", g_fails);
        return 1;
    }
    printf("PASS proj_style165_test types=9\n");
    return 0;
}
