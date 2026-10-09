/* TileObject placement for multi-tile objects (PlaceThing newObjectType).
 * Oracle: Player.cs 32869-32888 (CanPlace branch), 33135-33183
 * (PlaceThing_Tiles_PlaceIt), 34140-34180 (BlockPlacementIfOverPlayers);
 * TileObject.cs 24-144 (Place) and 145-685 (CanPlace); TileObjectData.cs
 * GetTileData 4971, CalculatePlacementStyle 1781, LiquidPlace 1658,
 * CallPostPlacementPlayerHook 5068; TETrainingDummy.cs 93-114 and
 * TELogicSensor.cs 151-320 (placement hooks).
 *
 * TileObjectData entries are ported by hand for the types listed in
 * k_tods; every other CustomPlace type fails closed. Anchors other than
 * AnchorBottom, wall anchors, CanPlace hooks and random styles fail closed.
 */

#include "terraria/player/player.h"
#include "terraria/rng_stream.h"

#include "terraria/tables/tile_sets.h"
#include "terraria/tick_checkpoint.h"
#include "terraria/tick_worldgen.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"

#include <string.h>

enum {
    AT_SOLID_TILE = 1,
    AT_SOLID_WITH_TOP = 2,
    AT_TABLE = 4,
    AT_SOLID_SIDE = 8,
    AT_TREE = 0x10,
    AT_ALTERNATE_TILE = 0x20,
    AT_EMPTY_TILE = 0x40
};

enum { LP_ALLOWED = 0, LP_NOT_ALLOWED = 1, LP_ONLY_IN_LIQUID = 2, LP_ONLY_IN_FULL = 3 };
enum { DIR_NONE = 0, DIR_PLACE_LEFT = 1, DIR_PLACE_RIGHT = 2 };
enum { HOOK_NONE = 0, HOOK_TRAINING_DUMMY = 1, HOOK_LOGIC_SENSOR = 2 };

typedef struct {
    int32_t type;
    int32_t count;
    int32_t start;
} tod_anchor_t;

enum { HOOK_DISPLAY_DOLL = 3, HOOK_ITEM_FRAME = 4, HOOK_CHEST = 5 };

typedef struct {
    int32_t width;
    int32_t height;
    int32_t origin_x;
    int32_t origin_y;
    int32_t coord_width;
    int32_t coord_padding;
    int32_t coord_heights[3];
    int32_t style_horizontal;
    int32_t style_multiplier;
    int32_t style_wrap_limit;
    int32_t style_line_skip;
    int32_t style;
    int32_t direction;
    tod_anchor_t bottom;
    tod_anchor_t top;
    tod_anchor_t left;
    tod_anchor_t right;
    int32_t anchor_wall;
    const int32_t *invalid_tiles;
    int32_t n_invalid;
    int32_t water_placement;
    int32_t lava_placement;
    int32_t hook;
    int32_t hook_processed;
    int32_t padfix_y; /* CoordinatePaddingFix.Y */
    int32_t random_style_range; /* RandomStyleRange */
    const int32_t *alt_tiles; /* AnchorAlternateTiles */
    int32_t n_alt;
} tod_t;

#define A_2XX_BOTTOM { AT_SOLID_TILE | AT_SOLID_WITH_TOP | AT_SOLID_SIDE, 2, 0 }
#define A_2X2_BOTTOM { AT_SOLID_TILE | AT_SOLID_WITH_TOP | AT_TABLE | AT_SOLID_SIDE, 2, 0 }
#define A_SIDE2 { AT_SOLID_TILE | AT_SOLID_SIDE, 2, 0 }
#define A_NONE { 0, 0, 0 }

/* Style2xX TileObjectData.cs 2658-2672 + 378 (2823): PlaceLeft base, the
 * PlaceRight alternate with Style 1 (addAlternate sets Style). */
static const tod_t k_tod_378[2] = {
    { 2, 3, 1, 2, 16, 2, { 16, 16, 16 }, 1, 2, 2, 1, 0, DIR_PLACE_LEFT,
      A_2XX_BOTTOM, A_NONE, A_NONE, A_NONE, 0, NULL, 0,
      LP_ALLOWED, LP_NOT_ALLOWED, HOOK_TRAINING_DUMMY, 0, 0, 0, NULL, 0 },
    { 2, 3, 1, 2, 16, 2, { 16, 16, 16 }, 1, 2, 2, 1, 1, DIR_PLACE_RIGHT,
      A_2XX_BOTTOM, A_NONE, A_NONE, A_NONE, 0, NULL, 0,
      LP_ALLOWED, LP_NOT_ALLOWED, HOOK_TRAINING_DUMMY, 0, 0, 0, NULL, 0 },
};

/* Style1x1 TileObjectData.cs 4116-4128 + 423 (4164-4168): no anchor. */
static const tod_t k_tod_423 = {
    1, 1, 0, 0, 16, 2, { 16, 0, 0 }, 0, 1, 0, 1, 0, DIR_NONE,
    A_NONE, A_NONE, A_NONE, A_NONE, 0, NULL, 0,
    LP_ALLOWED, LP_NOT_ALLOWED, HOOK_LOGIC_SENSOR, 1, 0, 0, NULL, 0
};

/* Style2xX + 470 mannequin (TileObjectData.cs 2886-2903). */
static const int32_t k_inv_470[5] = { 127, 138, 664, 665, 484 };
static const tod_t k_tod_470[2] = {
    { 2, 3, 0, 2, 16, 2, { 16, 16, 16 }, 1, 1, 0, 1, 0, DIR_PLACE_LEFT,
      A_2XX_BOTTOM, A_NONE, A_NONE, A_NONE, 0, k_inv_470, 5,
      LP_ALLOWED, LP_NOT_ALLOWED, HOOK_DISPLAY_DOLL, 0, 0, 0, NULL, 0 },
    { 2, 3, 0, 2, 16, 2, { 16, 16, 16 }, 1, 1, 0, 1, 1, DIR_PLACE_RIGHT,
      A_2XX_BOTTOM, A_NONE, A_NONE, A_NONE, 0, k_inv_470, 5,
      LP_ALLOWED, LP_NOT_ALLOWED, HOOK_DISPLAY_DOLL, 0, 0, 0, NULL, 0 },
};

/* Style2x2 (TileObjectData.cs 3900-3915) + 395 item frame (3911-3937):
 * floor, ceiling, left, right and wall alternates (Style 1-4). */
static const tod_t k_tod_395[5] = {
    { 2, 2, 0, 1, 16, 2, { 16, 16, 0 }, 1, 1, 0, 1, 0, DIR_NONE,
      A_2X2_BOTTOM, A_NONE, A_NONE, A_NONE, 0, NULL, 0,
      LP_ALLOWED, LP_NOT_ALLOWED, HOOK_ITEM_FRAME, 1, 0, 0, NULL, 0 },
    { 2, 2, 0, 0, 16, 2, { 16, 16, 0 }, 1, 1, 0, 1, 1, DIR_NONE,
      A_NONE, A_SIDE2, A_NONE, A_NONE, 0, NULL, 0,
      LP_ALLOWED, LP_NOT_ALLOWED, HOOK_ITEM_FRAME, 1, 0, 0, NULL, 0 },
    { 2, 2, 0, 0, 16, 2, { 16, 16, 0 }, 1, 1, 0, 1, 2, DIR_NONE,
      A_NONE, A_NONE, A_SIDE2, A_NONE, 0, NULL, 0,
      LP_ALLOWED, LP_NOT_ALLOWED, HOOK_ITEM_FRAME, 1, 0, 0, NULL, 0 },
    { 2, 2, 1, 0, 16, 2, { 16, 16, 0 }, 1, 1, 0, 1, 3, DIR_NONE,
      A_NONE, A_NONE, A_NONE, A_SIDE2, 0, NULL, 0,
      LP_ALLOWED, LP_NOT_ALLOWED, HOOK_ITEM_FRAME, 1, 0, 0, NULL, 0 },
    { 2, 2, 0, 0, 16, 2, { 16, 16, 0 }, 1, 1, 0, 1, 4, DIR_NONE,
      A_NONE, A_NONE, A_NONE, A_NONE, 1, NULL, 0,
      LP_ALLOWED, LP_NOT_ALLOWED, HOOK_ITEM_FRAME, 1, 0, 0, NULL, 0 },
};

#define A_SSS(n) { AT_SOLID_TILE | AT_SOLID_WITH_TOP | AT_SOLID_SIDE, n, 0 }

/* Door 10, TileObjectData.cs 2021-2051: 1x3, anchors top and bottom, two
 * Origin alternates (Style 0). */
static const tod_t k_tod_10[3] = {
    { 1, 3, 0, 0, 16, 2, { 16, 16, 16 }, 0, 1, 36, 3, 0, DIR_NONE,
      { AT_SOLID_TILE, 1, 0 }, { AT_SOLID_TILE, 1, 0 }, A_NONE, A_NONE, 0, NULL, 0,
      LP_ALLOWED, LP_NOT_ALLOWED, HOOK_NONE, 0, 0, 0, NULL, 0 },
    { 1, 3, 0, 1, 16, 2, { 16, 16, 16 }, 0, 1, 36, 3, 0, DIR_NONE,
      { AT_SOLID_TILE, 1, 0 }, { AT_SOLID_TILE, 1, 0 }, A_NONE, A_NONE, 0, NULL, 0,
      LP_ALLOWED, LP_NOT_ALLOWED, HOOK_NONE, 0, 0, 0, NULL, 0 },
    { 1, 3, 0, 2, 16, 2, { 16, 16, 16 }, 0, 1, 36, 3, 0, DIR_NONE,
      { AT_SOLID_TILE, 1, 0 }, { AT_SOLID_TILE, 1, 0 }, A_NONE, A_NONE, 0, NULL, 0,
      LP_ALLOWED, LP_NOT_ALLOWED, HOOK_NONE, 0, 0, 0, NULL, 0 },
};

/* Chair 15: Style1x2 (TileObjectData.cs 4036-4047) + 4048-4066, PlaceLeft
 * base and the PlaceRight alternate (Style 1). */
static const tod_t k_tod_15[2] = {
    { 1, 2, 0, 1, 16, 2, { 16, 18, 0 }, 1, 2, 2, 1, 0, DIR_PLACE_LEFT,
      A_SSS(1), A_NONE, A_NONE, A_NONE, 0, NULL, 0,
      LP_ALLOWED, LP_NOT_ALLOWED, HOOK_NONE, 0, 2, 0, NULL, 0 },
    { 1, 2, 0, 1, 16, 2, { 16, 18, 0 }, 1, 2, 2, 1, 1, DIR_PLACE_RIGHT,
      A_SSS(1), A_NONE, A_NONE, A_NONE, 0, NULL, 0,
      LP_ALLOWED, LP_NOT_ALLOWED, HOOK_NONE, 0, 2, 0, NULL, 0 },
};

/* Work bench 18: Style2x1 (TileObjectData.cs 2588-2601) + 2611-2620. */
static const tod_t k_tod_18 = {
    2, 1, 0, 0, 16, 2, { 18, 0, 0 }, 1, 1, 0, 1, 0, DIR_NONE,
    A_SSS(2), A_NONE, A_NONE, A_NONE, 0, NULL, 0,
    LP_ALLOWED, LP_NOT_ALLOWED, HOOK_NONE, 0, 0, 0, NULL, 0
};

/* Table 14 and furnace 17: Style3x2 (TileObjectData.cs 3028-3042),
 * CoordinateHeights {16, 18}. */
static const tod_t k_tod_3x2 = {
    3, 2, 1, 1, 16, 2, { 16, 18, 0 }, 1, 1, 0, 1, 0, DIR_NONE,
    A_SSS(3), A_NONE, A_NONE, A_NONE, 0, NULL, 0,
    LP_ALLOWED, LP_NOT_ALLOWED, HOOK_NONE, 0, 0, 0, NULL, 0
};

/* Candle 33: StyleOnTable1x1 (TileObjectData.cs 2141-2153), heights {20}. */
static const tod_t k_tod_33 = {
    1, 1, 0, 0, 16, 2, { 20, 0, 0 }, 0, 1, 0, 1, 0, DIR_NONE,
    { AT_TABLE, 1, 0 }, A_NONE, A_NONE, A_NONE, 0, NULL, 0,
    LP_ALLOWED, LP_NOT_ALLOWED, HOOK_NONE, 0, 0, 0, NULL, 0
};

/* Chest 21: Style2x2 (TileObjectData.cs 3376-3388) + 3389-3410, Origin (0,1),
 * heights {16, 18}, FindEmptyChest / AfterPlacement_Hook. */
static const int32_t k_inv_21[5] = { 127, 138, 664, 665, 484 };
static const tod_t k_tod_21 = {
    2, 2, 0, 1, 16, 2, { 16, 18, 0 }, 1, 1, 0, 1, 0, DIR_NONE,
    A_SSS(2), A_NONE, A_NONE, A_NONE, 0, k_inv_21, 5,
    LP_ALLOWED, LP_NOT_ALLOWED, HOOK_CHEST, 0, 0, 0, NULL, 0
};

/* Hand-ported until the tile_object_data dump (strip 0101) lands.
 * Present 36: Style1x1 (TileObjectData.cs 4116-4128) + StyleHorizontal,
 * RandomStyleRange 7 (4231-4235). */
static const tod_t k_tod_36 = {
    1, 1, 0, 0, 16, 2, { 16, 0, 0 }, 1, 1, 0, 1, 0, DIR_NONE,
    A_SSS(1), A_NONE, A_NONE, A_NONE, 0, NULL, 0,
    LP_ALLOWED, LP_NOT_ALLOWED, HOOK_NONE, 0, 0, 7, NULL, 0
};

/* Explosives 141: Style1x1 + RandomStyleRange 2 (4213-4216). */
static const tod_t k_tod_141 = {
    1, 1, 0, 0, 16, 2, { 16, 0, 0 }, 0, 1, 0, 1, 0, DIR_NONE,
    A_SSS(1), A_NONE, A_NONE, A_NONE, 0, NULL, 0,
    LP_ALLOWED, LP_NOT_ALLOWED, HOOK_NONE, 0, 0, 2, NULL, 0
};

/* Jack 'O Lantern 35: Style2x2 (3376-3388), Origin (0,1),
 * RandomStyleRange 9 (3514-3517). */
static const tod_t k_tod_35 = {
    2, 2, 0, 1, 16, 2, { 16, 16, 0 }, 0, 1, 0, 1, 0, DIR_NONE,
    A_2X2_BOTTOM, A_NONE, A_NONE, A_NONE, 0, NULL, 0,
    LP_ALLOWED, LP_NOT_ALLOWED, HOOK_NONE, 0, 0, 9, NULL, 0
};

/* Snowball Launcher 212: Style3x3 (3945-3958), PlaceLeft, StyleHorizontal,
 * alternate 1 PlaceRight (3961-3967). */
static const tod_t k_tod_212[2] = {
    { 3, 3, 1, 2, 16, 2, { 16, 16, 16 }, 1, 1, 0, 1, 0, DIR_PLACE_LEFT,
      A_SSS(3), A_NONE, A_NONE, A_NONE, 0, NULL, 0,
      LP_ALLOWED, LP_NOT_ALLOWED, HOOK_NONE, 0, 0, 0, NULL, 0 },
    { 3, 3, 1, 2, 16, 2, { 16, 16, 16 }, 1, 1, 0, 1, 1, DIR_PLACE_RIGHT,
      A_SSS(3), A_NONE, A_NONE, A_NONE, 0, NULL, 0,
      LP_ALLOWED, LP_NOT_ALLOWED, HOOK_NONE, 0, 0, 0, NULL, 0 },
};

/* Logic gate lamp 419: Style1x1, StyleHorizontal, bottom anchor
 * AlternateTile on 420 / 419 (4146-4163). */
static const int32_t k_alt_419[2] = { 420, 419 };
static const tod_t k_tod_419 = {
    1, 1, 0, 0, 16, 2, { 16, 0, 0 }, 1, 1, 0, 1, 0, DIR_NONE,
    { AT_ALTERNATE_TILE, 1, 0 }, A_NONE, A_NONE, A_NONE, 0, NULL, 0,
    LP_ALLOWED, LP_NOT_ALLOWED, HOOK_NONE, 0, 0, 0, k_alt_419, 2
};

/* Tile types TileObjectData registers (TileObjectData.cs addTile calls,
 * including the 435-439 loop at 1923-1940). */
static const int16_t k_tod_types[] = {
    4, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 26, 27, 29, 33, 34, 35, 36, 42,
    49, 50, 55, 77, 78, 79, 81, 82, 83, 84, 85, 86, 87, 88, 89, 90, 91, 92, 93, 94, 95,
    96, 97, 98, 99, 100, 101, 102, 103, 104, 105, 106, 114, 125, 126, 128, 132, 133,
    134, 135, 136, 138, 139, 141, 142, 143, 144, 171, 172, 173, 174, 186, 187, 207, 209,
    210, 212, 215, 216, 217, 218, 219, 220, 227, 228, 231, 235, 237, 239, 240, 241, 242,
    243, 244, 245, 246, 247, 254, 269, 270, 271, 275, 276, 277, 278, 279, 280, 281, 282,
    283, 285, 286, 287, 288, 289, 290, 291, 292, 293, 294, 295, 296, 297, 298, 299, 300,
    301, 302, 303, 304, 305, 306, 307, 308, 309, 310, 316, 317, 318, 319, 320, 324, 334,
    335, 337, 338, 339, 349, 354, 355, 356, 358, 359, 360, 361, 362, 363, 364, 372, 376,
    377, 378, 386, 387, 388, 389, 390, 391, 392, 393, 394, 395, 405, 406, 410, 411, 412,
    413, 414, 419, 420, 423, 424, 425, 427, 428, 429, 435, 436, 437, 438, 439, 440, 441,
    442, 443, 444, 445, 452, 453, 454, 455, 456, 457, 462, 463, 464, 465, 466, 467, 468,
    469, 470, 471, 475, 476, 480, 484, 485, 486, 487, 488, 489, 490, 491, 493, 494, 497,
    499, 505, 506, 509, 510, 511, 520, 521, 522, 523, 524, 525, 526, 527, 531, 532, 533,
    538, 542, 543, 544, 545, 547, 548, 550, 551, 552, 553, 554, 555, 556, 558, 559, 560,
    564, 565, 567, 568, 569, 570, 572, 573, 579, 580, 581, 582, 590, 591, 592, 593, 594,
    595, 597, 598, 599, 600, 601, 602, 603, 604, 605, 606, 607, 608, 609, 610, 611, 612,
    613, 614, 615, 617, 619, 620, 621, 622, 623, 624, 629, 630, 631, 632, 639, 640, 642,
    643, 644, 645, 646, 647, 648, 649, 650, 651, 652, 653, 654, 656, 657, 658, 660, 663,
    664, 665,
};

int tr_tile_object_has_data(int32_t type)
{
    size_t lo = 0;
    size_t hi = sizeof(k_tod_types) / sizeof(k_tod_types[0]);

    while (lo < hi) {
        size_t mid = (lo + hi) / 2;
        if (k_tod_types[mid] == type)
            return 1;
        if (k_tod_types[mid] < type)
            lo = mid + 1;
        else
            hi = mid;
    }
    return 0;
}

int tr_tile_object_supported(int32_t type)
{
    return type == 378 || type == 423 || type == 470 || type == 395 || type == 10
        || type == 15 || type == 18 || type == 14 || type == 17 || type == 33 || type == 21
        || type == 36 || type == 141 || type == 35 || type == 212 || type == 419;
}

/* Styles whose SubTile data differs (liquid placement, size); not ported. */
static int tod_subtile_unported(int32_t type, int32_t style)
{
    switch (type) {
    case 10: return style == 19 || style == 48;
    case 15: return style == 16 || style == 47;
    case 18: return style == 14 || style == 43;
    case 14: return style == 13 || style == 25;
    case 33: return style == 25 || style == 41 || style == 39;
    default: return 0;
    }
}

static int32_t tod_alternates(int32_t type)
{
    switch (type) {
    case 378: return 1;
    case 470: return 1;
    case 395: return 4;
    case 10: return 2;
    case 15: return 1;
    case 212: return 1;
    default: return 0;
    }
}

static const tod_t *tod_get(int32_t type, int32_t style, int32_t alternate)
{
    /* TileObjectData.GetTileData TileObjectData.cs 4971: no SubTiles here;
     * alternate is 1-based. */
    int32_t a = alternate - 1;
    (void)style;
    switch (type) {
    case 378: return (a == 0) ? &k_tod_378[1] : &k_tod_378[0];
    case 470: return (a == 0) ? &k_tod_470[1] : &k_tod_470[0];
    case 395: return (a >= 0 && a < 4) ? &k_tod_395[a + 1] : &k_tod_395[0];
    case 423: return &k_tod_423;
    case 10: return (a >= 0 && a < 2) ? &k_tod_10[a + 1] : &k_tod_10[0];
    case 15: return (a == 0) ? &k_tod_15[1] : &k_tod_15[0];
    case 18: return &k_tod_18;
    case 14: case 17: return &k_tod_3x2;
    case 33: return &k_tod_33;
    case 21: return &k_tod_21;
    case 36: return &k_tod_36;
    case 141: return &k_tod_141;
    case 35: return &k_tod_35;
    case 212: return (a == 0) ? &k_tod_212[1] : &k_tod_212[0];
    case 419: return &k_tod_419;
    default: return NULL;
    }
}

static int t_in(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    const tr_world_t *w = &sim->ck->world;
    return x >= 0 && y >= 0 && x < w->width && y < w->height;
}

static size_t t_id(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    return tr_tile_id(&sim->ck->world, x, y);
}

static int t_active(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    return t_in(sim, x, y)
        && (sim->ck->world.state[t_id(sim, x, y)].bits & TR_STATE_ACTIVE) != 0;
}

static int t_nactive(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    uint32_t b;
    if (!t_in(sim, x, y))
        return 0;
    b = sim->ck->world.state[t_id(sim, x, y)].bits;
    return (b & TR_STATE_ACTIVE) && !(b & TR_STATE_ACTUATED);
}

static int32_t t_type(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    return t_in(sim, x, y) ? (int32_t)sim->ck->world.tile_type[t_id(sim, x, y)] : 0;
}

static int32_t t_block_type(const tr_tick_sim_t *sim, int32_t x, int32_t y)
{
    /* Tile.blockType: 1 half brick, slope + 1, else 0. */
    uint32_t b;
    int32_t slope;
    if (!t_in(sim, x, y))
        return 0;
    b = sim->ck->world.state[t_id(sim, x, y)].bits;
    if (b & TR_STATE_HALF_BLOCK)
        return 1;
    slope = (int32_t)((b & TR_STATE_SLOPE_MASK) >> TR_STATE_SLOPE_SHIFT);
    return slope > 0 ? slope + 1 : 0;
}

static int m_flag(const uint8_t *tab, int32_t type)
{
    return type >= 0 && type < 699 && tab[type];
}

static int liquid_place(const tr_tick_sim_t *sim, const tod_t *d, int32_t x, int32_t y)
{
    /* TileObjectData.LiquidPlace TileObjectData.cs 1658 (checkStay false). */
    uint8_t amount = 0;
    uint8_t ltype = 0;
    if (t_in(sim, x, y) && sim->ck->world.liquid) {
        amount = sim->ck->world.liquid[t_id(sim, x, y)].amount;
        ltype = (uint8_t)(sim->ck->world.liquid[t_id(sim, x, y)].flags & TR_LIQUID_TYPE_MASK);
    }
    if (amount > 0) {
        if (ltype == 1) {
            if (d->lava_placement == LP_NOT_ALLOWED)
                return 0;
            if (d->lava_placement == LP_ONLY_IN_FULL && amount != 255)
                return 0;
        } else {
            if (d->water_placement == LP_NOT_ALLOWED)
                return 0;
            if (d->water_placement == LP_ONLY_IN_FULL && amount != 255)
                return 0;
        }
    } else {
        if (ltype == 1) {
            if (d->lava_placement == LP_ONLY_IN_FULL || d->lava_placement == LP_ONLY_IN_LIQUID)
                return 0;
        } else if (d->water_placement == LP_ONLY_IN_FULL
                   || d->water_placement == LP_ONLY_IN_LIQUID) {
            return 0;
        }
    }
    return 1;
}

typedef struct {
    int32_t x;
    int32_t y;
    int32_t type;
    int32_t style;
    int32_t alternate;
    int32_t random;
} tile_object_t;

/* TileObjectPreviewData (DataStructures/TileObjectPreviewData.cs). The
 * objectPreview scalars are bound in sim->world; _data lives here and is
 * mirrored to the checkpoint's int[,]. */
enum { PV_CAP = 64 };

typedef struct {
    int active;
    int32_t type;
    int32_t style;
    int32_t alternate;
    int32_t random;
    int32_t size_x, size_y;
    int32_t coord_x, coord_y;
    int32_t start_x, start_y;
    float percent_valid;
    int has_data;
    int32_t dsx, dsy;
    int32_t data[PV_CAP];
} preview_t;

static preview_t s_placement_cache;
/* TileObjectPreviewData.randomCache (TileObject.cs 600-667): a static the
 * checkpoint does not carry. A tape run starts in a fresh process, so it
 * starts null; reset with the preview load. */
static struct {
    int has;
    int32_t type;
    int32_t coord_x, coord_y;
    int32_t start_x, start_y;
    int32_t random;
} s_random_cache;
static preview_t s_preview;
static int s_preview_loaded;
static const tr_tick_sim_t *s_preview_owner;

static void pv_reset(preview_t *v)
{
    /* TileObjectPreviewData.Reset. */
    v->active = 0;
    v->size_x = v->size_y = 0;
    v->coord_x = v->coord_y = 0;
    v->start_x = v->start_y = 0;
    v->percent_valid = 0.0f;
    v->type = 0;
    v->style = 0;
    v->alternate = -1;
    v->random = -1;
    if (v->has_data)
        memset(v->data, 0, sizeof(v->data));
}

static int pv_set_size(tr_tick_sim_t *sim, preview_t *v, int32_t x, int32_t y)
{
    /* Size setter: grows _data to the max of both, keeping [i, j]. */
    if (x > v->dsx || y > v->dsy) {
        int32_t nx = x > v->dsx ? x : v->dsx;
        int32_t ny = y > v->dsy ? y : v->dsy;
        int32_t tmp[PV_CAP];
        int32_t i;
        int32_t j;
        if (nx * ny > PV_CAP)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED object preview %dx%d", (int)nx, (int)ny);
        memset(tmp, 0, sizeof(tmp));
        if (v->has_data)
            for (i = 0; i < v->dsx; i++)
                for (j = 0; j < v->dsy; j++)
                    tmp[i * ny + j] = v->data[i * v->dsy + j];
        memcpy(v->data, tmp, sizeof(tmp));
        v->dsx = nx;
        v->dsy = ny;
        v->has_data = 1;
    }
    v->size_x = x;
    v->size_y = y;
    return TR_TICK_OK;
}

static void pv_set(preview_t *v, int32_t x, int32_t y, int32_t val)
{
    if (x >= 0 && y >= 0 && x < v->size_x && y < v->size_y)
        v->data[x * v->dsy + y] = val;
}

static void pv_copy(preview_t *dst, const preview_t *src)
{
    /* TileObjectPreviewData.CopyFrom. */
    int32_t i;
    int32_t j;
    dst->type = src->type;
    dst->style = src->style;
    dst->alternate = src->alternate;
    dst->random = src->random;
    dst->active = src->active;
    dst->size_x = src->size_x;
    dst->size_y = src->size_y;
    dst->coord_x = src->coord_x;
    dst->coord_y = src->coord_y;
    dst->start_x = src->start_x;
    dst->start_y = src->start_y;
    dst->percent_valid = src->percent_valid;
    if (!dst->has_data) {
        dst->dsx = src->dsx;
        dst->dsy = src->dsy;
        dst->has_data = 1;
    }
    memset(dst->data, 0, sizeof(dst->data));
    if (dst->dsx < src->dsx || dst->dsy < src->dsy) {
        dst->dsx = src->dsx > dst->dsx ? src->dsx : dst->dsx;
        dst->dsy = src->dsy > dst->dsy ? src->dsy : dst->dsy;
    }
    for (i = 0; i < src->dsx; i++)
        for (j = 0; j < src->dsy; j++)
            dst->data[i * dst->dsy + j] = src->data[i * src->dsy + j];
}

static int platform_proper_top(int16_t frame_x)
{
    /* WorldGen.PlatformProperTopFrame WorldGen.cs 59899. */
    int num = (int)frame_x / 18;

    if ((num < 0 || num > 7) && (num < 12 || num > 16)) {
        if (num >= 25)
            return num <= 26;
        return 0;
    }
    return 1;
}

static int valid_tile_anchor(const tod_t *d, int32_t t)
{
    /* TileObjectData.isValidTileAnchor TileObjectData.cs 1708 (no valid list). */
    int32_t i;
    for (i = 0; i < d->n_invalid; i++)
        if (t == d->invalid_tiles[i])
            return 0;
    return 1;
}

static int anchor_solid_tile(const tr_tick_sim_t *sim, const tod_t *d, int32_t x, int32_t y,
                             int32_t t)
{
    (void)d;
    return m_flag(sim->world.tile_solid, t) && !m_flag(sim->world.tile_solid_top, t)
        && !m_flag(sim->world.tile_no_attach, t) && t_block_type(sim, x, y) == 0;
}

/* side: 0 bottom, 1 top, 2 right, 3 left. TileObject.cs 316-534. Returns
 * 1 valid, 0 invalid, -1 unported anchor type. */
static int anchor_ok(const tr_tick_sim_t *sim, const tod_t *d, int side, int32_t atype,
                     int32_t x, int32_t y)
{
    int32_t t;
    int ok = 0;
    if (atype & (AT_TREE | 0x80 | 0x100 | 0x200 | 0x400))
        return -1;
    if (!t_nactive(sim, x, y))
        return (atype & AT_EMPTY_TILE) ? 1 : 0;
    t = t_type(sim, x, y);
    if ((atype & AT_SOLID_TILE) && anchor_solid_tile(sim, d, x, y, t))
        ok = valid_tile_anchor(d, t);
    if (side == 0) {
        if (!ok && ((atype & AT_SOLID_WITH_TOP) || (atype & AT_TABLE))) {
            if (tr_tile_sets_platforms(t)) {
                if (!(sim->ck->world.state[t_id(sim, x, y)].bits & TR_STATE_HALF_BLOCK)
                    && platform_proper_top(sim->ck->world.state[t_id(sim, x, y)].frame_x))
                    ok = 1;
            } else if (m_flag(sim->world.tile_solid, t) && m_flag(sim->world.tile_solid_top, t)) {
                ok = 1;
            }
        }
        if (!ok && (atype & AT_TABLE) && !tr_tile_sets_platforms(t)
            && m_flag(sim->world.tile_table, t) && t_block_type(sim, x, y) == 0)
            ok = 1;
    }
    if (!ok && (atype & AT_SOLID_SIDE) && m_flag(sim->world.tile_solid, t)
        && !m_flag(sim->world.tile_solid_top, t)) {
        int32_t bt = t_block_type(sim, x, y);
        int hit = 0;
        switch (side) {
        case 0: hit = (bt == 4 || bt == 5); break;
        case 1: hit = (bt == 2 || bt == 3); break;
        case 2: hit = (bt == 2 || bt == 4); break;
        default: hit = (bt == 3 || bt == 5); break;
        }
        if (hit)
            ok = valid_tile_anchor(d, t);
    }
    if (side == 1 && !ok && (atype & (0x80 | 0x100 | 0x400 | 0x200)))
        return -1;
    if (!ok && (atype & AT_ALTERNATE_TILE)) {
        /* isValidAlternateAnchor TileObjectData.cs 1760-1775; TileObject.cs
         * 350 / 401 / 469 / 537. */
        int32_t i;
        for (i = 0; i < d->n_alt; i++)
            if (t == d->alt_tiles[i])
                ok = 1;
    }
    return ok;
}

static int can_place(tr_tick_sim_t *sim, int32_t x, int32_t y, int32_t type, int32_t style,
                     int32_t dir, int only_check, tile_object_t *out, int *ok)
{
    /* TileObject.CanPlace TileObject.cs 145 (checkStay false). */
    const tod_t *base = tod_get(type, style, 0);
    int32_t num35 = -1;
    const tod_t *best = NULL;
    int32_t num3 = tod_alternates(type);
    float num4 = -1.0f;
    float num5 = -1.0f;
    int32_t num6 = 0;
    int32_t num7 = -1;
    preview_t *op = &s_preview;
    int rc;

    *ok = 0;
    memset(out, 0, sizeof(*out));
    if (tod_subtile_unported(type, style))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED TileObjectData SubTile type %d style %d",
                                (int)type, (int)style);
    if (!base)
        return TR_TICK_OK;
    {
        int32_t num = x - base->origin_x;
        int32_t num2 = y - base->origin_y;
        if (num < 0 || num + base->width >= sim->world.max_tiles_x || num2 < 0
            || num2 + base->height >= sim->world.max_tiles_y)
            return TR_TICK_OK;
    }
    /* placementCache ??= new; Reset() TileObject.cs 158-160. */
    pv_reset(&s_placement_cache);
    while (num7 < num3) {
        const tod_t *d;
        int32_t num8;
        int32_t num9;
        int32_t rx = 0;
        int32_t ry = 0;
        int32_t rw;
        int32_t rh;
        int32_t num10 = 0;
        int32_t num11 = 0;
        int32_t i;
        int32_t j;
        int side;
        float num22 = 0.0f;
        float num23;
        float num24 = 0.0f;
        float num25 = 0.0f;
        float num33;
        float num34;

        num7++;
        d = tod_get(type, style, num7);
        if (d->direction != DIR_NONE
            && ((d->direction == DIR_PLACE_LEFT && dir == 1)
                || (d->direction == DIR_PLACE_RIGHT && dir == -1)))
            continue;
        num8 = x - d->origin_x;
        num9 = y - d->origin_y;
        if (num8 < 5 || num8 + d->width > sim->world.max_tiles_x - 5 || num9 < 5
            || num9 + d->height > sim->world.max_tiles_y - 5)
            return TR_TICK_OK;
        /* Preview rectangle TileObject.cs 180-251. */
        rw = d->width;
        rh = d->height;
        if (d->top.count != 0) {
            int32_t cs = d->top.start;
            int32_t e1;
            int32_t e2;
            if (ry == 0) { ry = -1; rh++; num11++; }
            if (cs < rx) { rw += rx - cs; num10 += rx - cs; rx = cs; }
            e1 = cs + d->top.count - 1;
            e2 = rx + rw - 1;
            if (e1 > e2) rw += e1 - e2;
        }
        if (d->bottom.count != 0) {
            int32_t cs = d->bottom.start;
            int32_t e1;
            int32_t e2;
            if (ry + rh == d->height) rh++;
            if (cs < rx) { rw += rx - cs; num10 += rx - cs; rx = cs; }
            e1 = cs + d->bottom.count - 1;
            e2 = rx + rw - 1;
            if (e1 > e2) rw += e1 - e2;
        }
        if (d->left.count != 0) {
            int32_t cs = d->left.start;
            int32_t e1;
            int32_t e2;
            if (rx == 0) { rx = -1; rw++; num10++; }
            if (cs < ry) { rh += ry - cs; num11 += ry - cs; ry = cs; }
            e1 = cs + d->left.count - 1;
            e2 = ry + rh - 1;
            if (e1 > e2) rh += e1 - e2;
        }
        if (d->right.count != 0) {
            int32_t cs = d->right.start;
            int32_t e1;
            int32_t e2;
            if (rx + rw == d->width) rw++;
            if (cs < ry) { rh += ry - cs; num11 += ry - cs; ry = cs; }
            e1 = cs + d->right.count - 1;
            e2 = ry + rh - 1;
            if (e1 > e2) rh += e1 - e2;
        }
        if (only_check) {
            pv_reset(op);
            op->active = 1;
            op->type = type;
            op->style = style;
            op->alternate = num7;
            rc = pv_set_size(sim, op, rw, rh);
            if (rc != TR_TICK_OK)
                return rc;
            op->start_x = num10;
            op->start_y = num11;
            op->coord_x = num8 - num10;
            op->coord_y = num9 - num11;
        }
        num23 = (float)(d->width * d->height);
        for (i = 0; i < d->width; i++) {
            for (j = 0; j < d->height; j++) {
                int32_t tx = num8 + i;
                int32_t ty = num9 + j;
                int flag2 = !liquid_place(sim, d, tx, ty);
                int flag3 = 0;
                int flag4 = 0;
                if (d->anchor_wall) {
                    num25 += 1.0f;
                    /* isValidWallAnchor TileObjectData.cs 1739 (no list). */
                    if (!t_in(sim, tx, ty) || sim->ck->world.wall_type[t_id(sim, tx, ty)] == 0)
                        flag3 = 1;
                    else
                        num24 += 1.0f;
                }
                if (t_active(sim, tx, ty)) {
                    int32_t tt = t_type(sim, tx, ty);
                    if ((!m_flag(sim->world.tile_cut, tt) || tt == 484 || tt == 654)
                        && !tr_tile_sets_breakable_when_placing(tt))
                        flag4 = 1;
                }
                if (flag4 || flag2 || flag3) {
                    if (only_check)
                        pv_set(op, i + num10, j + num11, 2);
                    continue;
                }
                if (only_check)
                    pv_set(op, i + num10, j + num11, 1);
                num22 += 1.0f;
            }
        }
        /* Anchors in C# order: bottom, top, right, left. */
        for (side = 0; side < 4; side++) {
            const tod_anchor_t *an = side == 0 ? &d->bottom : side == 1 ? &d->top
                : side == 2 ? &d->right : &d->left;
            int32_t k;
            if (an->count == 0)
                continue;
            num25 += (float)an->count;
            for (k = 0; k < an->count; k++) {
                int32_t c = an->start + k;
                int32_t ax;
                int32_t ay;
                int32_t px;
                int32_t py;
                int good;
                switch (side) {
                case 0: ax = num8 + c; ay = num9 + d->height; px = c; py = d->height; break;
                case 1: ax = num8 + c; ay = num9 - 1; px = c; py = -1; break;
                case 2: ax = num8 + d->width; ay = num9 + c; px = d->width; py = c; break;
                default: ax = num8 - 1; ay = num9 + c; px = -1; py = c; break;
                }
                good = anchor_ok(sim, d, side, an->type, ax, ay);
                if (good < 0)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                            "UNIMPLEMENTED TileObject anchor type %d TileObject.cs:316",
                                            (int)an->type);
                if (only_check)
                    pv_set(op, px + num10, py + num11, good ? 1 : 2);
                if (good)
                    num24 += 1.0f;
            }
        }
        if (d->hook == HOOK_CHEST) {
            /* HookCheckIfCanPlace Chest.FindEmptyChest TileObject.cs 558-569
             * (called with the cursor coordinates). */
            int32_t empty;
            rc = tr_world_find_empty_chest(sim, x, y, &empty);
            if (rc != TR_TICK_OK)
                return rc;
            if (empty == -1) {
                num24 = 0.0f;
                num22 = 0.0f;
                if (only_check) {
                    int32_t ii;
                    int32_t jj;
                    for (ii = 0; ii < op->size_x; ii++)
                        for (jj = 0; jj < op->size_y; jj++)
                            if (op->data[ii * op->dsy + jj] != 0)
                                op->data[ii * op->dsy + jj] = 2;
                }
            }
        }
        num33 = num24 / num25;
        if (num25 == 0.0f)
            num33 = 1.0f;
        num34 = num22 / num23;
        if (num34 == 1.0f && num25 == 0.0f) {
            num33 = 1.0f;
            num34 = 1.0f;
        }
        if (num33 == 1.0f && num34 == 1.0f) {
            num4 = 1.0f;
            num5 = 1.0f;
            num6 = num7;
            best = d;
            break;
        }
        if (num33 > num4 || (num33 == num4 && num34 > num5)) {
            pv_copy(&s_placement_cache, op);
            num4 = num33;
            num5 = num34;
            best = d;
            num6 = num7;
        }
    }
    if (base && base->random_style_range > 0) {
        /* TileObject.cs 599-631 (forcedRandom is null on this path). */
        int flag9 = 1;
        int32_t num40;
        if (s_random_cache.has && s_random_cache.type == type) {
            if (!best)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                        "TileObject randomCache with no tileObjectData TileObject.cs 609");
            flag9 = (s_random_cache.coord_x + s_random_cache.start_x != x - best->origin_x
                     || s_random_cache.coord_y + s_random_cache.start_y != y - best->origin_y);
        }
        num40 = tr_rng_next_max(&sim->main_rand, base->random_style_range, 625u);
        num35 = !flag9 ? s_random_cache.random : num40;
    }
    if (only_check) {
        /* TileObject.cs 657-666. */
        if (num4 != 1.0f || num5 != 1.0f) {
            pv_copy(op, &s_placement_cache);
            num7 = num6;
        }
        op->random = num35;
        if (base && base->random_style_range > 0) {
            s_random_cache.has = 1;
            s_random_cache.type = op->type;
            s_random_cache.coord_x = op->coord_x;
            s_random_cache.coord_y = op->coord_y;
            s_random_cache.start_x = op->start_x;
            s_random_cache.start_y = op->start_y;
            s_random_cache.random = op->random;
        }
    }
    if (!best)
        return TR_TICK_OK;
    out->x = x - best->origin_x;
    out->y = y - best->origin_y;
    out->type = type;
    out->style = style;
    out->alternate = num7;
    out->random = num35;
    *ok = (num4 == 1.0f && num5 == 1.0f);
    return TR_TICK_OK;
}

static int place_object(tr_tick_sim_t *sim, const tile_object_t *o, int *placed)
{
    /* TileObject.Place TileObject.cs 24-144. No HookPlaceOverride, no
     * FlattenAnchors for the ported types. */
    const tod_t *d = tod_get(o->type, o->style, o->alternate);
    int32_t num2;
    int32_t num3;
    int32_t num4;
    int32_t num5 = 0;
    int32_t i;
    int32_t j;
    int rc;

    *placed = 0;
    if (!d)
        return TR_TICK_OK;
    num4 = o->style * d->style_multiplier + d->style + (o->random >= 0 ? o->random : 0);
    if (d->style_wrap_limit > 0) {
        num5 = num4 / d->style_wrap_limit * d->style_line_skip;
        num4 %= d->style_wrap_limit;
    }
    {
        int32_t full_w = (d->coord_width + d->coord_padding) * d->width;
        int32_t full_h = 0;
        for (j = 0; j < d->height; j++)
            full_h += d->coord_heights[j] + d->coord_padding;
        full_h += d->padfix_y;
        if (d->style_horizontal) {
            num2 = full_w * num4;
            num3 = full_h * num5;
        } else {
            num2 = full_w * num5;
            num3 = full_h * num4;
        }
    }
    for (i = 0; i < d->width; i++) {
        for (j = 0; j < d->height; j++) {
            int32_t tx = o->x + i;
            int32_t ty = o->y + j;
            int32_t tt;
            if (!t_active(sim, tx, ty))
                continue;
            tt = t_type(sim, tx, ty);
            if (tt != 484 && (m_flag(sim->world.tile_cut, tt)
                              || tr_tile_sets_breakable_when_placing(tt))) {
                rc = tr_tick_kill_tile(sim, tx, ty);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    }
    for (i = 0; i < d->width; i++) {
        int32_t num8 = num2 + i * (d->coord_width + d->coord_padding);
        int32_t num9 = num3;
        for (j = 0; j < d->height; j++) {
            int32_t tx = o->x + i;
            int32_t ty = o->y + j;
            if (t_in(sim, tx, ty) && !t_active(sim, tx, ty)) {
                size_t id = t_id(sim, tx, ty);
                sim->ck->world.state[id].bits |= TR_STATE_ACTIVE;
                sim->ck->world.state[id].frame_x = (int16_t)num8;
                sim->ck->world.state[id].frame_y = (int16_t)num9;
                sim->ck->world.tile_type[id] = (uint16_t)o->type;
                tr_tick_mark_tile_dirty(sim->ck, tx, ty);
            }
            num9 += d->coord_heights[j] + d->coord_padding;
        }
    }
    *placed = 1;
    return TR_TICK_OK;
}

/* TileEntity dictionaries ------------------------------------------------ */

enum { TE_CAP = 64 };

static const char k_te_dummy[] = "Terraria.GameContent.Tile_Entities.TETrainingDummy";
static const char k_te_logic[] = "Terraria.GameContent.Tile_Entities.TELogicSensor";
static const char k_te_logic_enum[] =
    "Terraria.GameContent.Tile_Entities.TELogicSensor+LogicCheckType, tModLoader, Version=1.4.4.9, Culture=neutral, PublicKeyToken=null";
static const char *k_te_dummy_names[4] = { "ID", "Position", "type", "npc" };
static const char *k_te_logic_names[6] = { "ID", "Position", "type", "CountedData", "On",
                                           "logicCheck" };

static tr_ck_value_t s_byid_keys[TE_CAP];
static tr_ck_value_t s_byid_vals[TE_CAP];
static tr_ck_value_t s_bypos_keys[TE_CAP];
static tr_ck_value_t s_bypos_vals[TE_CAP];
static tr_ck_value_t s_te_fields[2 * TE_CAP][6];

static tr_ck_value_t *section_field(tr_tick_sim_t *sim, const char *name)
{
    tr_ck_section_t *sec;
    int32_t i;
    if (!sim->ck)
        return NULL;
    sec = &sim->ck->bin_section[3];
    for (i = 0; i < sec->field_count; i++)
        if (sec->fields[i].name && strcmp(sec->fields[i].name, name) == 0)
            return &sec->fields[i].value;
    return NULL;
}

static int dict_take(tr_tick_sim_t *sim, tr_ck_value_t *dict, tr_ck_value_t *keys,
                     tr_ck_value_t *vals)
{
    /* Move a checkpoint dictionary (or the empty list the loader leaves) onto
     * the static pools so entries can be appended. */
    int32_t n;
    if (dict->kind == TR_CK_KIND_DICT && dict->u.dict.keys == keys)
        return TR_TICK_OK;
    n = (dict->kind == TR_CK_KIND_DICT || dict->kind == TR_CK_KIND_LIST) ? dict->n : -1;
    if (n < 0 || n > TE_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "TileEntity dictionary kind %d n %d",
                                (int)dict->kind, (int)dict->n);
    if (n > 0 && dict->kind == TR_CK_KIND_DICT) {
        memcpy(keys, dict->u.dict.keys, (size_t)n * sizeof(*keys));
        memcpy(vals, dict->u.dict.vals, (size_t)n * sizeof(*vals));
    } else if (n > 0) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "TileEntity dictionary as list n %d",
                                (int)n);
    }
    dict->kind = TR_CK_KIND_DICT;
    dict->u.dict.keys = keys;
    dict->u.dict.vals = vals;
    dict->n = n;
    return TR_TICK_OK;
}

static int te_add(tr_tick_sim_t *sim, int hook, int32_t x, int32_t y, int32_t logic_check,
                  int on, int32_t *out_id)
{
    /* TETrainingDummy.Place TETrainingDummy.cs 93 / TELogicSensor.Place
     * TELogicSensor.cs 293: AssignNewID, then ByID[ID] and ByPosition[pos]
     * (two copies in the checkpoint, as the loader keeps them). */
    tr_ck_value_t *byid = section_field(sim, "TileEntity.ByID");
    tr_ck_value_t *bypos = section_field(sim, "TileEntity.ByPosition");
    tr_ck_value_t *next = section_field(sim, "TileEntity.TileEntitiesNextID");
    int32_t id;
    int32_t c;
    int rc;

    if (!byid || !bypos || !next || next->kind != TR_CK_KIND_I32)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "TileEntity collections missing");
    rc = dict_take(sim, byid, s_byid_keys, s_byid_vals);
    if (rc == TR_TICK_OK)
        rc = dict_take(sim, bypos, s_bypos_keys, s_bypos_vals);
    if (rc != TR_TICK_OK)
        return rc;
    if (byid->n >= TE_CAP || bypos->n >= TE_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED more than %d tile entities", TE_CAP);
    id = next->u.i32;
    next->u.i32++;
    for (c = 0; c < 2; c++) {
        tr_ck_value_t *dict = c == 0 ? byid : bypos;
        tr_ck_value_t *key = &dict->u.dict.keys[dict->n];
        tr_ck_value_t *val = &dict->u.dict.vals[dict->n];
        tr_ck_value_t *f = s_te_fields[(dict->n) * 2 + c];
        memset(key, 0, sizeof(*key));
        memset(val, 0, sizeof(*val));
        memset(f, 0, sizeof(s_te_fields[0]));
        if (c == 0) {
            key->kind = TR_CK_KIND_I32;
            key->u.i32 = id;
        } else {
            key->kind = TR_CK_KIND_POINT16;
            key->u.point16.x = (int16_t)x;
            key->u.point16.y = (int16_t)y;
        }
        val->kind = TR_CK_KIND_OBJECT;
        val->u.object.fields = f;
        f[0].kind = TR_CK_KIND_I32;
        f[0].u.i32 = id;
        f[1].kind = TR_CK_KIND_POINT16;
        f[1].u.point16.x = (int16_t)x;
        f[1].u.point16.y = (int16_t)y;
        f[2].kind = TR_CK_KIND_U8;
        if (hook == HOOK_TRAINING_DUMMY) {
            val->u.object.type_name = k_te_dummy;
            val->u.object.type_len = (int32_t)(sizeof(k_te_dummy) - 1);
            val->u.object.names = k_te_dummy_names;
            val->n = 4;
            f[2].u8v = sim->world.tile_entities_te_training_dummy_my_entity_id;
            f[3].kind = TR_CK_KIND_I32;
            f[3].u.i32 = -1; /* TETrainingDummy() npc = -1 */
        } else {
            val->u.object.type_name = k_te_logic;
            val->u.object.type_len = (int32_t)(sizeof(k_te_logic) - 1);
            val->u.object.names = k_te_logic_names;
            val->n = 6;
            f[2].u8v = sim->world.tile_entities_te_logic_sensor_my_entity_id;
            f[3].kind = TR_CK_KIND_I32;
            f[3].u.i32 = 0;
            f[4].kind = TR_CK_KIND_BOOL;
            f[4].b = on ? 1 : 0;
            f[5].kind = TR_CK_KIND_ENUM;
            f[5].u.enumv.type_name = k_te_logic_enum;
            f[5].u.enumv.type_len = (int32_t)(sizeof(k_te_logic_enum) - 1);
            f[5].u.enumv.raw = logic_check;
        }
        dict->n++;
    }
    tr_tick_collections_touch(sim->ck, "TileEntity.ByID");
    tr_tick_collections_touch(sim->ck, "TileEntity.ByPosition");
    tr_tick_collections_touch(sim->ck, "TileEntity.TileEntitiesNextID");
    *out_id = id;
    return TR_TICK_OK;
}

static int logic_figure_check_type(tr_tick_sim_t *sim, int32_t x, int32_t y, int32_t *check,
                                   int *on)
{
    /* TELogicSensor.FigureCheckType TELogicSensor.cs 151-185 + GetState. */
    int32_t fy;
    *check = 0;
    *on = 0;
    if (!t_in(sim, x, y))
        return TR_TICK_OK;
    fy = sim->ck->world.state[t_id(sim, x, y)].frame_y / 18;
    switch (fy) {
    case 0: *check = 1; break;
    case 1: *check = 2; break;
    case 2: *check = 3; break;
    case 3: *check = 4; break;
    case 4: *check = 5; break;
    case 5: *check = 6; break;
    case 6: *check = 7; break;
    default: *check = 0; break;
    }
    if (*check == 1)
        *on = sim->world.day_time ? 1 : 0;
    else if (*check == 2)
        *on = sim->world.day_time ? 0 : 1;
    else if (*check != 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED TELogicSensor.GetState check %d TELogicSensor.cs:187",
                                (int)*check);
    return TR_TICK_OK;
}

static void logic_get_frame(tr_tick_sim_t *sim, int32_t x, int32_t y, int32_t check, int on)
{
    /* TELogicSensor.GetFrame TELogicSensor.cs 252-281. */
    size_t id;
    static const int16_t k_fy[8] = { 0, 0, 18, 36, 54, 72, 90, 108 };
    if (!t_in(sim, x, y))
        return;
    id = t_id(sim, x, y);
    sim->ck->world.state[id].frame_x = (int16_t)(on ? 18 : 0);
    sim->ck->world.state[id].frame_y = (check >= 0 && check < 8) ? k_fy[check] : 0;
    tr_tick_mark_tile_dirty(sim->ck, x, y);
}

static int post_place_hook(tr_tick_sim_t *sim, const tile_object_t *o, int32_t tx, int32_t ty)
{
    /* TileObjectData.CallPostPlacementPlayerHook TileObjectData.cs 5068. */
    const tod_t *d = tod_get(o->type, o->style, o->alternate);
    int32_t id;
    int rc;
    if (!d || d->hook == HOOK_NONE)
        return TR_TICK_OK;
    if (d->hook_processed) {
        tx -= d->origin_x;
        ty -= d->origin_y;
    }
    if (sim->world.net_mode == 1)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED placement hook netMode 1");
    if (d->hook == HOOK_DISPLAY_DOLL || d->hook == HOOK_ITEM_FRAME)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED %s Hook_AfterPlacement",
                                d->hook == HOOK_DISPLAY_DOLL ? "TEDisplayDoll" : "TEItemFrame");
    if (d->hook == HOOK_CHEST) {
        /* Chest.AfterPlacement_Hook Chest.cs:797: OriginToTopLeft with the
         * base data, FindEmptyChest, new Chest. */
        const tod_t *bd = tod_get(o->type, o->style, 0);
        int32_t num;
        int32_t cx = tx - bd->origin_x;
        int32_t cy = ty - bd->origin_y;
        rc = tr_world_find_empty_chest(sim, cx, cy, &num);
        if (rc != TR_TICK_OK || num == -1)
            return rc;
        return tr_world_chest_create(sim, cx, cy, num);
    }
    if (d->hook == HOOK_TRAINING_DUMMY)
        /* TETrainingDummy.Hook_AfterPlacement TETrainingDummy.cs 107. */
        return te_add(sim, HOOK_TRAINING_DUMMY, tx - 1, ty - 2, 0, 0, &id);
    {
        /* TELogicSensor.Hook_AfterPlacement TELogicSensor.cs 307-320, then
         * FigureCheckState (TELogicSensor.cs 246-250) on the new entity. */
        int32_t check;
        int on;
        rc = logic_figure_check_type(sim, tx, ty, &check, &on);
        if (rc != TR_TICK_OK)
            return rc;
        logic_get_frame(sim, tx, ty, check, on);
        rc = logic_figure_check_type(sim, tx, ty, &check, &on);
        if (rc != TR_TICK_OK)
            return rc;
        logic_get_frame(sim, tx, ty, check, on);
        return te_add(sim, HOOK_LOGIC_SENSOR, tx, ty, check, on, &id);
    }
}

static int block_if_over_players(const tr_tick_sim_t *sim, const tile_object_t *o)
{
    /* PlaceThing_Tiles_BlockPlacementIfOverPlayers Player.cs 34140: types
     * 138, 664, 484, 235, 476, 387 only. */
    (void)sim;
    switch (o->type) {
    case 138: case 664: case 484: case 235: case 476: case 387:
        return -1;
    default:
        return 0;
    }
}

int tr_player_place_tile_object(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                const tr_tick_item_t *it, int32_t tile_to_create,
                                int32_t style, int *flag_out)
{
    tile_object_t o;
    int ok = 0;
    int placed = 0;
    int32_t tx = sim->world.player_tile_target_x;
    int32_t ty = sim->world.player_tile_target_y;
    int rc;

    /* Player.cs 32876-32888 newObjectType branch. */
    *flag_out = 0;
    rc = can_place(sim, tx, ty, tile_to_create, style, p->direction, 0, &o, &ok);
    if (rc != TR_TICK_OK)
        return rc;
    if (block_if_over_players(sim, &o) < 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED BlockPlacementIfOverPlayers type %d Player.cs:34140",
                                (int)o.type);
    /* Pigronata 454, pumpkin 254, coral/beach piles 81/324 blocks do not
     * apply to the ported types. */
    if (!ok)
        return TR_TICK_OK;
    /* PlaceThing_Tiles_PlaceIt Player.cs 33135-33183, newObjectType. */
    if (p->auto_paint || p->auto_actuator)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED AutoPaintAndActuate object Player.cs:33469");
    rc = place_object(sim, &o, &placed);
    if (rc != TR_TICK_OK)
        return rc;
    rc = tr_tick_square_tile_frame(sim, tx, ty);
    if (rc != TR_TICK_OK)
        return rc;
    if (!placed)
        return TR_TICK_OK;
    *flag_out = 1;
    (void)it;
    return post_place_hook(sim, &o, tx, ty);
}

/* objectPreview state sync ----------------------------------------------- */

static const char k_int2d[] =
    "System.Int32[,], System.Private.CoreLib, Version=8.0.0.0, Culture=neutral, PublicKeyToken=7cec85d7bea7798e";
static tr_ck_value_t s_pv_items[PV_CAP];
static int32_t s_pv_lengths[2];

static tr_ck_value_t *preview_ck_data(tr_tick_sim_t *sim)
{
    tr_ck_section_t *sec;
    int32_t i;
    int32_t f;
    if (!sim->ck)
        return NULL;
    sec = &sim->ck->bin_section[0];
    for (i = 0; i < sec->field_count; i++) {
        tr_ck_value_t *o;
        if (!sec->fields[i].name || strcmp(sec->fields[i].name, "Terraria.TileObject.objectPreview") != 0)
            continue;
        o = &sec->fields[i].value;
        if (o->kind != TR_CK_KIND_OBJECT)
            return NULL;
        for (f = 0; f < o->n; f++)
            if (o->u.object.names[f] && strcmp(o->u.object.names[f], "_data") == 0)
                return &o->u.object.fields[f];
    }
    return NULL;
}

static int preview_load(tr_tick_sim_t *sim)
{
    const tr_tick_tile_object_preview_data_t *w = &sim->world.tile_object_object_preview;
    tr_ck_value_t *d;
    int32_t i;

    if (s_preview_loaded && s_preview_owner == sim)
        return TR_TICK_OK;
    memset(&s_preview, 0, sizeof(s_preview));
    memset(&s_placement_cache, 0, sizeof(s_placement_cache));
    s_preview.active = w->active;
    s_preview.type = w->type;
    s_preview.style = w->style;
    s_preview.alternate = w->alternate;
    s_preview.random = w->random;
    s_preview.size_x = w->size.x;
    s_preview.size_y = w->size.y;
    s_preview.coord_x = w->coordinates.x;
    s_preview.coord_y = w->coordinates.y;
    s_preview.start_x = w->object_start.x;
    s_preview.start_y = w->object_start.y;
    s_preview.percent_valid = w->percent_valid;
    d = preview_ck_data(sim);
    if (!d)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "TileObject.objectPreview._data missing");
    if (d->kind == TR_CK_KIND_ARRAY) {
        if (d->u.seq.rank != 2 || d->n > PV_CAP)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED objectPreview._data rank %d n %d",
                                    (int)d->u.seq.rank, (int)d->n);
        s_preview.has_data = 1;
        s_preview.dsx = d->u.seq.lengths[0];
        s_preview.dsy = d->u.seq.lengths[1];
        for (i = 0; i < d->n; i++)
            s_preview.data[i] = d->u.seq.items[i].u.i32;
    } else if (d->kind != TR_CK_KIND_NULL) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "objectPreview._data kind %d", (int)d->kind);
    }
    s_preview_loaded = 1;
    s_preview_owner = sim;
    memset(&s_random_cache, 0, sizeof(s_random_cache));
    return TR_TICK_OK;
}

static void preview_store(tr_tick_sim_t *sim)
{
    tr_tick_tile_object_preview_data_t *w = &sim->world.tile_object_object_preview;
    tr_ck_value_t *d = preview_ck_data(sim);
    int32_t i;

    w->active = (uint8_t)(s_preview.active ? 1 : 0);
    w->type = (uint16_t)s_preview.type;
    w->style = (int16_t)s_preview.style;
    w->alternate = s_preview.alternate;
    w->random = s_preview.random;
    w->size.x = (int16_t)s_preview.size_x;
    w->size.y = (int16_t)s_preview.size_y;
    w->coordinates.x = (int16_t)s_preview.coord_x;
    w->coordinates.y = (int16_t)s_preview.coord_y;
    w->object_start.x = (int16_t)s_preview.start_x;
    w->object_start.y = (int16_t)s_preview.start_y;
    w->percent_valid = s_preview.percent_valid;
    w->data_size.x = (int16_t)s_preview.dsx;
    w->data_size.y = (int16_t)s_preview.dsy;
    if (!d || !s_preview.has_data)
        return;
    s_pv_lengths[0] = s_preview.dsx;
    s_pv_lengths[1] = s_preview.dsy;
    for (i = 0; i < s_preview.dsx * s_preview.dsy; i++) {
        memset(&s_pv_items[i], 0, sizeof(s_pv_items[i]));
        s_pv_items[i].kind = TR_CK_KIND_I32;
        s_pv_items[i].u.i32 = s_preview.data[i];
    }
    d->kind = TR_CK_KIND_ARRAY;
    d->u.seq.type_name = k_int2d;
    d->u.seq.type_len = (int32_t)(sizeof(k_int2d) - 1);
    d->u.seq.rank = 2;
    d->u.seq.lengths = s_pv_lengths;
    d->u.seq.items = s_pv_items;
    d->n = s_preview.dsx * s_preview.dsy;
}

static int simple_place_type(int32_t type)
{
    /* TileObjectData.CustomPlace is false for these (no TileObjectData, or
     * UsesCustomCanPlace false); matches item_place.c custom_place. */
    switch (type) {
    case 0: case 1: case 2: case 3: case 4: case 19: case 30: case 51: case 191:
    case 213: case 373: case 374: case 375: case 461:
        return 1;
    default:
        return 0;
    }
}

int tr_player_update_placement_preview(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                       const tr_tick_item_t *it)
{
    /* Player.UpdatePlacementPreview Player.cs 36204-36214. */
    int32_t tile_to_create;
    int32_t preview_style;
    int32_t tx = sim->world.player_tile_target_x;
    int32_t ty = sim->world.player_tile_target_y;
    tile_object_t o;
    int ok;
    int rc;

    if (p->who_am_i != sim->world.my_player || p->item_animation != 0)
        return TR_TICK_OK;
    /* FigureOutWhatToPlace Player.cs 36216. */
    tile_to_create = it->create_tile;
    preview_style = it->place_style;
    if (tile_to_create == 215 && it->place_style == 0 && p->unlocked_biome_torches
        && p->builder_acc_status[11] == 0) {
        /* Player.cs 36222-36223. */
        rc = tr_player_biome_campfire_place_style(sim, p, &tile_to_create, &preview_style);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (t_active(sim, tx, ty)) {
        int32_t tt = t_type(sim, tx, ty);
        if (tile_to_create == 23 && tt == 59)
            tile_to_create = 661;
        if (tile_to_create == 199 && tt == 59)
            tile_to_create = 662;
    }
    if (tile_to_create < 0 || simple_place_type(tile_to_create))
        return TR_TICK_OK;
    /* Tiles that are not frame-important have no TileObjectData, so
     * CustomPlace is false (TileObjectData.cs 4900). */
    if (!m_flag(sim->world.tile_frame_important, tile_to_create))
        return TR_TICK_OK;
    /* Frame-important tiles without TileObjectData (minecart track 314,
     * traps 137, ...): CustomPlace is false. TileObjectData.cs 4900. */
    if (!tr_tile_object_has_data(tile_to_create))
        return TR_TICK_OK;
    if (!tr_tile_object_supported(tile_to_create))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED TileObject preview type %d Player.cs:36212",
                                (int)tile_to_create);
    rc = preview_load(sim);
    if (rc != TR_TICK_OK)
        return rc;
    rc = can_place(sim, tx, ty, tile_to_create, preview_style, p->direction, 1, &o, &ok);
    if (rc != TR_TICK_OK)
        return rc;
    preview_store(sim);
    return TR_TICK_OK;
}

int tr_player_object_preview_reset(tr_tick_sim_t *sim)
{
    /* TileObject.objectPreview.Reset (Player.Update, Player.cs:20327). */
    int rc = preview_load(sim);
    if (rc != TR_TICK_OK)
        return rc;
    pv_reset(&s_preview);
    preview_store(sim);
    return TR_TICK_OK;
}
