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

    check(tr_projectile_style44_supported_type(228), "type 228");
    check(tr_projectile_style44_supported_type(229), "type 229");
    check(tr_projectile_style44_supported_type(732), "type 732");
    check(!tr_projectile_style44_supported_type(0), "type 0 closed");
    check(!tr_projectile_style44_supported_type(1), "arrow closed");
    check(!tr_projectile_style44_supported_type(227), "type 227 closed");
    check(!tr_projectile_style44_supported_type(230), "type 230 closed");
    check(!tr_projectile_style44_supported_type(731), "type 731 closed");
    check(!tr_projectile_style44_supported_type(733), "type 733 closed");
    check(!tr_projectile_style44_supported_type(-1), "type -1 closed");

    rc = tr_tick_phase_resolve("projectile[0]", TR_TICK_SLOT_NONE, &info, &slot);
    check(rc == TR_TICK_OK && info && info->impl == TR_TICK_PHASE_BODY, "projectile body");
    check(slot == 0, "slot 0");
    rc = tr_tick_phase_run(NULL, "projectile[0]", TR_TICK_SLOT_NONE);
    check(rc == TR_TICK_ERR_ARG, "null sim");

    if (g_fails) {
        fprintf(stderr, "FAIL proj_style44_test %d\n", g_fails);
        return 1;
    }
    printf("PASS proj_style44_test types=3\n");
    return 0;
}
