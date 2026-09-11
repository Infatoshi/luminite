#include <stdio.h>

#include "terraria/npc/npc.h"
#include "terraria/npc/npc_ai.h"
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

    check(tr_npc_find_frame_is_town_like_type(22), "guide 22 town-like");
    check(tr_npc_find_frame_is_town_like_type(21), "skeleton 21 town-like");
    check(tr_npc_find_frame_is_town_like_type(37), "old man 37 town-like");
    check(!tr_npc_find_frame_is_town_like_type(3), "zombie 3 not town-like");
    check(!tr_npc_find_frame_is_town_like_type(2), "demon eye 2 not town-like");
    check(!tr_npc_find_frame_is_town_like_type(13), "eow 13 not town-like");
    check(!tr_npc_find_frame_is_town_like_type(-1), "type -1 closed");
    check(tr_npc_style7_supported_type(37), "style7 type 37 still supported");
    check(!tr_npc_style7_supported_type(22), "style7 type 22 still closed");
    check(tr_npc_style6_supported_type(13), "style6 type 13 supported");
    check(tr_npc_style3_supported_type(21), "style3 type 21 supported");
    check(tr_npc_style24_supported_type(611), "style24 owl supported");

    rc = tr_tick_phase_resolve("npc[0]", TR_TICK_SLOT_NONE, &info, &slot);
    check(rc == TR_TICK_OK && info && info->impl == TR_TICK_PHASE_BODY, "npc body");
    rc = tr_tick_phase_run(NULL, "npc[0]", TR_TICK_SLOT_NONE);
    check(rc == TR_TICK_ERR_ARG, "null sim");

    if (g_fails) {
        fprintf(stderr, "FAIL npc_find_frame_styles_test %d\n", g_fails);
        return 1;
    }
    printf("PASS npc_find_frame_styles_test\n");
    return 0;
}
