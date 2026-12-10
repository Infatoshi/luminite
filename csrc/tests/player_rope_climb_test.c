#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <string.h>

#include "terraria/player/player.h"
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

    rc = tr_tick_phase_resolve("player.Rope", 0, &info, &slot);
    check(rc == TR_TICK_OK && info && info->impl == TR_TICK_PHASE_BODY
          && info->fn != NULL && slot == 0,
          "player.Rope body");
    rc = tr_tick_phase_resolve("player.Rope", TR_TICK_SLOT_NONE, &info, &slot);
    check(rc == TR_TICK_ERR_SLOT, "player.Rope requires slot");
    rc = tr_player_update_rope(NULL, 0);
    check(rc == TR_TICK_ERR_ARG, "rope requires sim");

    if (g_fails) {
        fprintf(stderr, "FAIL player_rope_climb_test %d\n", g_fails);
        return 1;
    }
    printf("PASS player_rope_climb_test\n");
    return 0;
}
