#include <stdio.h>

#include "terraria/projectile/projectile.h"
#include "terraria/projectile/projectile_ai.h"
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
        46, 47, 49, 64, 66, 97, 105, 130, 153, 212, 215, 218, 222, 342, 367,
        368, 730, 877, 878, 879
    };
    size_t i;

    for (i = 0; i < sizeof(types) / sizeof(types[0]); i++)
        check(tr_projectile_style19_supported_type(types[i]), "census type");
    check(!tr_projectile_style19_supported_type(0), "type 0 closed");
    check(!tr_projectile_style19_supported_type(1), "type 1 closed");
    check(!tr_projectile_style19_supported_type(45), "type 45 closed");
    check(!tr_projectile_style19_supported_type(48), "type 48 closed");
    check(!tr_projectile_style19_supported_type(50), "type 50 closed");
    check(!tr_projectile_style19_supported_type(880), "type 880 closed");
    check(!tr_projectile_style19_supported_type(-1), "type -1 closed");

    rc = tr_tick_phase_resolve("projectile[0]", TR_TICK_SLOT_NONE, &info, &slot);
    check(rc == TR_TICK_OK && info && info->impl == TR_TICK_PHASE_BODY, "projectile body");
    check(slot == 0, "slot 0");
    rc = tr_tick_phase_run(NULL, "projectile[0]", TR_TICK_SLOT_NONE);
    check(rc == TR_TICK_ERR_ARG, "null sim");

    if (g_fails) {
        fprintf(stderr, "FAIL proj_style19_test %d\n", g_fails);
        return 1;
    }
    printf("PASS proj_style19_test types=20\n");
    return 0;
}
