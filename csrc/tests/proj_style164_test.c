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

    check(tr_projectile_style164_supported_type(831), "storm tiger gem");
    check(tr_projectile_style164_supported_type(970), "abigail minion");
    check(!tr_projectile_style164_supported_type(0), "type 0 closed");
    check(!tr_projectile_style164_supported_type(1), "arrow closed");
    check(!tr_projectile_style164_supported_type(830), "type 830 closed");
    check(!tr_projectile_style164_supported_type(832), "type 832 closed");
    check(!tr_projectile_style164_supported_type(833), "tiger closed");
    check(!tr_projectile_style164_supported_type(969), "type 969 closed");
    check(!tr_projectile_style164_supported_type(971), "type 971 closed");
    check(!tr_projectile_style164_supported_type(-1), "type -1 closed");

    rc = tr_tick_phase_resolve("projectile[0]", TR_TICK_SLOT_NONE, &info, &slot);
    check(rc == TR_TICK_OK && info && info->impl == TR_TICK_PHASE_BODY, "projectile body");
    check(slot == 0, "slot 0");
    rc = tr_tick_phase_run(NULL, "projectile[0]", TR_TICK_SLOT_NONE);
    check(rc == TR_TICK_ERR_ARG, "null sim");

    if (g_fails) {
        fprintf(stderr, "FAIL proj_style164_test %d\n", g_fails);
        return 1;
    }
    printf("PASS proj_style164_test types=2\n");
    return 0;
}
