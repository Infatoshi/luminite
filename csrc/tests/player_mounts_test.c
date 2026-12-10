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
        "player.UpdateEffects",
        "player.UpdateFrame",
        "player.MountRunSpeeds",
        "player.CheckMountBuff",
        "player.UpdateJumpHeight",
        "player.JumpMovement",
        "player.UpdateBuffs"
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

    check(tr_mount_supported(0) && tr_mount_supported(1) && tr_mount_supported(3)
          && tr_mount_supported(4) && tr_mount_supported(53),
          "supported ids");
    check(!tr_mount_supported(-1) && !tr_mount_supported(54)
          && !tr_mount_is_cart(0) && !tr_mount_is_cart(3),
          "out of range / not cart");
    check(tr_mount_is_cart(6) && tr_mount_is_cart(16) && tr_mount_is_cart(53),
          "minecart ids");

    if (g_fails) {
        fprintf(stderr, "FAIL player_mounts_test %d\n", g_fails);
        return 1;
    }
    printf("PASS player_mounts_test\n");
    return 0;
}
