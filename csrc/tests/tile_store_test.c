#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "terraria/world.h"

static int g_fails;

static void check(int ok, const char *name) {
    if (!ok) {
        fprintf(stderr, "FAIL %s\n", name);
        g_fails++;
    }
}

static int rec_eq(const uint8_t a[TR_TILE_RECORD_BYTES], const uint8_t b[TR_TILE_RECORD_BYTES]) {
    return memcmp(a, b, (size_t)TR_TILE_RECORD_BYTES) == 0;
}

static int rec_zero(const uint8_t a[TR_TILE_RECORD_BYTES]) {
    for (int i = 0; i < TR_TILE_RECORD_BYTES; i++) {
        if (a[i] != 0) return 0;
    }
    return 1;
}

static void test_encode_decode(void) {
    tr_world_t w;
    memset(&w, 0, sizeof(w));
    check(tr_world_alloc(&w, 4, 3) == 0, "alloc 4x3");

    uint8_t in[TR_TILE_RECORD_BYTES] = {
        0x34, 0x12,             /* type 0x1234 */
        0x78, 0x56,             /* wall 0x5678 */
        0xab,                   /* liquid amount */
        0xc5,                   /* type 5, skip, checking */
        0xfa,                   /* vis bits 1, 3, 4-7 */
        0xfe, 0xff,             /* frame X -2 */
        0x00, 0x80,             /* frame Y INT16_MIN */
        0x21, 0x43, 0x65, 0x87  /* state bits */
    };
    size_t id = tr_tile_id(&w, 2, 1);
    tr_tile_decode(&w, id, in);

    check(w.tile_type[id] == 0x1234u, "decode type");
    check(w.wall_type[id] == 0x5678u, "decode wall");
    check(w.liquid[id].amount == 0xabu, "decode liquid amount");
    check(w.liquid[id].flags == 0xc5u, "decode liquid flags");
    check(w.visibility[id] == 0xfau, "decode visibility");
    check(w.state[id].frame_x == (int16_t)-2, "decode frame x");
    check(w.state[id].frame_y == INT16_MIN, "decode frame y");
    check(w.state[id].bits == 0x87654321u, "decode state bits");

    uint8_t out[TR_TILE_RECORD_BYTES];
    memset(out, 0xcc, sizeof(out));
    tr_tile_encode(&w, id, out);
    check(rec_eq(out, in), "encode matches input");

    /* Neighbor tiles stay zero. */
    uint8_t z[TR_TILE_RECORD_BYTES];
    tr_tile_encode(&w, tr_tile_id(&w, 2, 0), z);
    check(rec_zero(z), "neighbor y-1 zero");
    tr_tile_encode(&w, tr_tile_id(&w, 1, 1), z);
    check(rec_zero(z), "neighbor x-1 zero");

    tr_world_free(&w);
}

static void test_all_120_bits(void) {
    tr_world_t w;
    memset(&w, 0, sizeof(w));
    check(tr_world_alloc(&w, 2, 2) == 0, "alloc 2x2");
    size_t id = tr_tile_id(&w, 1, 1);

    uint8_t all_ones[TR_TILE_RECORD_BYTES];
    memset(all_ones, 0xff, sizeof(all_ones));
    tr_tile_decode(&w, id, all_ones);
    uint8_t out[TR_TILE_RECORD_BYTES];
    tr_tile_encode(&w, id, out);
    check(rec_eq(out, all_ones), "all 120 bits set roundtrip");

    for (int bit = 0; bit < TR_TILE_RECORD_BYTES * 8; bit++) {
        uint8_t rec[TR_TILE_RECORD_BYTES];
        memset(rec, 0, sizeof(rec));
        rec[bit / 8] = (uint8_t)(1u << (bit % 8));
        tr_world_clear(&w);
        tr_tile_decode(&w, id, rec);
        tr_tile_encode(&w, id, out);
        if (!rec_eq(out, rec)) {
            fprintf(stderr, "FAIL bit %d roundtrip\n", bit);
            g_fails++;
        }
    }

    /* Reserved visibility bits 4-7 plus mixed canonical bits. */
    uint8_t reserved[TR_TILE_RECORD_BYTES];
    memset(reserved, 0, sizeof(reserved));
    reserved[6] = TR_VIS_RESERVED_MASK | TR_VIS_TILE_INVISIBLE | TR_VIS_WALL_FULLBRIGHT;
    reserved[5] = (uint8_t)(TR_LIQUID_TYPE_MASK | TR_LIQUID_SKIP | TR_LIQUID_CHECKING);
    reserved[11] = 0x07; /* active, actuated, actuator */
    tr_world_clear(&w);
    tr_tile_decode(&w, id, reserved);
    check((w.visibility[id] & TR_VIS_RESERVED_MASK) == TR_VIS_RESERVED_MASK,
          "reserved vis bits stored");
    tr_tile_encode(&w, id, out);
    check(rec_eq(out, reserved), "reserved vis bits roundtrip");

    tr_world_free(&w);
}

static void test_signed_frames(void) {
    tr_world_t w;
    memset(&w, 0, sizeof(w));
    check(tr_world_alloc(&w, 1, 1) == 0, "alloc 1x1");
    size_t id = tr_tile_id(&w, 0, 0);

    const int16_t frames[] = { 0, 1, -1, INT16_MIN, INT16_MAX, -256, 255 };
    uint8_t rec[TR_TILE_RECORD_BYTES];
    uint8_t out[TR_TILE_RECORD_BYTES];
    for (size_t i = 0; i < sizeof(frames) / sizeof(frames[0]); i++) {
        memset(rec, 0, sizeof(rec));
        uint16_t ux = (uint16_t)frames[i];
        uint16_t uy = (uint16_t)frames[sizeof(frames) / sizeof(frames[0]) - 1 - i];
        rec[7] = (uint8_t)(ux & 0xffu);
        rec[8] = (uint8_t)((ux >> 8) & 0xffu);
        rec[9] = (uint8_t)(uy & 0xffu);
        rec[10] = (uint8_t)((uy >> 8) & 0xffu);
        tr_tile_decode(&w, id, rec);
        check(w.state[id].frame_x == frames[i], "signed frame x");
        tr_tile_encode(&w, id, out);
        check(rec_eq(out, rec), "signed frame le roundtrip");
    }

    w.state[id].frame_x = INT16_MIN;
    w.state[id].frame_y = INT16_MAX;
    tr_tile_encode(&w, id, out);
    check(out[7] == 0x00 && out[8] == 0x80, "INT16_MIN little-endian");
    check(out[9] == 0xff && out[10] == 0x7f, "INT16_MAX little-endian");

    tr_world_free(&w);
}

static void test_x_major(void) {
    tr_world_t w;
    memset(&w, 0, sizeof(w));
    check(tr_world_alloc(&w, 5, 7) == 0, "alloc 5x7");

    check(tr_tile_id(&w, 0, 0) == 0, "id(0,0)");
    check(tr_tile_id(&w, 0, 1) == 1, "id(0,1) is contiguous y in x-major layout");
    check(tr_tile_id(&w, 1, 0) == 7, "id(1,0) is +height");
    check(tr_tile_id(&w, 2, 3) == 3 + 2 * 7, "id(2,3) = y + x*height");

    w.tile_type[tr_tile_id(&w, 1, 0)] = 42;
    w.tile_type[tr_tile_id(&w, 0, 1)] = 7;
    check(w.tile_type[7] == 42, "x-major linear slot for (1,0)");
    check(w.tile_type[1] == 7, "x-major linear slot for (0,1)");
    check(w.tile_type[5] == 0, "not y * width + x at (1,0)");

    tr_world_free(&w);
}

static void test_clear_and_reset(void) {
    tr_world_t w;
    memset(&w, 0, sizeof(w));
    check(tr_world_alloc(&w, 3, 2) == 0, "alloc 3x2");

    uint8_t ones[TR_TILE_RECORD_BYTES];
    memset(ones, 0xff, sizeof(ones));
    size_t a = tr_tile_id(&w, 0, 0);
    size_t b = tr_tile_id(&w, 1, 1);
    tr_tile_decode(&w, a, ones);
    tr_tile_decode(&w, b, ones);

    tr_tile_clear(&w, a);
    uint8_t out[TR_TILE_RECORD_BYTES];
    tr_tile_encode(&w, a, out);
    check(rec_zero(out), "tile clear zeros all five arrays");
    tr_tile_encode(&w, b, out);
    check(rec_eq(out, ones), "tile clear is per-id");

    w.wall_type[b] = 99;
    w.liquid[b].amount = 50;
    w.liquid[b].flags = TR_LIQUID_SKIP;
    w.visibility[b] = 0xff;
    w.state[b].frame_x = -3;
    w.state[b].frame_y = 9;
    w.state[b].bits = 0xffffffffu;
    w.tile_type[b] = 12;
    tr_tile_reset_to_type(&w, b, 53);
    check(w.wall_type[b] == 99, "reset keeps wall");
    check(w.liquid[b].amount == 0 && w.liquid[b].flags == 0, "reset clears liquid");
    check(w.visibility[b] == 0, "reset clears visibility");
    check(w.state[b].frame_x == 0 && w.state[b].frame_y == 0, "reset clears frames");
    check(w.state[b].bits == TR_STATE_ACTIVE, "reset sets active only");
    check(w.tile_type[b] == 53, "reset sets type");

    tr_world_clear(&w);
    tr_tile_encode(&w, a, out);
    check(rec_zero(out), "world clear zeros tile a");
    tr_tile_encode(&w, b, out);
    check(rec_zero(out), "world clear zeros tile b");
    check(w.wall_type[b] == 0, "world clear zeros wall");

    tr_world_free(&w);
}

static void test_invalid_dims(void) {
    tr_world_t w;
    memset(&w, 0, sizeof(w));
    w.width = 123;
    check(tr_world_alloc(&w, 0, 10) == -1, "width 0");
    check(w.width == 123, "invalid width does not mutate");
    check(tr_world_alloc(&w, 10, 0) == -1, "height 0");
    check(tr_world_alloc(&w, 0, 0) == -1, "both 0");
    check(tr_world_alloc(&w, -1, 10) == -1, "width negative");
    check(tr_world_alloc(&w, 10, -1) == -1, "height negative");
    check(tr_world_alloc(&w, INT32_MIN, 1) == -1, "width INT32_MIN");
    check(tr_world_alloc(&w, 1, INT32_MIN) == -1, "height INT32_MIN");
    check(tr_world_alloc(&w, INT32_MAX, INT32_MAX) == -1, "size overflow");
    check(w.tile_type == NULL, "overflow does not allocate");
    check(w.width == 123, "overflow does not mutate");

    check(tr_world_alloc(&w, 2, 2) == 0, "valid alloc after rejects");
    check(w.width == 2 && w.height == 2, "valid dims stored");
    tr_world_free(&w);
}

int main(void) {
    test_encode_decode();
    test_all_120_bits();
    test_signed_frames();
    test_x_major();
    test_clear_and_reset();
    test_invalid_dims();
    return g_fails ? 1 : 0;
}
