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

    check(tr_projectile_style066_supported_type(387), "retanimini");
    check(tr_projectile_style066_supported_type(388), "spazmamini");
    check(tr_projectile_style066_supported_type(533), "deadly sphere");
    check(!tr_projectile_style066_supported_type(389), "mini retina closed");
    check(tr_projectile_style088_supported_type(465), "cultist orb");
    check(tr_projectile_style088_supported_type(466), "cultist arc");
    check(tr_projectile_style088_supported_type(580), "vortex lightning");
    check(!tr_projectile_style088_supported_type(467), "fireball closed");
    check(tr_projectile_style102_supported_type(539), "stardust jellyfish small");
    check(tr_projectile_style102_supported_type(573), "nebula bolt");
    check(tr_projectile_style102_supported_type(574), "nebula eye");
    check(!tr_projectile_style102_supported_type(576), "nebula shot closed");
    check(tr_projectile_style106_supported_type(569), "spore gas");
    check(tr_projectile_style106_supported_type(570), "spore gas 2");
    check(tr_projectile_style106_supported_type(571), "spore gas 3");
    check(!tr_projectile_style106_supported_type(568), "type 568 closed");
    check(tr_projectile_style108_supported_type(578), "vortex vortex lightning");
    check(tr_projectile_style108_supported_type(579), "vortex vortex portal");
    check(tr_projectile_style108_supported_type(813), "blood nautilus tears");
    check(!tr_projectile_style108_supported_type(577), "type 577 closed");
    check(tr_projectile_style112_supported_type(590), "truffle spore");
    check(tr_projectile_style112_supported_type(644), "rainbow crystal explosion");
    check(tr_projectile_style112_supported_type(836), "dandelion seed");
    check(!tr_projectile_style112_supported_type(643), "rainbow crystal closed");
    check(!tr_projectile_style106_supported_type(-1), "type -1 closed");

    rc = tr_tick_phase_resolve("projectile[0]", TR_TICK_SLOT_NONE, &info, &slot);
    check(rc == TR_TICK_OK && info && info->impl == TR_TICK_PHASE_BODY, "projectile body");
    check(slot == 0, "slot 0");
    rc = tr_tick_phase_run(NULL, "projectile[0]", TR_TICK_SLOT_NONE);
    check(rc == TR_TICK_ERR_ARG, "null sim");

    if (g_fails) {
        fprintf(stderr, "FAIL proj_style66_88_102_106_108_112_test %d\n", g_fails);
        return 1;
    }
    printf("PASS proj_style66_88_102_106_108_112_test types=18\n");
    return 0;
}
