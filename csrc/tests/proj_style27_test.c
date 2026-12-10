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
    static const int32_t supported[] = { 114, 115, 116, 132, 156, 157, 173 };
    int i;

    for (i = 0; i < (int)(sizeof(supported) / sizeof(supported[0])); i++)
        check(tr_projectile_style27_supported_type(supported[i]), "census type");
    check(!tr_projectile_style27_supported_type(0), "type 0 closed");
    check(!tr_projectile_style27_supported_type(1), "type 1 closed");
    check(!tr_projectile_style27_supported_type(113), "type 113 closed");
    check(!tr_projectile_style27_supported_type(117), "type 117 closed");
    check(!tr_projectile_style27_supported_type(121), "type 121 closed");
    check(!tr_projectile_style27_supported_type(172), "type 172 closed");
    check(!tr_projectile_style27_supported_type(174), "type 174 closed");
    check(!tr_projectile_style27_supported_type(-1), "type -1 closed");

    rc = tr_tick_phase_resolve("projectile[0]", TR_TICK_SLOT_NONE, &info, &slot);
    check(rc == TR_TICK_OK && info && info->impl == TR_TICK_PHASE_BODY, "projectile body");
    check(slot == 0, "slot 0");
    rc = tr_tick_phase_run(NULL, "projectile[0]", TR_TICK_SLOT_NONE);
    check(rc == TR_TICK_ERR_ARG, "null sim");

    if (g_fails) {
        fprintf(stderr, "FAIL proj_style27_test %d\n", g_fails);
        return 1;
    }
    printf("PASS proj_style27_test types=7\n");
    return 0;
}
