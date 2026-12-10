#include <stdio.h>

#include "terraria/projectile/projectile.h"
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

    rc = tr_tick_phase_resolve("projectile[0]", TR_TICK_SLOT_NONE, &info, &slot);
    check(rc == TR_TICK_OK && info && info->impl == TR_TICK_PHASE_BODY,
          "projectile body");
    check(slot == 0, "slot 0");
    rc = tr_tick_phase_run(NULL, "projectile[0]", TR_TICK_SLOT_NONE);
    check(rc == TR_TICK_ERR_ARG, "null sim");
    check(tr_projectile_find_oldest(NULL) == 1000, "null sim oldest");

    if (g_fails) {
        fprintf(stderr, "FAIL projectile_hostile_hit_residues_test %d\n", g_fails);
        return 1;
    }
    printf("PASS projectile_hostile_hit_residues_test\n");
    return 0;
}
