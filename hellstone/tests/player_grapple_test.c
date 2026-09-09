#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <string.h>

#include "terraria/player/player.h"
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

    check(tr_projectile_style7_supported_type(13), "grappling hook type 13");
    check(!tr_projectile_style7_supported_type(1), "arrow closed");

    rc = tr_tick_phase_resolve("player.GrappleMovement", 0, &info, &slot);
    check(rc == TR_TICK_OK && info && info->impl == TR_TICK_PHASE_BODY
          && info->fn != NULL, "player.GrappleMovement body");
    check(slot == 0, "slot 0");
    rc = tr_tick_phase_run(NULL, "player.GrappleMovement", 0);
    check(rc == TR_TICK_ERR_ARG, "null sim");

    rc = tr_tick_phase_resolve("projectile[0]", TR_TICK_SLOT_NONE, &info, &slot);
    check(rc == TR_TICK_OK && info && info->impl == TR_TICK_PHASE_BODY,
          "projectile[0] body");

    if (g_fails) {
        fprintf(stderr, "FAIL player_grapple_test %d\n", g_fails);
        return 1;
    }
    printf("PASS player_grapple_test\n");
    return 0;
}
