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

    check(tr_projectile_style73_supported_type(419), "fountain red");
    check(tr_projectile_style73_supported_type(420), "fountain green");
    check(tr_projectile_style73_supported_type(421), "fountain blue");
    check(tr_projectile_style73_supported_type(422), "fountain rainbow");
    check(!tr_projectile_style73_supported_type(418), "style73 type 418 closed");
    check(!tr_projectile_style73_supported_type(423), "style73 type 423 closed");

    check(tr_projectile_style92_supported_type(511), "toxic cloud");
    check(tr_projectile_style92_supported_type(512), "toxic cloud 2");
    check(tr_projectile_style92_supported_type(513), "toxic cloud 3");
    check(tr_projectile_style92_supported_type(1007), "gas trap");
    check(!tr_projectile_style92_supported_type(510), "style92 type 510 closed");
    check(!tr_projectile_style92_supported_type(514), "style92 type 514 closed");

    check(tr_projectile_style117_supported_type(608), "solar explosion");
    check(tr_projectile_style117_supported_type(612), "daybreak explosion");
    check(tr_projectile_style117_supported_type(624), "stardust cell");
    check(tr_projectile_style117_supported_type(953), "helfired explosion");
    check(!tr_projectile_style117_supported_type(611), "style117 type 611 closed");
    check(!tr_projectile_style117_supported_type(978), "style117 type 978 closed");

    check(tr_projectile_style144_supported_type(701), "dd2 dragon");
    check(tr_projectile_style144_supported_type(702), "dd2 ghost");
    check(tr_projectile_style144_supported_type(703), "dd2 gato");
    check(tr_projectile_style144_supported_type(764), "upbeat star");
    check(!tr_projectile_style144_supported_type(700), "style144 type 700 closed");
    check(!tr_projectile_style144_supported_type(704), "style144 type 704 closed");

    rc = tr_tick_phase_resolve("projectile[0]", TR_TICK_SLOT_NONE, &info, &slot);
    check(rc == TR_TICK_OK && info && info->impl == TR_TICK_PHASE_BODY, "projectile body");
    check(slot == 0, "slot 0");
    rc = tr_tick_phase_run(NULL, "projectile[0]", TR_TICK_SLOT_NONE);
    check(rc == TR_TICK_ERR_ARG, "null sim");

    if (g_fails) {
        fprintf(stderr, "FAIL proj_style73_92_117_144_test %d\n", g_fails);
        return 1;
    }
    printf("PASS proj_style73_92_117_144_test types=16\n");
    return 0;
}
