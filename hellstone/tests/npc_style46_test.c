#include <stdio.h>

#include "terraria/npc/npc.h"
#include "terraria/npc/npc_ai.h"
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
    static const int32_t types[] = {
        246
    };
    size_t i;
    const tr_tick_phase_info_t *info = NULL;
    int32_t slot = TR_TICK_SLOT_NONE;
    int rc;

    check(sizeof(types) / sizeof(types[0]) == 1, "census style-46 type count");
    for (i = 0; i < sizeof(types) / sizeof(types[0]); i++)
        check(tr_npc_style46_supported_type(types[i]), "supported type");
    check(!tr_npc_style46_supported_type(0), "type 0 closed");
    check(!tr_npc_style46_supported_type(1), "type 1 closed");
    check(!tr_npc_style46_supported_type(245), "type 245 closed");
    check(!tr_npc_style46_supported_type(247), "type 247 closed");
    check(!tr_npc_style46_supported_type(248), "type 248 closed");
    check(!tr_npc_style46_supported_type(249), "type 249 closed");
    check(!tr_npc_style46_supported_type(-1), "type -1 closed");
    check(tr_projectile_new_supported_type(258), "new type 258");
    check(tr_projectile_new_supported_type(259), "new type 259");

    rc = tr_tick_phase_resolve("npc[0]", TR_TICK_SLOT_NONE, &info, &slot);
    check(rc == TR_TICK_OK && info && info->impl == TR_TICK_PHASE_BODY, "npc body");
    rc = tr_tick_phase_run(NULL, "npc[0]", TR_TICK_SLOT_NONE);
    check(rc == TR_TICK_ERR_ARG, "null sim");

    if (g_fails) {
        fprintf(stderr, "FAIL npc_style46_test %d\n", g_fails);
        return 1;
    }
    printf("PASS npc_style46_test types=1\n");
    return 0;
}
