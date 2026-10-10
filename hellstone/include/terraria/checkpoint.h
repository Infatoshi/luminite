// Canonical Luminite checkpoint loader (B2 wire format).
//
// Reads a boundary manifest plus the content-addressed tile chunk store.
// Every integer field is little-endian. The loader never dumps a C struct
// as bytes. Unknown keys, kinds, names, and truncated payloads fail closed.
//
// Tile id is y + x * height. One tile is 15 bytes. Chunks are 64 by 64,
// x then y, with real edge extents and no padding.
//
// Load uses a caller-owned arena for decoded state. Tile arrays use
// tr_world_alloc (world creation). The loader does not allocate on a pass
// or tick path.

#ifndef TERRARIA_CHECKPOINT_H
#define TERRARIA_CHECKPOINT_H

#include <stddef.h>
#include <stdint.h>

#include "terraria/unified_random.h"
#include "terraria/world.h"

enum {
    TR_CK_SCHEMA_VERSION = 1,
    TR_CK_CHUNK_SIZE = 64,
    TR_CK_TILE_BYTES = 15,
    TR_CK_DIGEST_LEN = 32,
    TR_CK_MAX_BOUNDARY = 107,
    TR_CK_SECTION_COUNT = 8,
    TR_CK_BIN_SECTION_COUNT = 6
};

#define TR_CK_SECTION_MAGIC UINT32_C(0x31474D4C)

enum {
    TR_CK_OK = 0,
    TR_CK_ERR_ARG = 1,
    TR_CK_ERR_IO = 2,
    TR_CK_ERR_TRUNCATED = 3,
    TR_CK_ERR_SCHEMA = 4,
    TR_CK_ERR_HASH = 5,
    TR_CK_ERR_ORDER = 6,
    TR_CK_ERR_NAME = 7,
    TR_CK_ERR_CHUNK = 8,
    TR_CK_ERR_KIND = 9,
    TR_CK_ERR_UNKNOWN = 10,
    TR_CK_ERR_ARENA = 11,
    TR_CK_ERR_DIMS = 12,
    TR_CK_ERR_JSON = 13,
    TR_CK_ERR_WORLD = 14
};

enum {
    TR_CK_KIND_NULL = 0,
    TR_CK_KIND_BOOL = 1,
    TR_CK_KIND_I8 = 2,
    TR_CK_KIND_U8 = 3,
    TR_CK_KIND_I16 = 4,
    TR_CK_KIND_U16 = 5,
    TR_CK_KIND_I32 = 6,
    TR_CK_KIND_U32 = 7,
    TR_CK_KIND_I64 = 8,
    TR_CK_KIND_U64 = 9,
    TR_CK_KIND_F32 = 10,
    TR_CK_KIND_F64 = 11,
    TR_CK_KIND_STRING = 12,
    TR_CK_KIND_ENUM = 13,
    TR_CK_KIND_ARRAY = 14,
    TR_CK_KIND_LIST = 15,
    TR_CK_KIND_QUEUE = 16,
    TR_CK_KIND_HASHSET = 17,
    TR_CK_KIND_DICT = 18,
    TR_CK_KIND_OBJECT = 19,
    TR_CK_KIND_POINT = 20,
    TR_CK_KIND_POINT16 = 21,
    TR_CK_KIND_RECT = 22,
    TR_CK_KIND_VEC2 = 23,
    TR_CK_KIND_VEC2D = 24,
    TR_CK_KIND_COLOR = 25,
    TR_CK_KIND_NULLABLE = 26,
    TR_CK_KIND_TUPLE2 = 27,
    TR_CK_KIND_GUID = 28,
    TR_CK_KIND_DATETIME = 29
};

enum {
    TR_CK_JSON_NULL = 0,
    TR_CK_JSON_BOOL = 1,
    TR_CK_JSON_I64 = 2,
    TR_CK_JSON_F64 = 3,
    TR_CK_JSON_STRING = 4,
    TR_CK_JSON_ARRAY = 5,
    TR_CK_JSON_OBJECT = 6
};

typedef struct {
    uint8_t *base;
    size_t cap;
    size_t used;
    size_t high; /* largest used since init: the bytes a reuse must re-zero */
} tr_ck_arena_t;

typedef struct tr_ck_value tr_ck_value_t;
typedef struct tr_ck_json tr_ck_json_t;

struct tr_ck_value {
    uint8_t kind;
    uint8_t b;
    uint8_t u8v;
    int8_t i8v;
    int32_t n;
    union {
        int16_t i16;
        uint16_t u16;
        int32_t i32;
        uint32_t u32;
        int64_t i64;
        uint64_t u64;
        float f32;
        double f64;
        struct { int32_t x, y; } point;
        struct { int16_t x, y; } point16;
        struct { int32_t x, y, w, h; } rect;
        struct { float x, y; } vec2;
        struct { double x, y; } vec2d;
        struct { uint8_t r, g, b, a; } color;
        uint8_t guid[16];
        struct { int64_t ticks; int32_t kind; } datetime;
        struct {
            const char *ptr;
            int32_t len;
        } str;
        struct {
            const char *type_name;
            int32_t type_len;
            int32_t raw;
        } enumv;
        struct {
            const char *type_name;
            int32_t type_len;
            int32_t rank;
            int32_t *lengths;
            tr_ck_value_t *items;
        } seq;
        struct {
            const char *type_name;
            int32_t type_len;
            tr_ck_value_t *keys;
            tr_ck_value_t *vals;
        } dict;
        struct {
            const char *type_name;
            int32_t type_len;
            const char **names;
            tr_ck_value_t *fields;
        } object;
        tr_ck_value_t *inner;
    } u;
};

struct tr_ck_json {
    uint8_t kind;
    int32_t count;
    int bool_v;
    int64_t i64;
    double f64;
    const char *str;
    int32_t str_len;
    tr_ck_json_t *items;
    const char **keys;
};

typedef struct {
    const char *name;
    int32_t name_len;
    const uint8_t *bytes;
    size_t size;
    tr_ck_value_t value;
} tr_ck_field_t;

typedef struct {
    const char *name;
    const uint8_t *bytes;
    size_t size;
    uint8_t digest[TR_CK_DIGEST_LEN];
    char digest_hex[65];
    int32_t field_count;
    tr_ck_field_t *fields;
} tr_ck_section_t;

typedef struct {
    const uint8_t *bytes;
    size_t size;
    uint8_t digest[TR_CK_DIGEST_LEN];
    char digest_hex[65];
    tr_ck_json_t *json;
} tr_ck_identity_t;

typedef struct {
    int32_t x;
    int32_t y;
    int32_t width;
    int32_t height;
    uint8_t digest[TR_CK_DIGEST_LEN];
    char digest_hex[65];
} tr_ck_chunk_t;

typedef struct tr_checkpoint {
    int32_t schema_version;
    int32_t boundary;
    int32_t width;
    int32_t height;
    int32_t chunk_size;
    int32_t chunk_count_x;
    int32_t chunk_count_y;
    int32_t chunk_count;
    char operation[64];
    char chunk_store[4096];
    char schema_sha256[65];
    char root_hex[65];
    char section_hex[TR_CK_SECTION_COUNT][65];
    uint8_t root[TR_CK_DIGEST_LEN];
    uint8_t section_digest[TR_CK_SECTION_COUNT][TR_CK_DIGEST_LEN];
    tr_ck_chunk_t *chunks;
    tr_ck_identity_t identity;
    tr_ck_section_t bin_section[TR_CK_BIN_SECTION_COUNT];
    tr_world_t world;
    int world_owned;
    int32_t field_count;
    size_t value_count;
    tr_unified_random_t main_rand;
    tr_unified_random_t gen_rand;
    int32_t gen_rand_seed;
    int32_t last_seed;
    int has_rng;
} tr_checkpoint_t;

const char *tr_ck_section_name(int index);
const char *tr_ck_strerror(int err);

void tr_ck_sha256(const uint8_t *data, size_t len, uint8_t out[TR_CK_DIGEST_LEN]);
void tr_ck_hex32(const uint8_t in[TR_CK_DIGEST_LEN], char out[65]);
int  tr_ck_parse_hex32(const char *s, size_t n, uint8_t out[TR_CK_DIGEST_LEN]);

int  tr_ck_arena_init(tr_ck_arena_t *arena, void *memory, size_t bytes);
void tr_ck_arena_reset(tr_ck_arena_t *arena);

void tr_checkpoint_init(tr_checkpoint_t *ck);
void tr_checkpoint_release(tr_checkpoint_t *ck);

/* path is a manifest.json file or a directory that contains one. */
int tr_checkpoint_load(const char *path,
                       tr_ck_arena_t *arena,
                       tr_checkpoint_t *out,
                       char *err,
                       size_t err_cap);

int tr_ck_chunk_count(int32_t size);
int tr_ck_chunk_extent(int32_t origin, int32_t total);

const char *tr_ck_schema_sha256_hex(void);
int tr_ck_nested_layouts_ready(void);
const char *tr_ck_nested_layout_blocker(void);

#ifdef TR_CK_TESTING
int tr_ck_test_arena_alloc(tr_ck_arena_t *arena, size_t n, size_t align);
int tr_ck_test_decode_value(const uint8_t *data, size_t size,
                            tr_ck_arena_t *arena, int expected_kind,
                            const char *expected_clr, char *err, size_t err_cap);
#endif

/* Field of a checkpoint object by name: the first field whose name equals
 * name, or NULL (also for a non-object). Same result as a linear strcmp scan;
 * a per-thread cache keyed by (object type, name) remembers the index, valid
 * because objects of one wire type share the schema layout's interned field
 * names in layout order. name should be a string literal (keyed by pointer;
 * any other pointer only costs a cache slot). */
tr_ck_value_t *tr_ck_obj_field_fast(tr_ck_value_t *obj, const char *name);
/* Section field by name: the first field named name, or NULL. Same result as
 * a linear strcmp scan; cached per (section, name) and verified by the name
 * pointer at the cached index. */
tr_ck_field_t *tr_ck_section_field_fast(tr_ck_section_t *sec, const char *name);

#endif
