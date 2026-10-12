#ifndef TERRARIA_TICK_WORLDGEN_H
#define TERRARIA_TICK_WORLDGEN_H

#include "terraria/tick_sim.h"

/*
 * Bind tick sim state onto the worldgen tile core (WorldGen.TileFrame,
 * SquareTileFrame, KillTile, PlaceJunglePlant). No second TileFrame.
 */

int tr_tick_wg_attach(tr_tick_sim_t *sim);
void tr_tick_wg_detach(tr_tick_sim_t *sim);
int tr_tick_wg_is_attached(const tr_tick_sim_t *sim);
tr_tick_sim_t *tr_tick_wg_current(void);

/* WorldGen.SquareTileFrame resetFrame true. WorldGen.cs:59379. */
int tr_tick_square_tile_frame(tr_tick_sim_t *sim, int32_t i, int32_t j);
/* Tile.SmoothSlope (Tile.cs 669). */
int tr_tick_smooth_slope(tr_tick_sim_t *sim, int32_t i, int32_t j, int apply_to_neighbors);

/* WorldGen.SquareTileFrame with an explicit resetFrame. WorldGen.cs:59379. */
int tr_tick_square_tile_frame_reset(tr_tick_sim_t *sim, int32_t i, int32_t j,
                                    int reset_frame);

/* WorldGen.SquareWallFrame resetFrame true. WorldGen.cs:59392.
 * OOB center is a Framing no-op. */
int tr_tick_square_wall_frame(tr_tick_sim_t *sim, int32_t i, int32_t j);

/* WorldGen.SquareWallFrame with an explicit resetFrame. WorldGen.cs:59392. */
int tr_tick_square_wall_frame_reset(tr_tick_sim_t *sim, int32_t i, int32_t j,
                                    int reset_frame);

/* WorldGen.RangeFrame. WorldGen.cs:59551. */
int tr_tick_range_frame(tr_tick_sim_t *sim, int32_t start_x, int32_t start_y,
                        int32_t end_x, int32_t end_y);

/* WorldGen.TileFrame resetFrame true. WorldGen.cs:60252. */
int tr_tick_tile_frame(tr_tick_sim_t *sim, int32_t i, int32_t j);

/* WorldGen.TileFrame with explicit resetFrame. WorldGen.cs:60252. */
int tr_tick_tile_frame_ex(tr_tick_sim_t *sim, int32_t i, int32_t j,
                          int reset_frame);

/* Framing.WallFrame. Framing.cs:320. */
int tr_tick_wall_frame(tr_tick_sim_t *sim, int32_t i, int32_t j,
                       int reset_frame);

/* WorldGen.TileFrame with explicit resetFrame. OpenDoor/CloseDoor pass false. */
/* WorldGen.KillTile(i, j, noItem: true). WorldGen.cs:46207. */
int tr_tick_kill_tile_noitem(tr_tick_sim_t *sim, int32_t x, int32_t y);

/* WorldGen.KillTile(i, j) with drops. WorldGen.cs:46207 / 46522. */
int tr_tick_kill_tile(tr_tick_sim_t *sim, int32_t x, int32_t y);

/* WorldGen.KillTile(i, j, fail: true). WorldGen.cs:46387. */
int tr_tick_kill_tile_fail(tr_tick_sim_t *sim, int32_t x, int32_t y);
/* KillTile(fail: true, effectOnly: true), WorldGen.cs 46207-46385. */
int tr_tick_kill_tile_effect_only(tr_tick_sim_t *sim, int32_t x, int32_t y);

/* WorldGen.KillWall. WorldGen.cs:43656. fail 0 drops, fail 1 is the miss arm. */
int tr_tick_kill_wall(tr_tick_sim_t *sim, int32_t x, int32_t y, int fail);

/* WorldGen.SlopeTile default slope 0. WorldGen.cs:59808. */
int tr_tick_slope_tile(tr_tick_sim_t *sim, int32_t i, int32_t j);
/* WorldGen.SlopeTile(i, j, slope). */
int tr_tick_slope_tile_to(tr_tick_sim_t *sim, int32_t i, int32_t j, int32_t slope);
/* WorldGen.PoundTile. WorldGen.cs 59835. */
int tr_tick_pound_tile(tr_tick_sim_t *sim, int32_t i, int32_t j);
/* Minecart.FrameTrack(i, j, pound: true) on a type 314 track. */
int tr_tick_minecart_pound_track(tr_tick_sim_t *sim, int32_t i, int32_t j);
/* Minecart.FlipSwitchTrack Minecart.cs 1136-1156. */
int tr_tick_minecart_flip_switch_track(tr_tick_sim_t *sim, int32_t i, int32_t j);
/* Item type held by the item-holding tile entity of type te_type at (x, y):
 * 1 found, 0 none, -1 state error (sim failure recorded). */
int tr_tick_te_item_type_at(int32_t x, int32_t y, uint8_t te_type, int32_t *item_type);

/* WorldGen.PlaceJunglePlant. WorldGen.cs:33078. */
int tr_tick_place_jungle_plant(tr_tick_sim_t *sim, int32_t x2, int32_t y2,
                               uint16_t type, int32_t style_x, int32_t style_y);

/* WorldGen.plantDye. WorldGen.cs:52799. */
int tr_tick_plant_dye(tr_tick_sim_t *sim, int32_t i, int32_t j, int exotic);

/* WorldGen.PlaceTile. WorldGen.cs:42916. mute/forced match the C# defaults. */
int tr_tick_place_tile(tr_tick_sim_t *sim, int32_t i, int32_t j, int32_t type,
                       int mute, int forced, int32_t plr, int32_t style);

/* WorldGen.SpawnPlanteraThorns. WorldGen.cs 56190-56237. */
int tr_tick_spawn_plantera_thorns(tr_tick_sim_t *sim, float pos_x, float pos_y);

/* WorldGen.PlaceWall. WorldGen.cs:55437. mute false, dedicated-server. */
int tr_tick_place_wall(tr_tick_sim_t *sim, int32_t i, int32_t j, int32_t type,
                       int mute);

/* WorldGen.ReplaceWall. WorldGen.cs:45336. Dust for walls 1/2 is culled.
 * *replaced is the oracle bool (1/0). */
int tr_tick_replace_wall(tr_tick_sim_t *sim, int32_t x, int32_t y,
                         uint16_t target_wall, int *replaced);

/* Same as tr_tick_place_tile, with the oracle bool in *placed (1/0). */
int tr_tick_place_tile_result(tr_tick_sim_t *sim, int32_t i, int32_t j,
                              int32_t type, int mute, int forced, int32_t plr,
                              int32_t style, int *placed);

/* WorldGen.PlaceOasisPlant. WorldGen.cs:32883. */
int tr_tick_place_oasis_plant(tr_tick_sim_t *sim, int32_t x, int32_t y);

/* WorldGen.PlantSeaOat. WorldGen.cs:42005. *planted is the oracle bool. */
int tr_tick_plant_sea_oat(tr_tick_sim_t *sim, int32_t x, int32_t y, int *planted);

/* WorldGen.CheckSeaOat / GrowSeaOat. WorldGen.cs:42026 / 42039. */
int tr_tick_check_sea_oat(tr_tick_sim_t *sim, int32_t x, int32_t y, int *ok);
int tr_tick_grow_sea_oat(tr_tick_sim_t *sim, int32_t x, int32_t y);

/* WorldGen.PlaceTight. WorldGen.cs:31513. */
int tr_tick_place_tight(tr_tick_sim_t *sim, int32_t x, int32_t y);

/* WorldGen.PlaceBamboo. WorldGen.cs:42081. */
int tr_tick_place_bamboo(tr_tick_sim_t *sim, int32_t x, int32_t y);

/* WorldGen.GrowTree. WorldGen.cs:18059. PlayerLOS / TreeGrowFXCheck are
 * presentation after a successful grow; netMode 0 FX is skipped. */
int tr_tick_grow_tree(tr_tick_sim_t *sim, int32_t x, int32_t y);
/* WorldGen.AttemptToGrowTreeFromSapling WorldGen.cs:53770 (tile_growth.c). */
int tr_tick_attempt_grow_tree_from_sapling(tr_tick_sim_t *sim, int32_t x, int32_t y,
                                           int underground);
/* GrowTree / GrowPalmTree / TryGrowingTreeByType set sim->tree_grown. */
/* WorldGen.TreeGrowFXCheck. WorldGen.cs 17734. */
int tr_tick_tree_grow_fx_check(tr_tick_sim_t *sim, int32_t x, int32_t y);

/* WorldGen.GrowPalmTree. WorldGen.cs:15639. */
int tr_tick_grow_palm_tree(tr_tick_sim_t *sim, int32_t x, int32_t y);

/* WorldGen.TryGrowingTreeByType. WorldGen.cs:18547. */
int tr_tick_try_growing_tree_by_type(tr_tick_sim_t *sim, int32_t tree_tile_type,
                                     int32_t x, int32_t y);

/* WorldGen.PlaceCatTail. WorldGen.cs:42273. */
int tr_tick_place_cat_tail(tr_tick_sim_t *sim, int32_t x, int32_t y);

/* WorldGen.CheckCatTail / GrowCatTail / GrowCheckSeaweed. */
int tr_tick_check_cat_tail(tr_tick_sim_t *sim, int32_t x, int32_t y);
int tr_tick_grow_cat_tail(tr_tick_sim_t *sim, int32_t x, int32_t y);
int tr_tick_grow_check_seaweed(tr_tick_sim_t *sim, int32_t x, int32_t y);
int tr_tick_check_lily_pad(tr_tick_sim_t *sim, int32_t x, int32_t y);
int tr_tick_check_alch(tr_tick_sim_t *sim, int32_t x, int32_t y);

/* Incremental tile digest: bind the live checkpoint so tile writers mark
 * dirty chunks. No-op when unbound. */
void tr_tick_dirty_bind(tr_tick_sim_t *sim);
void tr_tick_dirty_unbind(void);
void tr_tick_dirty_xy(int32_t x, int32_t y);
/* Port-only probe: shake the first qualifying tree on GROUND N times. */
int tr_tick_shake_tree_probe(tr_tick_sim_t *sim, int32_t ground, int32_t n, int32_t *out_x,
                             int32_t *out_y);

/* TileEntity lookups on the checkpoint (TileEntity.ByPosition / ByID). */
int tr_tick_te_find(tr_tick_sim_t *sim, int32_t x, int32_t y, int32_t te_type, int32_t *id);
int tr_tick_te_type_by_id(tr_tick_sim_t *sim, int32_t id, int32_t *te_type);
int tr_tick_te_food_platter_item(tr_tick_sim_t *sim, int32_t x, int32_t y, int *found,
                                 int32_t *item_type);

/* WorldGen.Convert tiles=true walls=true. WorldGen.cs:39908. */
int tr_tick_worldgen_convert(tr_tick_sim_t *sim, int32_t i, int32_t j,
                             int32_t conversion_type, int32_t size);

/* WorldGen.Convert with explicit tiles/walls flags. WorldGen.cs:39908.
 * SpreadInfectionToNearbyTile uses size 0, tiles true, walls false.
 * WallLoader.Convert fallback uses size 0, tiles false; TileLoader.Convert
 * fallback uses walls false. convert_parts is the hardmode-start name. */
int tr_tick_worldgen_convert_flags(tr_tick_sim_t *sim, int32_t i, int32_t j,
                                   int32_t conversion_type, int32_t size,
                                   int tiles, int walls);
int tr_tick_worldgen_convert_parts(tr_tick_sim_t *sim, int32_t i, int32_t j,
                                   int32_t conversion_type, int32_t size,
                                   int tiles, int walls);

/* WorldGen.ReplaceTile (block swap) WorldGen.cs 45369-45389; *ok is the
 * bool. WouldTileReplacementWork 45502 and IsTileReplacable 45197. */
int tr_tick_replace_tile(tr_tick_sim_t *sim, int32_t x, int32_t y, uint16_t target,
                         int32_t style, int *ok);
int tr_tick_would_tile_replacement_work(const tr_tick_sim_t *sim, int32_t with, int32_t x,
                                        int32_t y);
int tr_tick_is_tile_replacable(const tr_tick_sim_t *sim, int32_t x, int32_t y);

int tr_tick_tile_dust_rolls(tr_tick_sim_t *sim, int32_t x, int32_t y, int fail);

#endif
