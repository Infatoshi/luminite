#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "terraria/world.h"

static size_t tile_count(const tr_world_t *w) {
    return (size_t)w->width * (size_t)w->height;
}

static int dims_ok(int32_t width, int32_t height, size_t *out_n) {
    if (width <= 0 || height <= 0) return 0;
    uint64_t uw = (uint64_t)width;
    uint64_t uh = (uint64_t)height;
    if (uw > (uint64_t)SIZE_MAX / uh) return 0;
    size_t n = (size_t)uw * (size_t)uh;
    if (n > SIZE_MAX / sizeof(tr_tile_state_t)) return 0;
    *out_n = n;
    return 1;
}

int tr_world_alloc(tr_world_t *w, int32_t width, int32_t height) {
    size_t n;
    if (!w || !dims_ok(width, height, &n)) return -1;

    uint16_t *tile_type = (uint16_t *)calloc(n, sizeof(*tile_type));
    uint16_t *wall_type = (uint16_t *)calloc(n, sizeof(*wall_type));
    tr_liquid_t *liquid = (tr_liquid_t *)calloc(n, sizeof(*liquid));
    uint8_t *visibility = (uint8_t *)calloc(n, sizeof(*visibility));
    tr_tile_state_t *state = (tr_tile_state_t *)calloc(n, sizeof(*state));
    if (!tile_type || !wall_type || !liquid || !visibility || !state) {
        free(tile_type);
        free(wall_type);
        free(liquid);
        free(visibility);
        free(state);
        return -1;
    }

    w->width = width;
    w->height = height;
    w->tile_type = tile_type;
    w->wall_type = wall_type;
    w->liquid = liquid;
    w->visibility = visibility;
    w->state = state;
    return 0;
}

void tr_world_free(tr_world_t *w) {
    if (!w) return;
    free(w->tile_type);
    free(w->wall_type);
    free(w->liquid);
    free(w->visibility);
    free(w->state);
    w->tile_type = NULL;
    w->wall_type = NULL;
    w->liquid = NULL;
    w->visibility = NULL;
    w->state = NULL;
    w->width = 0;
    w->height = 0;
}

void tr_world_clear(tr_world_t *w) {
    if (!w || !w->tile_type) return;
    size_t n = tile_count(w);
    memset(w->tile_type, 0, n * sizeof(*w->tile_type));
    memset(w->wall_type, 0, n * sizeof(*w->wall_type));
    memset(w->liquid, 0, n * sizeof(*w->liquid));
    memset(w->visibility, 0, n * sizeof(*w->visibility));
    memset(w->state, 0, n * sizeof(*w->state));
}

size_t tr_tile_id(const tr_world_t *w, int32_t x, int32_t y) {
    return (size_t)y + (size_t)x * (size_t)w->height;
}

static void wr_u16le(uint8_t *p, uint16_t v) {
    p[0] = (uint8_t)(v & 0xffu);
    p[1] = (uint8_t)((v >> 8) & 0xffu);
}

static void wr_u32le(uint8_t *p, uint32_t v) {
    p[0] = (uint8_t)(v & 0xffu);
    p[1] = (uint8_t)((v >> 8) & 0xffu);
    p[2] = (uint8_t)((v >> 16) & 0xffu);
    p[3] = (uint8_t)((v >> 24) & 0xffu);
}

static uint16_t rd_u16le(const uint8_t *p) {
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static uint32_t rd_u32le(const uint8_t *p) {
    return (uint32_t)p[0]
         | ((uint32_t)p[1] << 8)
         | ((uint32_t)p[2] << 16)
         | ((uint32_t)p[3] << 24);
}

void tr_tile_encode(const tr_world_t *w, size_t id, uint8_t out[TR_TILE_RECORD_BYTES]) {
    wr_u16le(out + 0, w->tile_type[id]);
    wr_u16le(out + 2, w->wall_type[id]);
    out[4] = w->liquid[id].amount;
    out[5] = w->liquid[id].flags;
    out[6] = w->visibility[id];
    wr_u16le(out + 7, (uint16_t)w->state[id].frame_x);
    wr_u16le(out + 9, (uint16_t)w->state[id].frame_y);
    wr_u32le(out + 11, w->state[id].bits);
}

void tr_tile_decode(tr_world_t *w, size_t id, const uint8_t in[TR_TILE_RECORD_BYTES]) {
    w->tile_type[id] = rd_u16le(in + 0);
    w->wall_type[id] = rd_u16le(in + 2);
    w->liquid[id].amount = in[4];
    w->liquid[id].flags = in[5];
    w->visibility[id] = in[6];
    w->state[id].frame_x = (int16_t)rd_u16le(in + 7);
    w->state[id].frame_y = (int16_t)rd_u16le(in + 9);
    w->state[id].bits = rd_u32le(in + 11);
}

void tr_tile_clear(tr_world_t *w, size_t id) {
    w->tile_type[id] = 0;
    w->wall_type[id] = 0;
    w->liquid[id] = (tr_liquid_t){0};
    w->visibility[id] = 0;
    w->state[id] = (tr_tile_state_t){0};
}

void tr_tile_reset_to_type(tr_world_t *w, size_t id, uint16_t type) {
    w->liquid[id] = (tr_liquid_t){0};
    w->visibility[id] = 0;
    w->state[id] = (tr_tile_state_t){ .bits = TR_STATE_ACTIVE };
    w->tile_type[id] = type;
}

static const uint64_t FNV_OFFSET = 0xcbf29ce484222325ULL;
static const uint64_t FNV_PRIME  = 0x100000001b3ULL;

static inline void hash_u8(uint64_t *h, uint8_t v) {
    *h ^= v;
    *h *= FNV_PRIME;
}

static inline void hash_u16(uint64_t *h, uint16_t v) {
    hash_u8(h, (uint8_t)(v & 0xffu));
    hash_u8(h, (uint8_t)((v >> 8) & 0xffu));
}

static inline void hash_i16(uint64_t *h, int16_t v) {
    hash_u16(h, (uint16_t)v);
}

/* Rebuild the vanilla Tile header bytes from the five arrays. */
static void legacy_headers(const tr_world_t *w, size_t i,
                           uint16_t *s_header,
                           uint8_t *b_header,
                           uint8_t *b_header2,
                           uint8_t *b_header3) {
    uint32_t bits = w->state[i].bits;
    uint8_t vis = w->visibility[i];
    uint8_t lflags = w->liquid[i].flags;

    uint16_t s = (uint16_t)((bits >> 3) & 0x1fu);
    if ((bits & TR_STATE_ACTIVE) != 0) s = (uint16_t)(s | 32u);
    if ((bits & TR_STATE_ACTUATED) != 0) s = (uint16_t)(s | 64u);
    if ((bits & (UINT32_C(1) << 28)) != 0) s = (uint16_t)(s | 128u);
    if ((bits & (UINT32_C(1) << 29)) != 0) s = (uint16_t)(s | 256u);
    if ((bits & (UINT32_C(1) << 30)) != 0) s = (uint16_t)(s | 512u);
    if ((bits & (UINT32_C(1) << 24)) != 0) s = (uint16_t)(s | 1024u);
    if ((bits & TR_STATE_ACTUATOR) != 0) s = (uint16_t)(s | 2048u);
    s = (uint16_t)(s | (uint16_t)(((bits >> 25) & 7u) << 12));
    if ((vis & TR_VIS_WALL_FULLBRIGHT) != 0) s = (uint16_t)(s | 32768u);
    *s_header = s;

    uint8_t b = (uint8_t)((bits >> 8) & 0x1fu);
    b = (uint8_t)(b | (uint8_t)((lflags & 3u) << 5));
    if ((bits & (UINT32_C(1) << 31)) != 0) b = (uint8_t)(b | 128u);
    *b_header = b;

    uint8_t b2 = (uint8_t)((bits >> 17) & 0xfu);
    b2 = (uint8_t)(b2 | (uint8_t)(((bits >> 13) & 3u) << 4));
    b2 = (uint8_t)(b2 | (uint8_t)(((bits >> 15) & 3u) << 6));
    *b_header2 = b2;

    uint8_t b3 = (uint8_t)((bits >> 21) & 7u);
    if ((lflags & TR_LIQUID_CHECKING) != 0) b3 = (uint8_t)(b3 | 8u);
    if ((lflags & TR_LIQUID_SKIP) != 0) b3 = (uint8_t)(b3 | 16u);
    if ((vis & TR_VIS_TILE_INVISIBLE) != 0) b3 = (uint8_t)(b3 | 32u);
    if ((vis & TR_VIS_WALL_INVISIBLE) != 0) b3 = (uint8_t)(b3 | 64u);
    if ((vis & TR_VIS_TILE_FULLBRIGHT) != 0) b3 = (uint8_t)(b3 | 128u);
    *b_header3 = b3;
}

void tr_world_hash(const tr_world_t *w, char out_hex[17]) {
    uint64_t h = FNV_OFFSET;
    size_t n = tile_count(w);
    for (size_t i = 0; i < n; i++) {
        uint16_t s_header;
        uint8_t b_header, b_header2, b_header3;
        hash_u16(&h, w->tile_type[i]);
        hash_u16(&h, w->wall_type[i]);
        hash_u8(&h, w->liquid[i].amount);
        legacy_headers(w, i, &s_header, &b_header, &b_header2, &b_header3);
        hash_u16(&h, s_header);
        hash_u8(&h, b_header);
        hash_u8(&h, b_header2);
        hash_u8(&h, b_header3);
        hash_i16(&h, w->state[i].frame_x);
        hash_i16(&h, w->state[i].frame_y);
    }
    snprintf(out_hex, 17, "%016llx", (unsigned long long)h);
}
