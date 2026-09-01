// Compact asset metadata table.
//
// Simulation reads texture width and height by relative asset name without
// loading pixels. The on-disk table is versioned little-endian bytes. Load
// copies those bytes into one caller-owned arena. Lookup does not allocate.

#ifndef TERRARIA_ASSET_META_H
#define TERRARIA_ASSET_META_H

#include <stddef.h>
#include <stdint.h>

enum {
    /* ASCII "AM01" stored little-endian. */
    TR_ASSET_META_MAGIC = 0x31304d41u,
    TR_ASSET_META_VERSION = 1,
    TR_ASSET_META_HASH_LEN = 32,
    TR_ASSET_META_HEADER_BYTES = 80,
    TR_ASSET_META_ENTRY_BYTES = 20,
    TR_ASSET_META_NAME_MAX = 255
};

enum {
    TR_ASSET_META_OK = 0,
    TR_ASSET_META_ERR_ARG = 1,
    TR_ASSET_META_ERR_IO = 2,
    TR_ASSET_META_ERR_TRUNCATED = 3,
    TR_ASSET_META_ERR_MAGIC = 4,
    TR_ASSET_META_ERR_VERSION = 5,
    TR_ASSET_META_ERR_HASH = 6,
    TR_ASSET_META_ERR_FORMAT = 7,
    TR_ASSET_META_ERR_ARENA = 8,
    TR_ASSET_META_ERR_MISSING = 9,
    TR_ASSET_META_ERR_PNG = 10,
    TR_ASSET_META_ERR_JSON = 11,
    TR_ASSET_META_ERR_DUP = 12,
    TR_ASSET_META_ERR_NAME = 13
};

typedef struct {
    uint8_t *base;
    size_t cap;
    size_t used;
} tr_asset_meta_arena_t;

typedef struct {
    const char *name;
    uint32_t width;
    uint32_t height;
} tr_asset_meta_item_t;

typedef struct {
    uint32_t version;
    uint32_t entry_count;
    uint32_t names_bytes;
    uint8_t manifest_sha256[TR_ASSET_META_HASH_LEN];
    uint8_t content_sha256[TR_ASSET_META_HASH_LEN];
    const uint8_t *bytes;
    size_t bytes_len;
    const uint8_t *entries;
    const char *names;
} tr_asset_meta_t;

const char *tr_asset_meta_strerror(int err);

int tr_asset_meta_arena_init(tr_asset_meta_arena_t *arena, void *memory, size_t bytes);
void tr_asset_meta_arena_reset(tr_asset_meta_arena_t *arena);

uint64_t tr_asset_meta_name_hash(const char *name, size_t len);

void tr_asset_meta_sha256(const uint8_t *data, size_t len, uint8_t out[TR_ASSET_META_HASH_LEN]);
int tr_asset_meta_sha256_file(const char *path, uint8_t out[TR_ASSET_META_HASH_LEN]);
void tr_asset_meta_hex32(const uint8_t in[TR_ASSET_META_HASH_LEN], char out[65]);
int tr_asset_meta_parse_hex32(const char *s, size_t n, uint8_t out[TR_ASSET_META_HASH_LEN]);

int tr_asset_meta_png_ihdr(const uint8_t *data, size_t len, uint32_t *width, uint32_t *height);

int tr_asset_meta_parse_content_sha256_json(const char *json, size_t n,
                                            uint8_t out[TR_ASSET_META_HASH_LEN]);

int tr_asset_meta_encoded_size(const tr_asset_meta_item_t *items, uint32_t count,
                               size_t *out_bytes);

int tr_asset_meta_encode(uint8_t *out, size_t cap, size_t *out_len,
                         const tr_asset_meta_item_t *items, uint32_t count,
                         const uint8_t manifest_sha256[TR_ASSET_META_HASH_LEN],
                         const uint8_t content_sha256[TR_ASSET_META_HASH_LEN]);

int tr_asset_meta_bind(tr_asset_meta_t *table,
                       const uint8_t *file, size_t file_len,
                       const uint8_t expected_manifest_sha256[TR_ASSET_META_HASH_LEN],
                       const uint8_t expected_content_sha256[TR_ASSET_META_HASH_LEN]);

int tr_asset_meta_load_path(tr_asset_meta_t *table,
                            tr_asset_meta_arena_t *arena,
                            const char *path,
                            const uint8_t expected_manifest_sha256[TR_ASSET_META_HASH_LEN],
                            const uint8_t expected_content_sha256[TR_ASSET_META_HASH_LEN]);

int tr_asset_meta_find(const tr_asset_meta_t *table, const char *name,
                       uint32_t *width, uint32_t *height);

#endif
