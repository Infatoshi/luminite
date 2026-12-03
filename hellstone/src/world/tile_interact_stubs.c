/* Weak stand-ins for chest.c / bed_spawn.c so libhellstone.a (worldgen)
 * can link door.c. Tick binaries provide the strong copies. */

#include "terraria/player/player.h"

#include <stdlib.h>
#include <string.h>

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

__attribute__((weak)) int tr_player_sign_tile_use(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                                  int32_t my_x, int32_t my_y, int *flag2)
{
    (void)p;
    (void)my_x;
    (void)my_y;
    (void)flag2;
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented sign use without chest.c");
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
__attribute__((weak)) int tr_item_set_defaults_in_place(tr_tick_sim_t *sim, tr_tick_item_t *it,
                                                       uint32_t type)
{
    (void)sim;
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

/* tr_tick_sim_pool lives in tick/tick_sim.c. World-only links (libhellstone
 * tests run one sim per process) get one process-wide block per id. */
__attribute__((weak)) void *tr_tick_sim_pool(tr_tick_sim_t *sim, int id, size_t size)
{
    static void *blocks[TR_TICK_SIM_POOL_IDS];
    static size_t sizes[TR_TICK_SIM_POOL_IDS];
    (void)sim;
    if (id < 0 || id >= TR_TICK_SIM_POOL_IDS || size == 0)
        return NULL;
    if (!blocks[id]) {
        blocks[id] = calloc(1, size);
        if (!blocks[id])
            return NULL;
        sizes[id] = size;
    }
    return sizes[id] == size ? blocks[id] : NULL;
}

/* Dust.NewDust lives in npc/combat.c (tick build). */
__attribute__((weak)) int tr_npc_dust_new(tr_tick_sim_t *sim, float x, float y, int32_t width,
                                          int32_t height, int32_t type, float speed_x,
                                          float speed_y, int32_t alpha, uint8_t cr, uint8_t cg,
                                          uint8_t cb, uint8_t ca, float scale, int32_t *out_slot)
{
    (void)x; (void)y; (void)width; (void)height; (void)type; (void)speed_x; (void)speed_y;
    (void)alpha; (void)cr; (void)cg; (void)cb; (void)ca; (void)scale; (void)out_slot;
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented Dust.NewDust without combat.c");
}

/* new Item() lives in item/item_new.c (tick build); world-only links zero it. */
__attribute__((weak)) void tr_item_construct_new(tr_tick_item_t *it)
{
    memset(it, 0, sizeof(*it));
}

/* The doll / hat rack interaction (door.c) in world-only links. */
__attribute__((weak)) int tr_tick_te_find(tr_tick_sim_t *sim, int32_t x, int32_t y,
                                          int32_t te_type, int32_t *id)
{
    (void)x; (void)y; (void)te_type;
    *id = -1;
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented TileEntity lookup without tick_worldgen.c");
}

__attribute__((weak)) int tr_recipe_find_recipes(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    (void)p;
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented Recipe.FindRecipes without find_recipes.c");
}

__attribute__((weak)) int tr_tick_sim_intern(tr_tick_sim_t *sim, const char *ptr, int32_t len,
                                             int32_t *out)
{
    (void)sim; (void)ptr; (void)len;
    *out = -1;
    return 1;
}

__attribute__((weak)) int tr_tick_te_food_platter_item(tr_tick_sim_t *sim, int32_t x, int32_t y,
                                                       int *found, int32_t *item_type)
{
    (void)x; (void)y;
    *found = 0;
    *item_type = 0;
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented TileEntity lookup without tick_worldgen.c");
}
