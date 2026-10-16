#ifndef TERRARIA_WORLDGEN_TILE_CORE_H
#define TERRARIA_WORLDGEN_TILE_CORE_H

#include <stdbool.h>
#include <stdint.h>

#include "terraria/worldgen_sim.h"

/*
 * Pass-20 Full Desert, pass-21 Floating Islands, pass-22 Mushroom Patches,
 * pass-23 MarbleBiome.PlaceSlab, pass-56 Ice PlaceTile 162, and TileFrame
 * of living wood 191 / leaves 192 / silt 123 / thin ice 162 / snow 147 /
 * ice 161 / cobweb 51 / HellSpecial 75 and 76.
 * Oracle: WorldGen.PlaceTile, TileFrame, SquareTileFrame, Tile.SmoothSlope,
 * CanPoundTile, Tile.ResetToType, WorldUtils.TileFrame(frameNeighbors),
 * and WorldGen.PlaceTight. Types from the standard b020/b021 fixtures plus
 * PlaceTile 165, 187, 484, and 485. Pass 21 adds inactive-cell framing and
 * types 0, 189, and 196. Pass 22 adds PlaceTile type 59 on an inactive cell
 * and TileFrame of type 70 so KillTile/PlaceTile cleanup can square-frame
 * mushroom grass. Pass 23 adds TileFrame of marble 367 / granite 368 and
 * TileID.Sets.Ore, ResetToType with ore preservation, and PlaceTight.
 * Pass 56 adds PlaceTile default-branch type 162 (WorldGen.cs 43604-43609)
 * with frameX/Y reset from -1 to 0 before SquareTileFrame. Pass 77 adds
 * PlaceTile 130/137/138, Place1x1 135, Check1x1 kill, Check2x2 destroy of
 * boulders, CheckPot destroy plus Gore type draws, and CheckSuper 443.
 * Pass 86 adds PlaceTile default-branch type 51 (cobweb, WorldGen.cs 43604-43609)
 * without resetting frames. Pass 85 adds PlaceTile/CheckDye
 * type 227, PlaceTile 656, CheckTree, PlantCheck, CheckAlch, and TileFrame
 * of hanging moss 184. Pass 87 adds PlaceTile plants 3/24/110/201/637
 * (WorldGen.cs 43014-43073) and TileFrame of corruption thorns 32 /
 * crimson vines 352 (61821-61828). Pass 89 adds CheckJunglePlant of
 * 233/236/238, TileFrame of vines (IsVine at WorldGen.cs 64300), and
 * Conversion.Thorn 32/69/352/655. Pass 91 adds PlaceTile
 * types 3/24/110/201/637 (WorldGen.cs 43014-43073) and IsFitToPlaceFlowerIn
 * (41945-41963). Pass 95 adds PlaceTile type 184 (WorldGen.cs 43162-43177)
 * so moss plants attach to moss and moss-brick faces. Pass 99 adds PlaceTile 81
 * (coral, WorldGen.cs 42943-42954 then 43582-43586) and 324 (seashells via
 * Place1x1 30683-30689), TileFrame of cactus 80 (CactusFrame 40606-40783 /
 * CheckCactus 38914-38949), coral 81 (61075-61093), seashell 324 (60538-60541),
 * sea oat 529 (60499-60510), oasis plant 530 (CheckOasisPlant 32940-32997),
 * and palm 323 (CheckPalmTree 61164-61166). Pass 103 adds PlaceLilyPad 518,
 * PlaceCatTail 519, GrowCatTail, PlaceBamboo 571, PlaceUnderwaterPlant 549,
 * GrowCheckSeaweed, and TileFrame CheckLilyPad/CheckCatTail/CheckBamboo/
 * CheckUnderwaterPlant (WorldGen.cs 42050-42813, 60289-60300). Pass 43 adds PlaceTile 10/15/19/304, PlaceSmallPile 185, Check3x3 of living loom 304,
 * and CheckPile of 185 so SquareTileFrame of living-tree furniture can
 * TileFrame living wood 191 / leaves 192 neighbors. Pass 48 adds
 * TileFrame of hive 225 / lihzard 226 (TileMergeAttempt -2 Mud at
 * WorldGen.cs 61784-61787) and honey 229. Pass 88 adds PlaceTile 61
 * (jungle plants / thorns 69) and 71 (glowing mushrooms), PlaceCatTail /
 * GrowCatTail / CheckCatTail of 519, and TileFrame of thorns 69
 * (WorldGen.cs 61829-61831). Pass 97 adds PlaceTile 231
 * (Place3x3, WorldGen.cs 43352-43354) and Check3x3 of larva 231
 * (WorldGen.cs 61251-61271). Pass 90 adds TileFrame of
 * vines (WorldGen.cs 64300-64374), CheckPot destroy under gen
 * (40989-41139), and CheckJunglePlant 233/236/238 (33200-33326).
 * Pass 106 adds TileFrame of mushroom stem 72 (WorldGen.cs 61101-61134),
 * palm 323 CheckPalmTree (61164-61166 / 39118-39163), geyser 461 with
 * 373-375 CheckDangler (61290-61298), living mahogany 383 / leaves 384
 * (61848-61852), and CheckSuper 485's post-destroy TileFrame (33565-33570).
 *
 * Wall framing stays in wall_frame.c. Liquid.AddWater stays in pass-15
 * support. Unsupported frame or placement paths return
 * TR_WG_ERR_UNIMPLEMENTED before mutation.
 */

enum {
    TR_TILE_CORE_DIRT = 0,
    TR_TILE_CORE_STONE = 1,
    TR_TILE_CORE_SAND = 53,
    TR_TILE_CORE_MUD = 59,
    TR_TILE_CORE_MUSHROOM_GRASS = 70,
    TR_TILE_CORE_TIGHT = 165,
    TR_TILE_CORE_LARGE_PILE = 186,
    TR_TILE_CORE_LARGE_PILE2 = 187,
    TR_TILE_CORE_CLOUD = 189,
    TR_TILE_CORE_RAIN_CLOUD = 196,
    TR_TILE_CORE_MARBLE = 367,
    TR_TILE_CORE_GRANITE = 368,
    TR_TILE_CORE_SANDSTONE = 396,
    TR_TILE_CORE_HARDENED_SAND = 397,
    TR_TILE_CORE_DESERT_FOSSIL = 404,
    TR_TILE_CORE_ROLLING_CACTUS = 484,
    TR_TILE_CORE_ANTLION_EGGS = 485
};

/* WorldGen.CanPoundTile. 1 yes, 0 no, negative fail-closed. */
int tr_worldgen_can_pound_tile(tr_worldgen_sim_t *sim, int32_t x, int32_t y);
/* WorldGen.GetItemDrop_Chair WorldGen.cs 29027. */
int32_t tr_worldgen_get_item_drop_chair(int32_t style);

/*
 * Tile.SmoothSlope. apply_to_neighbors true visits +x, -x, +y, -y first.
 * sync is unused (dedicated-server / worldgen has no NetMessage).
 */
int tr_worldgen_smooth_slope(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                             int apply_to_neighbors);

/* WorldGen.TileFrame. reset_frame draws genRand.Next(0, 3) for merge tiles. */
int tr_worldgen_tile_frame(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                           int reset_frame);

/*
 * WorldUtils.TileFrame(x, y, frameNeighbors: true). Center then +x, -x, +y,
 * -y, each with resetFrame true. Independent TileFrame contexts.
 */
int tr_worldgen_tile_frame_neighbors(tr_worldgen_sim_t *sim, int32_t x,
                                     int32_t y);

/*
 * WorldGen.SquareTileFrame. Nine cells in oracle order. Only the center
 * call receives reset_frame.
 */
int tr_worldgen_square_tile_frame(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                                  int reset_frame);

/*
 * WorldGen.RangeFrame. Rectangular framing over
 * [start_x - 1, end_x + 1] x [start_y - 1, end_y + 1].
 */
int tr_worldgen_range_frame(tr_worldgen_sim_t *sim, int32_t start_x,
                            int32_t start_y, int32_t end_x, int32_t end_y);

/*
 * Tile.ResetToType. Keeps wall. Clears liquid, visibility, frames, and
 * state bits, then sets active and type.
 */
int tr_worldgen_reset_to_type(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                              uint16_t type);

/*
 * PlaceSlab ResetToType(TileID.Sets.Ore[tile.type] ? tile.type : num).
 * Ore keeps its type. Other tiles become replacement.
 */
int tr_worldgen_reset_to_type_preserve_ore(tr_worldgen_sim_t *sim, int32_t x,
                                           int32_t y, uint16_t replacement);

/*
 * WorldGen.PlaceTight(x, y, spiders: false). Draws genRand.Next(2) then
 * Next(3) after the shimmer check. Does not SquareTileFrame. Spiders is
 * unsupported.
 */
int tr_worldgen_place_tight(tr_worldgen_sim_t *sim, int32_t x, int32_t y);

/*
 * WorldGen.PlaceTile. Returns 1 if the oracle bool is true, 0 if false,
 * negative if the native path is unsupported. Desert uses mute true and
 * forced true. Pass 22 places type 59 with mute and forced default false
 * on Collision.EmptyTile cells.
 */
int tr_worldgen_place_tile(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                           int32_t type, bool mute, bool forced, int32_t plr,
                           int32_t style);

/*
 * WorldGen.PlaceSmallPile. Returns 1 if the oracle bool is true, 0 if
 * false, negative if the native path is unsupported. Does not
 * SquareTileFrame. type is the placed tile (185 in GrowLivingTree).
 */
int tr_worldgen_place_small_pile(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                                 int32_t x_style, int32_t y_style,
                                 uint16_t type);

/*
 * WorldGen.PlacePot. Returns 1 if placed (oracle true), 0 if not placed
 * (oracle false), negative on fatal error.
 * WorldGen.cs:38872-38912.
 */
int tr_worldgen_place_pot(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                          uint16_t type, int32_t style);

/*
 * WorldGen.Place2xX. Returns TR_WG_OK on success, negative on error.
 * WorldGen.cs:28867-28920.
 */
int tr_worldgen_place_2x_x(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                           uint16_t type, int32_t style);

/*
 * WorldGen.PlaceAlch. Returns 1 if placed (oracle true), 0 if not placed
 * (oracle false), negative on error.
 * WorldGen.cs:30822-30883.
 */
int tr_worldgen_place_alch(tr_worldgen_sim_t *sim, int32_t x, int32_t y,
                           int32_t style);

/* WorldGen.CheckAlch. WorldGen.cs 31213-31291. */
int tr_worldgen_check_alch(tr_worldgen_sim_t *sim, int32_t x, int32_t y);

/*
 * WorldGen.SwitchFountain. WorldGen.cs:36150-36177.
 */
int tr_worldgen_switch_fountain(tr_worldgen_sim_t *sim, int32_t i, int32_t j);

/*
 * Pass 103 water plants. Place helpers return 1 if the oracle bool is true,
 * 0 if false, negative on error. Grow and Check helpers return TR_WG_OK or
 * negative. PlaceCatTail writes Point(-1,-1) on a miss.
 */
int tr_worldgen_place_lily_pad(tr_worldgen_sim_t *sim, int32_t x, int32_t j);
int tr_worldgen_place_cat_tail(tr_worldgen_sim_t *sim, int32_t x, int32_t j,
                               int32_t *out_x, int32_t *out_y);
int tr_worldgen_grow_cat_tail(tr_worldgen_sim_t *sim, int32_t x, int32_t j);
int tr_worldgen_place_bamboo(tr_worldgen_sim_t *sim, int32_t x, int32_t y);
int tr_worldgen_grow_check_seaweed(tr_worldgen_sim_t *sim, int32_t x,
                                   int32_t y);
int tr_worldgen_place_underwater_plant(tr_worldgen_sim_t *sim, uint16_t type,
                                       int32_t x, int32_t y);
int tr_worldgen_check_lily_pad(tr_worldgen_sim_t *sim, int32_t x, int32_t y);
int tr_worldgen_check_cat_tail(tr_worldgen_sim_t *sim, int32_t x, int32_t j);
int tr_worldgen_check_bamboo(tr_worldgen_sim_t *sim, int32_t x, int32_t y);
int tr_worldgen_check_underwater_plant(tr_worldgen_sim_t *sim, uint16_t type,
                                       int32_t x, int32_t y);

/* Music box item for frameY row num3 (WorldGen.CheckMB WorldGen.cs 36246-36368;
 * Player.TileInteractionsMouseOver uses the same rows, Player.cs 28220). */
int32_t tr_music_box_item(int32_t type, int32_t num3);
/* Grandfather clock (104) item for style frameX / 36. */
int32_t tr_clock_item(int32_t num7);

/* WorldGen.KillTile cracked-brick projectile hook (WorldGen.cs 46504-46514);
 * the tick build supplies it (src/world/tile_fall.c). */
int tr_worldgen_cracked_brick_projectile(tr_worldgen_sim_t *sim, int32_t i, int32_t j,
                                         int32_t proj_type);

/* Dresser 88 / campfire 215 large-object item drop, 0 for other types. */
int32_t tr_worldgen_large_object_item(int32_t type, int32_t frame_x);

#endif
