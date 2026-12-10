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

    check(tr_projectile_style28_supported_type(118), "frost bolt");
    check(tr_projectile_style28_supported_type(119), "ice blade");
    check(tr_projectile_style28_supported_type(128), "frozen bolt");
    check(tr_projectile_style28_supported_type(129), "ice elemental");
    check(tr_projectile_style28_supported_type(177), "ice spike");
    check(tr_projectile_style28_supported_type(309), "frost hydra");
    check(tr_projectile_style28_supported_type(359), "ice rod");
    check(tr_projectile_style28_supported_type(967), "type 967");
    check(!tr_projectile_style28_supported_type(0), "type 0 closed");
    check(!tr_projectile_style28_supported_type(1), "arrow closed");
    check(!tr_projectile_style28_supported_type(121), "gem staff closed");
    check(!tr_projectile_style28_supported_type(-1), "type -1 closed");
    check(!tr_projectile_style28_supported_type(1021), "type 1021 closed");

    rc = tr_tick_phase_resolve("projectile[0]", TR_TICK_SLOT_NONE, &info, &slot);
    check(rc == TR_TICK_OK && info && info->impl == TR_TICK_PHASE_BODY, "projectile body");
    check(slot == 0, "slot 0");
    rc = tr_tick_phase_run(NULL, "projectile[0]", TR_TICK_SLOT_NONE);
    check(rc == TR_TICK_ERR_ARG, "null sim");

    if (g_fails) {
        fprintf(stderr, "FAIL proj_style28_test %d\n", g_fails);
        return 1;
    }
    printf("PASS proj_style28_test types=8\n");
    return 0;
}
