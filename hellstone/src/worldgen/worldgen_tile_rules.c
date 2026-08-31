#include "terraria/worldgen_tile_rules.h"

#include "worldgen_tile_merge_rows.inc"

_Static_assert(TR_TILE_ID_COUNT == 693, "Main.tileMerge row width is TileID.Count");
_Static_assert(TR_TILE_MERGE_ROW_COUNT == 5, "pass-20 TileFrame merge row count");

int tr_tile_is_stone(int32_t type)
{
    switch (type) {
    case 63:
    case 64:
    case 65:
    case 66:
    case 67:
    case 68:
    case 130:
    case 131:
    case 566:
        return 1;
    default:
        return 0;
    }
}

int tr_tile_is_ore(int32_t type)
{
    switch (type) {
    case 6:
    case 7:
    case 8:
    case 9:
    case 22:
    case 37:
    case 58:
    case 107:
    case 108:
    case 111:
    case 166:
    case 167:
    case 168:
    case 169:
    case 204:
    case 211:
    case 221:
    case 222:
    case 223:
        return 1;
    default:
        return 0;
    }
}

int tr_tile_can_be_cleared_during_generation(int32_t type)
{
    if (type < 0 || type >= TR_TILE_ID_COUNT)
        return 0;
    switch (type) {
    case 226:
    case 237:
    case 367:
    case 368:
    case 396:
    case 397:
    case 398:
    case 399:
    case 400:
    case 401:
    case 404:
        return 0;
    default:
        return 1;
    }
}

int tr_tile_merges(int32_t type, int32_t other)
{
    int i;

    if (type < 0 || type >= TR_TILE_ID_COUNT)
        return 0;
    if (other < 0 || other >= TR_TILE_ID_COUNT)
        return 0;
    for (i = 0; i < TR_TILE_MERGE_ROW_COUNT; i++) {
        if (k_tile_merge_row_types[i] == type)
            return (int)k_tile_merge_rows[i][(uint32_t)other];
    }
    return 0;
}
