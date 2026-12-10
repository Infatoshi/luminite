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

    check(tr_projectile_style0_supported_type(0), "none");
    check(tr_projectile_style0_supported_type(457), "phasic warp ejector");
    check(tr_projectile_style0_supported_type(458), "phasic warp disc");
    check(tr_projectile_style0_supported_type(832), "storm tiger attack");
    check(tr_projectile_style0_supported_type(874), "hallow boss death aurora");
    check(tr_projectile_style0_supported_type(924), "fairy queen hymn");
    check(tr_projectile_style0_supported_type(925), "stardust punch");
    check(!tr_projectile_style0_supported_type(1), "arrow closed");
    check(!tr_projectile_style0_supported_type(38), "type 38 closed");
    check(!tr_projectile_style0_supported_type(55), "type 55 closed");
    check(!tr_projectile_style0_supported_type(870), "fairy glowstick closed");
    check(!tr_projectile_style0_supported_type(-1), "type -1 closed");
    check(!tr_projectile_style0_supported_type(1021), "type 1021 closed");

    rc = tr_tick_phase_resolve("projectile[0]", TR_TICK_SLOT_NONE, &info, &slot);
    check(rc == TR_TICK_OK && info && info->impl == TR_TICK_PHASE_BODY, "projectile body");
    check(slot == 0, "slot 0");
    rc = tr_tick_phase_run(NULL, "projectile[0]", TR_TICK_SLOT_NONE);
    check(rc == TR_TICK_ERR_ARG, "null sim");

    if (g_fails) {
        fprintf(stderr, "FAIL proj_style0_test %d\n", g_fails);
        return 1;
    }
    printf("PASS proj_style0_test types=7\n");
    return 0;
}
