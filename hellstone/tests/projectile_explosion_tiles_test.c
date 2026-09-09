#include <stdio.h>

#include "terraria/projectile/explosion.h"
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

    check(tr_projectile_style16_supported_type(28), "bomb");
    check(tr_projectile_style16_supported_type(29), "dynamite");
    check(tr_projectile_style16_supported_type(30), "grenade");
    check(tr_projectile_style16_supported_type(37), "sticky bomb");
    check(tr_projectile_style16_supported_type(108), "explosives");
    check(!tr_projectile_style16_supported_type(0), "type 0 closed");
    check(!tr_projectile_style16_supported_type(75), "happy bomb closed");
    check(tr_projectile_kill_explode_tiles(NULL, NULL) == TR_TICK_ERR_ARG,
          "explode null");

    rc = tr_tick_phase_resolve("projectile[0]", TR_TICK_SLOT_NONE, &info, &slot);
    check(rc == TR_TICK_OK && info && info->impl == TR_TICK_PHASE_BODY, "projectile body");
    check(slot == 0, "slot 0");

    if (g_fails) {
        fprintf(stderr, "FAIL projectile_explosion_tiles_test %d\n", g_fails);
        return 1;
    }
    printf("PASS projectile_explosion_tiles_test types=5\n");
    return 0;
}
