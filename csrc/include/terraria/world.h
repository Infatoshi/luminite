// Canonical five-array tile store (tModLoader TileTypeData, WallTypeData,
// LiquidData, TileWallBrightnessInvisibilityData, TileWallWireStateData).
//
// Tile id is y + x * height (x-major). One logical tile is 15 bytes:
//   tile type u16, wall type u16, liquid amount u8 + flags u8,
//   visibility u8, frame X i16, frame Y i16, state bits u32.
// Encode and decode write those fields little-endian. They never dump a C
// struct. Reserved bits stay as stored.
//
// tr_world_hash reconstructs the legacy nine-field FNV-1a byte sequence
// (type, wall, liquid amount, sTileHeader, bTileHeader, bTileHeader2,
// bTileHeader3, frameX, frameY) from these arrays. It is a named regression
// hash, not canonical parity.

#ifndef TERRARIA_WORLD_H
#define TERRARIA_WORLD_H

#include <stdint.h>
#include <stddef.h>

enum { TR_TILE_RECORD_BYTES = 15 };

/* Liquid flags: type 0-5, skip 6, checking 7. */
#define TR_LIQUID_TYPE_MASK UINT8_C(0x3f)
#define TR_LIQUID_SKIP      UINT8_C(0x40)
#define TR_LIQUID_CHECKING  UINT8_C(0x80)

/* Visibility: tile/wall invisible 0-1, tile/wall fullbright 2-3, reserved 4-7. */
#define TR_VIS_TILE_INVISIBLE  UINT8_C(0x01)
#define TR_VIS_WALL_INVISIBLE  UINT8_C(0x02)
#define TR_VIS_TILE_FULLBRIGHT UINT8_C(0x04)
#define TR_VIS_WALL_FULLBRIGHT UINT8_C(0x08)
#define TR_VIS_RESERVED_MASK   UINT8_C(0xf0)

/*
 * Frame/wire u32: active 0, actuated 1, actuator 2, tile color 3-7,
 * wall color 8-12, tile frame number 13-14, wall frame number 15-16,
 * wall frame X 17-20, wall frame Y 21-23, half block 24, slope 25-27,
 * red/blue/green/yellow wire 28-31.
 */
#define TR_STATE_ACTIVE   UINT32_C(0x00000001)
#define TR_STATE_ACTUATED UINT32_C(0x00000002)
#define TR_STATE_ACTUATOR UINT32_C(0x00000004)

typedef struct {
    uint8_t amount;
    uint8_t flags;
} tr_liquid_t;

typedef struct {
    int16_t  frame_x;
    int16_t  frame_y;
    uint32_t bits;
} tr_tile_state_t;

_Static_assert(sizeof(tr_liquid_t) == 2, "liquid record is 2 bytes");
_Static_assert(sizeof(tr_tile_state_t) == 8, "frame/wire state is 8 bytes");

typedef struct {
    int32_t         width;
    int32_t         height;
    uint16_t        *tile_type;
    uint16_t        *wall_type;
    tr_liquid_t     *liquid;
    uint8_t         *visibility;
    tr_tile_state_t *state;
} tr_world_t;

/* Allocate the five tile arrays. World creation may allocate. Returns 0, or
 * -1 for invalid dimensions, size overflow, or allocation failure. A failed
 * call does not mutate w. A failed allocation rolls back every array. */
int  tr_world_alloc(tr_world_t *w, int32_t width, int32_t height);
void tr_world_free(tr_world_t *w);

/* Zero every tile array. */
void tr_world_clear(tr_world_t *w);

/* Column-major tile index. Inline: every tile access goes through it. */
static inline size_t tr_tile_id(const tr_world_t *w, int32_t x, int32_t y)
{
    return (size_t)y + (size_t)x * (size_t)w->height;
}

void tr_tile_encode(const tr_world_t *w, size_t id, uint8_t out[TR_TILE_RECORD_BYTES]);
void tr_tile_decode(tr_world_t *w, size_t id, const uint8_t in[TR_TILE_RECORD_BYTES]);

/* Clear one tile, including wall. */
void tr_tile_clear(tr_world_t *w, size_t id);

/* Keep wall. Clear liquid, visibility, frames, and state. Set active and type. */
void tr_tile_reset_to_type(tr_world_t *w, size_t id, uint16_t type);

/* Legacy nine-field FNV-1a 64-bit hex. Not canonical parity. */
void tr_world_hash(const tr_world_t *w, char out_hex[17]);

#endif
