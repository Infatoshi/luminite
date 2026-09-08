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

    check(tr_projectile_style149_supported_type(721), "golf ball");
    check(tr_projectile_style149_supported_type(739), "type 739");
    check(tr_projectile_style149_supported_type(740), "type 740");
    check(tr_projectile_style149_supported_type(741), "type 741");
    check(tr_projectile_style149_supported_type(742), "type 742");
    check(tr_projectile_style149_supported_type(743), "type 743");
    check(tr_projectile_style149_supported_type(744), "type 744");
    check(tr_projectile_style149_supported_type(745), "type 745");
    check(tr_projectile_style149_supported_type(746), "type 746");
    check(tr_projectile_style149_supported_type(747), "type 747");
    check(tr_projectile_style149_supported_type(748), "type 748");
    check(tr_projectile_style149_supported_type(749), "type 749");
    check(tr_projectile_style149_supported_type(750), "type 750");
    check(tr_projectile_style149_supported_type(751), "type 751");
    check(tr_projectile_style149_supported_type(752), "type 752");
    check(!tr_projectile_style149_supported_type(0), "type 0 closed");
    check(!tr_projectile_style149_supported_type(1), "arrow closed");
    check(!tr_projectile_style149_supported_type(722), "club helper closed");
    check(!tr_projectile_style149_supported_type(-1), "type -1 closed");
    check(!tr_projectile_style149_supported_type(753), "type 753 closed");
    for (t = 2; t < 721; t++)
        check(!tr_projectile_style149_supported_type(t), "pre-721 closed");

    rc = tr_tick_phase_resolve("projectile[0]", TR_TICK_SLOT_NONE, &info, &slot);
    check(rc == TR_TICK_OK && info && info->impl == TR_TICK_PHASE_BODY, "projectile body");
    check(slot == 0, "slot 0");
    rc = tr_tick_phase_run(NULL, "projectile[0]", TR_TICK_SLOT_NONE);
    check(rc == TR_TICK_ERR_ARG, "null sim");

    if (g_fails) {
        fprintf(stderr, "FAIL proj_style149_test %d\n", g_fails);
        return 1;
    }
    printf("PASS proj_style149_test types=15\n");
    return 0;
}
