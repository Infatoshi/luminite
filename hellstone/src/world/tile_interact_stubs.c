/* Weak stand-ins for chest.c / bed_spawn.c so libhellstone.a (worldgen)
 * can link door.c. Tick binaries provide the strong copies. */

#include "terraria/player/player.h"

__attribute__((weak)) int tr_player_chest_mouse_over(tr_tick_sim_t *sim,
                                                     tr_tick_player_t *p,
                                                     int32_t my_x, int32_t my_y)
{
    (void)p;
    (void)my_x;
    (void)my_y;
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented chest mouse-over without chest.c");
}

__attribute__((weak)) int tr_player_chest_tile_use(tr_tick_sim_t *sim,
                                                   tr_tick_player_t *p,
                                                   int32_t my_x, int32_t my_y,
                                                   int *flag2)
{
    (void)p;
    (void)my_x;
    (void)my_y;
    (void)flag2;
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented chest tile use without chest.c");
}

__attribute__((weak)) int tr_player_chest_check_long(tr_tick_sim_t *sim,
                                                     tr_tick_player_t *p,
                                                     int32_t my_x, int32_t my_y)
{
    (void)p;
    (void)my_x;
    (void)my_y;
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented chest long check without chest.c");
}

__attribute__((weak)) int tr_player_dresser_mouse_over(tr_tick_sim_t *sim,
                                                       tr_tick_player_t *p, int32_t my_x,
                                                       int32_t my_y, int long_distance)
{
    (void)p;
    (void)my_x;
    (void)my_y;
    (void)long_distance;
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented dresser hover without chest.c");
}

__attribute__((weak)) int tr_player_sign_mouse_over(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                                    int32_t my_x, int32_t my_y)
{
    (void)p;
    (void)my_x;
    (void)my_y;
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented sign hover without chest.c");
}

__attribute__((weak)) int tr_player_bed_mouse_over(tr_tick_sim_t *sim,
                                                   tr_tick_player_t *p,
                                                   int32_t my_x, int32_t my_y)
{
    (void)p;
    (void)my_x;
    (void)my_y;
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented bed mouse-over without bed_spawn.c");
}

__attribute__((weak)) int tr_player_bed_tile_use(tr_tick_sim_t *sim,
                                                 tr_tick_player_t *p,
                                                 int32_t slot, int32_t my_x,
                                                 int32_t my_y, int *flag2)
{
    (void)p;
    (void)slot;
    (void)my_x;
    (void)my_y;
    (void)flag2;
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented bed tile use without bed_spawn.c");
}

__attribute__((weak)) int tr_player_altar_mouse_over(tr_tick_sim_t *sim,
                                                     tr_tick_player_t *p,
                                                     int32_t my_x, int32_t my_y)
{
    (void)p;
    (void)my_x;
    (void)my_y;
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented altar mouse-over without item_check_boss.c");
}

__attribute__((weak)) int tr_player_altar_tile_use(tr_tick_sim_t *sim,
                                                   tr_tick_player_t *p,
                                                   int32_t my_x, int32_t my_y,
                                                   int *flag2)
{
    (void)p;
    (void)my_x;
    (void)my_y;
    (void)flag2;
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented altar tile use without item_check_boss.c");
}

__attribute__((weak)) int tr_player_dd2_stand_tile_use(tr_tick_sim_t *sim,
                                                       tr_tick_player_t *p,
                                                       int32_t my_x, int32_t my_y,
                                                       int *flag2)
{
    (void)p;
    (void)my_x;
    (void)my_y;
    (void)flag2;
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented DD2 stand tile use without ai_style_105.c");
}

/* Item.SetDefaults() for a consumed gem (door.c gem lock); item_new.c has
 * the strong definition in the tick build. */
__attribute__((weak)) int tr_item_set_defaults_in_place(tr_tick_item_t *it, uint32_t type)
{
    (void)it;
    (void)type;
    return TR_TICK_ERR_UNIMPLEMENTED;
}

/* tick_worldgen.c has the strong definitions in the tick build; world-only
 * links (libhellstone tests) get these. */
__attribute__((weak)) int tr_tick_minecart_flip_switch_track(tr_tick_sim_t *sim, int32_t i,
                                                            int32_t j)
{
    (void)i;
    (void)j;
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented Minecart.FlipSwitchTrack without tick_worldgen.c");
}

/* Utils.PoofOfSmoke lives in npc/combat.c (tick build). */
__attribute__((weak)) int tr_npc_poof_of_smoke(tr_tick_sim_t *sim, float px, float py)
{
    (void)px;
    (void)py;
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented Utils.PoofOfSmoke without combat.c");
}
