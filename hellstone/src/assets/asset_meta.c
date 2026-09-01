#include "terraria/asset_meta.h"

#include <stdio.h>
#include <string.h>

#define FNV_OFFSET UINT64_C(14695981039346656037)
#define FNV_PRIME UINT64_C(1099511628211)
#define FILE_MAX_BYTES ((size_t)64 * 1024 * 1024)

static const uint8_t k_png_sig[8] = {137, 80, 78, 71, 13, 10, 26, 10};

static const uint32_t k_sha256[64] = {
    0x428a2f98u, 0x71374491u, 0xb5c0fbcfu, 0xe9b5dba5u, 0x3956c25bu, 0x59f111f1u,
    0x923f82a4u, 0xab1c5ed5u, 0xd807aa98u, 0x12835b01u, 0x243185beu, 0x550c7dc3u,
    0x72be5d74u, 0x80deb1feu, 0x9bdc06a7u, 0xc19bf174u, 0xe49b69c1u, 0xefbe4786u,
    0x0fc19dc6u, 0x240ca1ccu, 0x2de92c6fu, 0x4a7484aau, 0x5cb0a9dcu, 0x76f988dau,
    0x983e5152u, 0xa831c66du, 0xb00327c8u, 0xbf597fc7u, 0xc6e00bf3u, 0xd5a79147u,
    0x06ca6351u, 0x14292967u, 0x27b70a85u, 0x2e1b2138u, 0x4d2c6dfcu, 0x53380d13u,
    0x650a7354u, 0x766a0abbu, 0x81c2c92eu, 0x92722c85u, 0xa2bfe8a1u, 0xa81a664bu,
    0xc24b8b70u, 0xc76c51a3u, 0xd192e819u, 0xd6990624u, 0xf40e3585u, 0x106aa070u,
    0x19a4c116u, 0x1e376c08u, 0x2748774cu, 0x34b0bcb5u, 0x391c0cb3u, 0x4ed8aa4au,
    0x5b9cca4fu, 0x682e6ff3u, 0x748f82eeu, 0x78a5636fu, 0x84c87814u, 0x8cc70208u,
    0x90befffau, 0xa4506cebu, 0xbef9a3f7u, 0xc67178f2u
};

typedef struct {
    uint32_t s[8];
    uint64_t bits;
    uint8_t buf[64];
    size_t len;
} sha256_t;

const char *tr_asset_meta_strerror(int err)
{
    switch (err) {
    case TR_ASSET_META_OK: return "ok";
    case TR_ASSET_META_ERR_ARG: return "invalid argument";
    case TR_ASSET_META_ERR_IO: return "io error";
    case TR_ASSET_META_ERR_TRUNCATED: return "truncated";
    case TR_ASSET_META_ERR_MAGIC: return "bad magic";
    case TR_ASSET_META_ERR_VERSION: return "unsupported version";
    case TR_ASSET_META_ERR_HASH: return "hash mismatch";
    case TR_ASSET_META_ERR_FORMAT: return "invalid format";
    case TR_ASSET_META_ERR_ARENA: return "arena exhausted";
    case TR_ASSET_META_ERR_MISSING: return "name not found";
    case TR_ASSET_META_ERR_PNG: return "invalid png";
    case TR_ASSET_META_ERR_JSON: return "invalid json";
    case TR_ASSET_META_ERR_DUP: return "duplicate name";
    case TR_ASSET_META_ERR_NAME: return "invalid name";
    default: return "unknown error";
    }
}

int tr_asset_meta_arena_init(tr_asset_meta_arena_t *arena, void *memory, size_t bytes)
{
    if (!arena || !memory || bytes == 0)
        return TR_ASSET_META_ERR_ARG;
    arena->base = (uint8_t *)memory;
    arena->cap = bytes;
    arena->used = 0;
    return TR_ASSET_META_OK;
}

void tr_asset_meta_arena_reset(tr_asset_meta_arena_t *arena)
{
    if (!arena)
        return;
    arena->used = 0;
}

uint64_t tr_asset_meta_name_hash(const char *name, size_t len)
{
    uint64_t h = FNV_OFFSET;
    size_t i;
    if (!name)
        return 0;
    for (i = 0; i < len; i++) {
        h ^= (uint64_t)(unsigned char)name[i];
        h *= FNV_PRIME;
    }
    return h;
}

static uint32_t rotr32(uint32_t x, int n)
{
    return (x >> n) | (x << (32 - n));
}

static void sha256_transform(sha256_t *c, const uint8_t block[64])
{
    uint32_t w[64];
    uint32_t a, b, c2, d, e, f, g, h;
    int i;
    for (i = 0; i < 16; i++) {
        w[i] = ((uint32_t)block[i * 4] << 24)
             | ((uint32_t)block[i * 4 + 1] << 16)
             | ((uint32_t)block[i * 4 + 2] << 8)
             | (uint32_t)block[i * 4 + 3];
    }
    for (i = 16; i < 64; i++) {
        uint32_t s0 = rotr32(w[i - 15], 7) ^ rotr32(w[i - 15], 18) ^ (w[i - 15] >> 3);
        uint32_t s1 = rotr32(w[i - 2], 17) ^ rotr32(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    a = c->s[0]; b = c->s[1]; c2 = c->s[2]; d = c->s[3];
    e = c->s[4]; f = c->s[5]; g = c->s[6]; h = c->s[7];
    for (i = 0; i < 64; i++) {
        uint32_t s1 = rotr32(e, 6) ^ rotr32(e, 11) ^ rotr32(e, 25);
        uint32_t ch = (e & f) ^ ((~e) & g);
        uint32_t t1 = h + s1 + ch + k_sha256[i] + w[i];
        uint32_t s0 = rotr32(a, 2) ^ rotr32(a, 13) ^ rotr32(a, 22);
        uint32_t maj = (a & b) ^ (a & c2) ^ (b & c2);
        uint32_t t2 = s0 + maj;
        h = g; g = f; f = e; e = d + t1; d = c2; c2 = b; b = a; a = t1 + t2;
    }
    c->s[0] += a; c->s[1] += b; c->s[2] += c2; c->s[3] += d;
    c->s[4] += e; c->s[5] += f; c->s[6] += g; c->s[7] += h;
}

static void sha256_init(sha256_t *c)
{
    c->s[0] = 0x6a09e667u; c->s[1] = 0xbb67ae85u; c->s[2] = 0x3c6ef372u; c->s[3] = 0xa54ff53au;
    c->s[4] = 0x510e527fu; c->s[5] = 0x9b05688cu; c->s[6] = 0x1f83d9abu; c->s[7] = 0x5be0cd19u;
    c->bits = 0;
    c->len = 0;
}

static void sha256_update(sha256_t *c, const uint8_t *data, size_t n)
{
    c->bits += (uint64_t)n * 8u;
    while (n > 0) {
        size_t room = 64 - c->len;
        size_t take = n < room ? n : room;
        memcpy(c->buf + c->len, data, take);
        c->len += take;
        data += take;
        n -= take;
        if (c->len == 64) {
            sha256_transform(c, c->buf);
            c->len = 0;
        }
    }
}

static void sha256_final(sha256_t *c, uint8_t out[32])
{
    uint8_t pad[64];
    uint8_t lenb[8];
    uint64_t bits = c->bits;
    size_t i;
    pad[0] = 0x80;
    memset(pad + 1, 0, 63);
    if (c->len < 56)
        sha256_update(c, pad, 56 - c->len);
    else
        sha256_update(c, pad, 64 - c->len + 56);
    for (i = 0; i < 8; i++)
        lenb[7 - i] = (uint8_t)((bits >> (i * 8)) & 0xffu);
    sha256_update(c, lenb, 8);
    for (i = 0; i < 8; i++) {
        out[i * 4] = (uint8_t)((c->s[i] >> 24) & 0xffu);
        out[i * 4 + 1] = (uint8_t)((c->s[i] >> 16) & 0xffu);
        out[i * 4 + 2] = (uint8_t)((c->s[i] >> 8) & 0xffu);
        out[i * 4 + 3] = (uint8_t)(c->s[i] & 0xffu);
    }
}

void tr_asset_meta_sha256(const uint8_t *data, size_t len, uint8_t out[TR_ASSET_META_HASH_LEN])
{
    sha256_t c;
    sha256_init(&c);
    if (data && len > 0)
        sha256_update(&c, data, len);
    sha256_final(&c, out);
}

int tr_asset_meta_sha256_file(const char *path, uint8_t out[TR_ASSET_META_HASH_LEN])
{
    FILE *f;
    sha256_t c;
    uint8_t buf[65536];
    size_t n;
    if (!path || !out)
        return TR_ASSET_META_ERR_ARG;
    f = fopen(path, "rb");
    if (!f)
        return TR_ASSET_META_ERR_IO;
    sha256_init(&c);
    for (;;) {
        n = fread(buf, 1, sizeof(buf), f);
        if (n > 0)
            sha256_update(&c, buf, n);
        if (n < sizeof(buf)) {
            if (ferror(f)) {
                fclose(f);
                return TR_ASSET_META_ERR_IO;
            }
            break;
        }
    }
    fclose(f);
    sha256_final(&c, out);
    return TR_ASSET_META_OK;
}

void tr_asset_meta_hex32(const uint8_t in[TR_ASSET_META_HASH_LEN], char out[65])
{
    static const char *hex = "0123456789abcdef";
    int i;
    for (i = 0; i < TR_ASSET_META_HASH_LEN; i++) {
        out[i * 2] = hex[(in[i] >> 4) & 0xfu];
        out[i * 2 + 1] = hex[in[i] & 0xfu];
    }
    out[64] = 0;
}

int tr_asset_meta_parse_hex32(const char *s, size_t n, uint8_t out[TR_ASSET_META_HASH_LEN])
{
    size_t i;
    if (!s || !out || n != 64)
        return TR_ASSET_META_ERR_ARG;
    for (i = 0; i < 64; i++) {
        unsigned v;
        char c = s[i];
        if (c >= '0' && c <= '9')
            v = (unsigned)(c - '0');
        else if (c >= 'a' && c <= 'f')
            v = (unsigned)(c - 'a' + 10);
        else if (c >= 'A' && c <= 'F')
            v = (unsigned)(c - 'A' + 10);
        else
            return TR_ASSET_META_ERR_ARG;
        if ((i & 1u) == 0)
            out[i / 2] = (uint8_t)(v << 4);
        else
            out[i / 2] = (uint8_t)(out[i / 2] | v);
    }
    return TR_ASSET_META_OK;
}

static uint32_t rd_u32be(const uint8_t *p)
{
    return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16)
         | ((uint32_t)p[2] << 8) | (uint32_t)p[3];
}

static uint32_t rd_u32le(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8)
         | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint64_t rd_u64le(const uint8_t *p)
{
    return (uint64_t)rd_u32le(p) | ((uint64_t)rd_u32le(p + 4) << 32);
}

static void wr_u32le(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v & 0xffu);
    p[1] = (uint8_t)((v >> 8) & 0xffu);
    p[2] = (uint8_t)((v >> 16) & 0xffu);
    p[3] = (uint8_t)((v >> 24) & 0xffu);
}

static void wr_u64le(uint8_t *p, uint64_t v)
{
    wr_u32le(p, (uint32_t)(v & 0xffffffffu));
    wr_u32le(p + 4, (uint32_t)(v >> 32));
}

static uint32_t crc32_ieee(const uint8_t *data, size_t n)
{
    uint32_t crc = 0xffffffffu;
    size_t i;
    int bit;
    for (i = 0; i < n; i++) {
        crc ^= data[i];
        for (bit = 0; bit < 8; bit++) {
            uint32_t low = crc & 1u;
            crc >>= 1;
            if (low)
                crc ^= 0xedb88320u;
        }
    }
    return ~crc;
}

int tr_asset_meta_png_ihdr(const uint8_t *data, size_t len, uint32_t *width, uint32_t *height)
{
    uint32_t chunk_len;
    uint32_t w;
    uint32_t h;
    uint32_t crc_got;
    uint32_t crc_want;
    if (!data || !width || !height)
        return TR_ASSET_META_ERR_ARG;
    if (len < 33)
        return TR_ASSET_META_ERR_PNG;
    if (memcmp(data, k_png_sig, 8) != 0)
        return TR_ASSET_META_ERR_PNG;
    chunk_len = rd_u32be(data + 8);
    if (chunk_len != 13)
        return TR_ASSET_META_ERR_PNG;
    if (data[12] != (uint8_t)'I' || data[13] != (uint8_t)'H'
        || data[14] != (uint8_t)'D' || data[15] != (uint8_t)'R')
        return TR_ASSET_META_ERR_PNG;
    w = rd_u32be(data + 16);
    h = rd_u32be(data + 20);
    if (w == 0 || h == 0 || w > 0x7fffffffu || h > 0x7fffffffu)
        return TR_ASSET_META_ERR_PNG;
    crc_want = crc32_ieee(data + 12, 17);
    crc_got = rd_u32be(data + 29);
    if (crc_want != crc_got)
        return TR_ASSET_META_ERR_PNG;
    *width = w;
    *height = h;
    return TR_ASSET_META_OK;
}

static int hex_digit(char c, unsigned *out)
{
    if (c >= '0' && c <= '9') {
        *out = (unsigned)(c - '0');
        return 0;
    }
    if (c >= 'a' && c <= 'f') {
        *out = (unsigned)(c - 'a' + 10);
        return 0;
    }
    if (c >= 'A' && c <= 'F') {
        *out = (unsigned)(c - 'A' + 10);
        return 0;
    }
    return -1;
}

int tr_asset_meta_parse_content_sha256_json(const char *json, size_t n,
                                            uint8_t out[TR_ASSET_META_HASH_LEN])
{
    static const char key[] = "\"content_sha256\"";
    const size_t key_len = sizeof(key) - 1;
    uint8_t parsed[TR_ASSET_META_HASH_LEN];
    int have = 0;
    size_t i;
    if (!json || !out)
        return TR_ASSET_META_ERR_ARG;
    if (n < key_len)
        return TR_ASSET_META_ERR_JSON;
    for (i = 0; i + key_len <= n; i++) {
        const char *q;
        size_t pos;
        unsigned hi;
        unsigned lo;
        size_t b;
        if (json[i] != '"' || memcmp(json + i, key, key_len) != 0)
            continue;
        q = json + i + key_len;
        pos = (size_t)(q - json);
        while (pos < n && (json[pos] == ' ' || json[pos] == '\t'))
            pos++;
        if (pos >= n || json[pos] != ':')
            return TR_ASSET_META_ERR_JSON;
        pos++;
        while (pos < n && (json[pos] == ' ' || json[pos] == '\t'))
            pos++;
        if (pos >= n || json[pos] != '"')
            return TR_ASSET_META_ERR_JSON;
        pos++;
        if (pos + 65 > n || json[pos + 64] != '"')
            return TR_ASSET_META_ERR_JSON;
        for (b = 0; b < 32; b++) {
            if (hex_digit(json[pos + b * 2], &hi) != 0
                || hex_digit(json[pos + b * 2 + 1], &lo) != 0)
                return TR_ASSET_META_ERR_JSON;
            parsed[b] = (uint8_t)((hi << 4) | lo);
        }
        if (have && memcmp(out, parsed, TR_ASSET_META_HASH_LEN) != 0)
            return TR_ASSET_META_ERR_JSON;
        if (!have)
            memcpy(out, parsed, TR_ASSET_META_HASH_LEN);
        have = 1;
        i = pos + 64;
    }
    if (!have)
        return TR_ASSET_META_ERR_JSON;
    return TR_ASSET_META_OK;
}

static int name_ok(const char *name, size_t len)
{
    size_t i;
    int seg_len = 0;
    if (!name || len == 0 || len > TR_ASSET_META_NAME_MAX)
        return 0;
    if (name[0] == '/' || name[0] == '.')
        return 0;
    if (len < 5 || memcmp(name + len - 4, ".png", 4) != 0)
        return 0;
    for (i = 0; i < len; i++) {
        unsigned char c = (unsigned char)name[i];
        if (c < 0x20 || c > 0x7e)
            return 0;
        if (c == '"' || c == '\\' || c == ':')
            return 0;
        if (c == '/') {
            if (seg_len == 0)
                return 0;
            if (name[i - 1] == ' ')
                return 0;
            seg_len = 0;
            continue;
        }
        if (seg_len == 0 && (c == '.' || c == ' '))
            return 0;
        if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
              (c >= '0' && c <= '9') || c == '_' || c == '-' || c == '.' || c == ' '))
            return 0;
        if (c == '.' && seg_len == 1 && name[i - 1] == '.')
            return 0;
        seg_len++;
    }
    if (seg_len == 0)
        return 0;
    if (name[len - 1] == ' ')
        return 0;
    return 1;
}

static int hash_zero(const uint8_t h[TR_ASSET_META_HASH_LEN])
{
    static const uint8_t z[TR_ASSET_META_HASH_LEN];
    return memcmp(h, z, TR_ASSET_META_HASH_LEN) == 0;
}

int tr_asset_meta_encoded_size(const tr_asset_meta_item_t *items, uint32_t count,
                               size_t *out_bytes)
{
    uint64_t names = 0;
    uint64_t total;
    uint32_t i;
    if (!out_bytes)
        return TR_ASSET_META_ERR_ARG;
    if (count > 0 && !items)
        return TR_ASSET_META_ERR_ARG;
    for (i = 0; i < count; i++) {
        size_t n;
        if (!items[i].name)
            return TR_ASSET_META_ERR_NAME;
        n = strlen(items[i].name);
        if (!name_ok(items[i].name, n))
            return TR_ASSET_META_ERR_NAME;
        if (items[i].width == 0 || items[i].height == 0)
            return TR_ASSET_META_ERR_FORMAT;
        if (names > UINT64_MAX - (n + 1u))
            return TR_ASSET_META_ERR_FORMAT;
        names += n + 1u;
    }
    if (names > UINT32_MAX)
        return TR_ASSET_META_ERR_FORMAT;
    total = (uint64_t)TR_ASSET_META_HEADER_BYTES
          + (uint64_t)count * (uint64_t)TR_ASSET_META_ENTRY_BYTES
          + names;
    if (total > SIZE_MAX)
        return TR_ASSET_META_ERR_FORMAT;
    *out_bytes = (size_t)total;
    return TR_ASSET_META_OK;
}

int tr_asset_meta_encode(uint8_t *out, size_t cap, size_t *out_len,
                         const tr_asset_meta_item_t *items, uint32_t count,
                         const uint8_t manifest_sha256[TR_ASSET_META_HASH_LEN],
                         const uint8_t content_sha256[TR_ASSET_META_HASH_LEN])
{
    size_t need = 0;
    size_t names_off;
    uint32_t names_bytes;
    uint32_t i;
    uint32_t name_off = 0;
    uint64_t prev_hash = 0;
    const char *prev_name = NULL;
    int rc;
    if (!out || !out_len || !manifest_sha256 || !content_sha256)
        return TR_ASSET_META_ERR_ARG;
    if (hash_zero(manifest_sha256) || hash_zero(content_sha256))
        return TR_ASSET_META_ERR_HASH;
    rc = tr_asset_meta_encoded_size(items, count, &need);
    if (rc != TR_ASSET_META_OK)
        return rc;
    if (need > cap)
        return TR_ASSET_META_ERR_ARENA;
    names_off = (size_t)TR_ASSET_META_HEADER_BYTES
              + (size_t)count * (size_t)TR_ASSET_META_ENTRY_BYTES;
    names_bytes = (uint32_t)(need - names_off);
    wr_u32le(out + 0, TR_ASSET_META_MAGIC);
    wr_u32le(out + 4, TR_ASSET_META_VERSION);
    memcpy(out + 8, manifest_sha256, TR_ASSET_META_HASH_LEN);
    memcpy(out + 40, content_sha256, TR_ASSET_META_HASH_LEN);
    wr_u32le(out + 72, count);
    wr_u32le(out + 76, names_bytes);
    for (i = 0; i < count; i++) {
        size_t n = strlen(items[i].name);
        uint64_t h = tr_asset_meta_name_hash(items[i].name, n);
        uint8_t *ent = out + TR_ASSET_META_HEADER_BYTES
                     + (size_t)i * (size_t)TR_ASSET_META_ENTRY_BYTES;
        if (i > 0) {
            int cmp = strcmp(items[i].name, prev_name);
            if (h < prev_hash)
                return TR_ASSET_META_ERR_FORMAT;
            if (h == prev_hash && cmp < 0)
                return TR_ASSET_META_ERR_FORMAT;
            if (h == prev_hash && cmp == 0)
                return TR_ASSET_META_ERR_DUP;
        }
        wr_u64le(ent + 0, h);
        wr_u32le(ent + 8, name_off);
        wr_u32le(ent + 12, items[i].width);
        wr_u32le(ent + 16, items[i].height);
        memcpy(out + names_off + name_off, items[i].name, n);
        out[names_off + name_off + n] = 0;
        name_off += (uint32_t)n + 1u;
        prev_hash = h;
        prev_name = items[i].name;
    }
    if (name_off != names_bytes)
        return TR_ASSET_META_ERR_FORMAT;
    *out_len = need;
    return TR_ASSET_META_OK;
}

static int name_in_blob(const char *names, uint32_t names_bytes, uint32_t off,
                        const char **out, size_t *out_len)
{
    uint32_t i;
    if (off >= names_bytes)
        return TR_ASSET_META_ERR_FORMAT;
    for (i = off; i < names_bytes; i++) {
        if (names[i] == 0) {
            *out = names + off;
            *out_len = (size_t)(i - off);
            if (*out_len == 0)
                return TR_ASSET_META_ERR_FORMAT;
            return TR_ASSET_META_OK;
        }
    }
    return TR_ASSET_META_ERR_FORMAT;
}

int tr_asset_meta_bind(tr_asset_meta_t *table,
                       const uint8_t *file, size_t file_len,
                       const uint8_t expected_manifest_sha256[TR_ASSET_META_HASH_LEN],
                       const uint8_t expected_content_sha256[TR_ASSET_META_HASH_LEN])
{
    uint32_t magic;
    uint32_t version;
    uint32_t count;
    uint32_t names_bytes;
    uint64_t entries_bytes;
    uint64_t need;
    const uint8_t *entries;
    const char *names;
    uint32_t i;
    uint64_t prev_hash = 0;
    const char *prev_name = NULL;
    uint32_t prev_end = 0;
    if (!table || !file || !expected_manifest_sha256 || !expected_content_sha256)
        return TR_ASSET_META_ERR_ARG;
    if (file_len < TR_ASSET_META_HEADER_BYTES)
        return TR_ASSET_META_ERR_TRUNCATED;
    magic = rd_u32le(file + 0);
    version = rd_u32le(file + 4);
    if (magic != TR_ASSET_META_MAGIC)
        return TR_ASSET_META_ERR_MAGIC;
    if (version != TR_ASSET_META_VERSION)
        return TR_ASSET_META_ERR_VERSION;
    if (memcmp(file + 8, expected_manifest_sha256, TR_ASSET_META_HASH_LEN) != 0)
        return TR_ASSET_META_ERR_HASH;
    if (memcmp(file + 40, expected_content_sha256, TR_ASSET_META_HASH_LEN) != 0)
        return TR_ASSET_META_ERR_HASH;
    if (hash_zero(expected_manifest_sha256) || hash_zero(expected_content_sha256))
        return TR_ASSET_META_ERR_HASH;
    count = rd_u32le(file + 72);
    names_bytes = rd_u32le(file + 76);
    entries_bytes = (uint64_t)count * (uint64_t)TR_ASSET_META_ENTRY_BYTES;
    need = (uint64_t)TR_ASSET_META_HEADER_BYTES + entries_bytes + (uint64_t)names_bytes;
    if (need != (uint64_t)file_len)
        return TR_ASSET_META_ERR_FORMAT;
    entries = file + TR_ASSET_META_HEADER_BYTES;
    names = (const char *)(file + TR_ASSET_META_HEADER_BYTES + (size_t)entries_bytes);
    for (i = 0; i < count; i++) {
        const uint8_t *ent = entries + (size_t)i * (size_t)TR_ASSET_META_ENTRY_BYTES;
        uint64_t h = rd_u64le(ent + 0);
        uint32_t name_off = rd_u32le(ent + 8);
        uint32_t width = rd_u32le(ent + 12);
        uint32_t height = rd_u32le(ent + 16);
        const char *name = NULL;
        size_t nlen = 0;
        uint64_t recomputed;
        int rc;
        if (width == 0 || height == 0)
            return TR_ASSET_META_ERR_FORMAT;
        rc = name_in_blob(names, names_bytes, name_off, &name, &nlen);
        if (rc != TR_ASSET_META_OK)
            return rc;
        if (!name_ok(name, nlen))
            return TR_ASSET_META_ERR_NAME;
        if (name_off != prev_end)
            return TR_ASSET_META_ERR_FORMAT;
        prev_end = name_off + (uint32_t)nlen + 1u;
        recomputed = tr_asset_meta_name_hash(name, nlen);
        if (recomputed != h)
            return TR_ASSET_META_ERR_FORMAT;
        if (i > 0) {
            int cmp = strcmp(name, prev_name);
            if (h < prev_hash)
                return TR_ASSET_META_ERR_FORMAT;
            if (h == prev_hash && cmp < 0)
                return TR_ASSET_META_ERR_FORMAT;
            if (h == prev_hash && cmp == 0)
                return TR_ASSET_META_ERR_DUP;
        }
        prev_hash = h;
        prev_name = name;
    }
    if (count > 0 && prev_end != names_bytes)
        return TR_ASSET_META_ERR_FORMAT;
    if (count == 0 && names_bytes != 0)
        return TR_ASSET_META_ERR_FORMAT;
    memset(table, 0, sizeof(*table));
    table->version = version;
    table->entry_count = count;
    table->names_bytes = names_bytes;
    memcpy(table->manifest_sha256, file + 8, TR_ASSET_META_HASH_LEN);
    memcpy(table->content_sha256, file + 40, TR_ASSET_META_HASH_LEN);
    table->bytes = file;
    table->bytes_len = file_len;
    table->entries = entries;
    table->names = names;
    return TR_ASSET_META_OK;
}

int tr_asset_meta_load_path(tr_asset_meta_t *table,
                            tr_asset_meta_arena_t *arena,
                            const char *path,
                            const uint8_t expected_manifest_sha256[TR_ASSET_META_HASH_LEN],
                            const uint8_t expected_content_sha256[TR_ASSET_META_HASH_LEN])
{
    FILE *f;
    long sz;
    size_t file_len;
    size_t used;
    uint8_t *dst;
    int rc;
    if (!table || !arena || !path || !arena->base)
        return TR_ASSET_META_ERR_ARG;
    f = fopen(path, "rb");
    if (!f)
        return TR_ASSET_META_ERR_IO;
    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        return TR_ASSET_META_ERR_IO;
    }
    sz = ftell(f);
    if (sz < 0 || fseek(f, 0, SEEK_SET) != 0) {
        fclose(f);
        return TR_ASSET_META_ERR_IO;
    }
    if (sz == 0) {
        fclose(f);
        return TR_ASSET_META_ERR_TRUNCATED;
    }
    if ((size_t)sz > FILE_MAX_BYTES) {
        fclose(f);
        return TR_ASSET_META_ERR_FORMAT;
    }
    file_len = (size_t)sz;
    used = arena->used;
    if (used > arena->cap || file_len > arena->cap - used) {
        fclose(f);
        return TR_ASSET_META_ERR_ARENA;
    }
    dst = arena->base + used;
    if (fread(dst, 1, file_len, f) != file_len) {
        fclose(f);
        return TR_ASSET_META_ERR_IO;
    }
    fclose(f);
    rc = tr_asset_meta_bind(table, dst, file_len,
                            expected_manifest_sha256, expected_content_sha256);
    if (rc != TR_ASSET_META_OK)
        return rc;
    arena->used = used + file_len;
    return TR_ASSET_META_OK;
}

int tr_asset_meta_find(const tr_asset_meta_t *table, const char *name,
                       uint32_t *width, uint32_t *height)
{
    size_t nlen;
    uint64_t h;
    uint32_t lo;
    uint32_t hi;
    if (!table || !table->entries || !name || !width || !height)
        return TR_ASSET_META_ERR_ARG;
    nlen = strlen(name);
    if (nlen == 0)
        return TR_ASSET_META_ERR_ARG;
    h = tr_asset_meta_name_hash(name, nlen);
    lo = 0;
    hi = table->entry_count;
    while (lo < hi) {
        uint32_t mid = lo + (hi - lo) / 2u;
        const uint8_t *ent = table->entries + (size_t)mid * (size_t)TR_ASSET_META_ENTRY_BYTES;
        uint64_t mh = rd_u64le(ent);
        if (mh < h)
            lo = mid + 1u;
        else
            hi = mid;
    }
    while (lo < table->entry_count) {
        const uint8_t *ent = table->entries + (size_t)lo * (size_t)TR_ASSET_META_ENTRY_BYTES;
        uint64_t eh = rd_u64le(ent);
        uint32_t name_off;
        const char *ename;
        size_t elen = 0;
        int rc;
        if (eh != h)
            break;
        name_off = rd_u32le(ent + 8);
        rc = name_in_blob(table->names, table->names_bytes, name_off, &ename, &elen);
        if (rc != TR_ASSET_META_OK)
            return rc;
        if (elen == nlen && memcmp(ename, name, nlen) == 0) {
            *width = rd_u32le(ent + 12);
            *height = rd_u32le(ent + 16);
            return TR_ASSET_META_OK;
        }
        lo++;
    }
    return TR_ASSET_META_ERR_MISSING;
}
