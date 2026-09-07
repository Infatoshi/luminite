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
    const char *body[] = {
        "player.UpdateBuffs",
        "player.UpdateLifeRegen",
        "player.UpdateManaRegen",
        "player.UpdateImmunity"
    };
    size_t i;

    for (i = 0; i < sizeof(body) / sizeof(body[0]); i++) {
        info = NULL;
        slot = TR_TICK_SLOT_NONE;
        rc = tr_tick_phase_resolve(body[i], 0, &info, &slot);
        check(rc == TR_TICK_OK && info && info->impl == TR_TICK_PHASE_BODY && info->fn != NULL,
              body[i]);
        rc = tr_tick_phase_run(NULL, body[i], 0);
        check(rc == TR_TICK_ERR_ARG, "null sim");
    }

    if (g_fails) {
        fprintf(stderr, "FAIL player_buffs_test %d\n", g_fails);
        return 1;
    }
    printf("PASS player_buffs_test\n");
    return 0;
}
