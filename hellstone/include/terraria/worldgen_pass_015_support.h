/* Registered pass 15 Wavy Caves support surface, reused by pass 22 cleanup.
 * Queue storage types are tr_worldgen_liquid_t and tr_worldgen_liquid_buffer_t
 * on tr_worldgen_sim_t. This header does not implement the functions.
 *
 * tr_worldgen_kill_tile_basic is WorldGen.KillTile with fail/effectOnly/noItem
 * defaults. Pass 22 cleanup calls that vector on the 3x3 around type 70,
 * including type 59 and type 70 cells. SpreadGrass 59 to 70 with repeat false
 * stays on the landed spread-grass owner; tests here pin that vector.
 */

#ifndef TERRARIA_WORLDGEN_PASS_015_SUPPORT_H
#define TERRARIA_WORLDGEN_PASS_015_SUPPORT_H

#include "terraria/worldgen_sim.h"

enum {
    TR_WG15_OK = 0,
    /* Source C# semantic exception (IndexOutOfRange / NullReference and
     * equivalent). Positive 1 is not a fail-closed native error. */
    TR_WG_CS_EXCEPTION = 1,
    /* Compatibility alias. Equal to TR_WG_CS_EXCEPTION. Pass 15 may catch
     * this exact positive result around one WavyCaverer invocation. Callers
     * with no source catch, including Jungle, must propagate it unchanged. */
    TR_WG15_CS_EXCEPTION = TR_WG_CS_EXCEPTION
};

_Static_assert(TR_WG_CS_EXCEPTION == 1, "TR_WG_CS_EXCEPTION is positive 1");
_Static_assert(TR_WG15_CS_EXCEPTION == TR_WG_CS_EXCEPTION,
               "TR_WG15_CS_EXCEPTION aliases TR_WG_CS_EXCEPTION");

/* Every existing negative TR_WG_ERR_* value is an uncaught fail-closed error.
 * The pass must propagate TR_WG_ERR_UNIMPLEMENTED, INVAL, RANGE, OVERFLOW, and
 * every other negative result. Do not map those to TR_WG_CS_EXCEPTION. */

int tr_worldgen_add_water(tr_worldgen_sim_t *sim, int32_t x, int32_t y);
int tr_worldgen_kill_tile_basic(tr_worldgen_sim_t *sim, int32_t x, int32_t y);
/* CheckTileBreakability2_ShouldTileSurvive chest/dresser arms (WorldGen.cs
 * 45297-45325): 1 when a chest holding items keeps the tile, else 0 after
 * Chest.DestroyChest. */
int tr_worldgen_chest_tile_survives(tr_worldgen_sim_t *sim, int32_t x, int32_t y);
/* Chest.CanDestroyChest (1 or 0) and GetChestItemDrop outside worldgen. */
int tr_worldgen_chest_can_destroy(tr_worldgen_sim_t *sim, int32_t x, int32_t y);
int tr_worldgen_chest_item_drop(tr_worldgen_sim_t *sim, int32_t type, int32_t frame_x,
                                int32_t *out);
/* WorldGen.AttemptFossilShattering (WorldGen.cs 46171-46194) for the tick's
 * KillTile(fail: true) path; neighbours die through kill_tile_basic. */
int tr_worldgen_attempt_fossil_shattering(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                                          int fail);
/* WorldGen.fossilBreak: set while the tick's KillTile has already run the
 * shattering, so kill_tile_basic does not run it again. */
void tr_worldgen_set_fossil_break(int on);
/* The next kill_tile_basic skips its dust loop (the caller ran it). */
void tr_worldgen_kill_dust_done(void);
/* KillTile dust loop: KillTile_GetTileDustAmount calls of
 * KillTile_MakeTileDust (WorldGen.cs 46377-46380), only their genRand
 * rolls; Dust.NewDust itself is the caller's. Returns the dust count. */
int tr_worldgen_kill_tile_dust_rolls(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                                     int fail);
/* WorldGen.CheckTileBreakability WorldGen.cs 45040: *out 0 break, 1 fail,
 * 2 untouched. Returns TR_WG15_OK or an error. */
int tr_worldgen_check_tile_breakability(tr_worldgen_sim_t *sim, int32_t x,
                                        int32_t y, int32_t *out);
/* KillTile with DropBait/DropItems when !gen. Defaults to noItem during
 * worldgen. Tick overrides this so TileFrame vine breaks match 46522. */
int tr_worldgen_kill_tile(tr_worldgen_sim_t *sim, int32_t x, int32_t y);
/* WorldGen.SmashAltar (WorldGen.cs 34128). Weak no-op under gen. */
int tr_worldgen_smash_altar(tr_worldgen_sim_t *sim, int32_t i, int32_t j);
/* TEFoodPlatter at (x, y): mode 0 fails closed when it holds food, mode 1
 * kills the entity, mode 2 returns 1 + item type when one exists (else 0).
 * No-op without a tick. */
int tr_worldgen_food_platter_te(tr_worldgen_sim_t *sim, int32_t x, int32_t y, int mode);
/* TE .Kill for the doll (0), hat rack (1), weapons rack (2), item frame (3)
 * and pylon (4); weak no-op outside the tick build. */
int tr_worldgen_te_kill(tr_worldgen_sim_t *sim, int32_t x, int32_t y, int kind);
/* KillTile's held-item drop for item frames / weapons racks: 1 dropped (the
 * kill stops), 0 nothing held; weak no-op outside the tick build. */
int tr_worldgen_te_held_drop(tr_worldgen_sim_t *sim, int32_t x, int32_t y);
/* Projectile.NewProjectile(source, x, y, 0, 0, type, damage, kb, myPlayer)
 * from a tile break. Weak no-op under gen. */
int tr_worldgen_tile_break_projectile(tr_worldgen_sim_t *sim, float x, float y,
                                      int32_t type, int32_t damage, float knock_back);
/* CheckSign break side effects (WorldGen.cs 29476-29512). */
int tr_worldgen_sign_broken(tr_worldgen_sim_t *sim, int32_t x, int32_t y, int32_t sign_x,
                            int32_t sign_y, int32_t type, int32_t style);
/* WorldGen.KillTile_GetTileDustAmount (WorldGen.cs 49064-49141). */
int tr_worldgen_kill_tile_dust_amount(int32_t type, int16_t frame_x, int fail);
/* KillTile_MakeTileDust (WorldGen.cs 49144) outside worldgen; returns 0
 * when handled, 1 to fall back to the genRand-only roll, <0 on error. */
int tr_worldgen_tile_dust(tr_worldgen_sim_t *sim, int32_t x, int32_t y, int32_t type,
                          int32_t frame_x, int32_t frame_y, int32_t liquid);
/* WorldGen.DropDoorItem WorldGen.cs 51118 (no-op unless a tick is attached). */
int tr_worldgen_drop_door_item(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                               int32_t door_style);
/* Check3x3Wall/2x3/3x2/4x3/6x4 item drop; num, num2 are the style column
 * and row counts. No-op unless a tick is attached. */
int tr_worldgen_wall_multitile_drop(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                                    int32_t type, int32_t num, int32_t num2,
                                    int32_t width, int32_t height);
/* Item.NewItem(source, x, y, w, h, type, stack) outside worldgen (pixel
 * coordinates); a no-op during worldgen. The tick supplies the body. */
int tr_worldgen_new_item_stack(tr_worldgen_sim_t *sim, int32_t x, int32_t y, int32_t w,
                               int32_t h, int32_t type, int32_t stack);
int tr_worldgen_wavy_caverer(tr_worldgen_sim_t *sim, int32_t start_x, int32_t start_y,
                             double wave_strength_scalar, double wave_percent_scalar,
                             int32_t steps, int32_t type);
int tr_worldgen_pass_wavy_caves(tr_worldgen_sim_t *sim);

#endif
