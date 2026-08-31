#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "terraria/worldgen_tile_rules.h"

static int g_fails;

static void check(int ok, const char *name)
{
    if (!ok) {
        fprintf(stderr, "FAIL %s\n", name);
        g_fails++;
    }
}

static int in_list(int32_t type, const int32_t *ids, int n)
{
    int i;
    for (i = 0; i < n; i++) {
        if (ids[i] == type)
            return 1;
    }
    return 0;
}

static void test_tile_id_count(void)
{
    check(TR_TILE_ID_COUNT == 693, "TileID.Count 693");
}

static void test_stone_oracle_snapshot(void)
{
    static const int32_t k_stone[] = {63, 64, 65, 66, 67, 68, 130, 131, 566};
    int32_t t;

    for (t = 0; t < TR_TILE_ID_COUNT; t++) {
        int want = in_list(t, k_stone, 9);
        if (tr_tile_is_stone(t) != want) {
            fprintf(stderr, "FAIL stone type=%d got=%d want=%d\n", (int)t,
                    tr_tile_is_stone(t), want);
            g_fails++;
        }
    }
    check(!tr_tile_is_stone(-1), "stone -1 false");
    check(!tr_tile_is_stone(TR_TILE_ID_COUNT), "stone Count false");
    check(!tr_tile_is_stone(1000), "stone 1000 false");
    check(tr_tile_is_stone(63) && tr_tile_is_stone(566), "stone ends set");
    check(!tr_tile_is_stone(1) && !tr_tile_is_stone(0) && !tr_tile_is_stone(53),
          "dirt stone sand not tileStone");
}

static void test_ore_oracle_snapshot(void)
{
    static const int32_t k_ore[] = {7,  166, 6,   167, 9,   168, 8,
                                    169, 22,  204, 37,  58,  107, 221,
                                    108, 222, 111, 223, 211};
    int32_t t;

    for (t = 0; t < TR_TILE_ID_COUNT; t++) {
        int want = in_list(t, k_ore, 19);
        if (tr_tile_is_ore(t) != want) {
            fprintf(stderr, "FAIL ore type=%d got=%d want=%d\n", (int)t,
                    tr_tile_is_ore(t), want);
            g_fails++;
        }
    }
    check(!tr_tile_is_ore(-1), "ore -1 false");
    check(!tr_tile_is_ore(TR_TILE_ID_COUNT), "ore Count false");
    check(!tr_tile_is_ore(0) && !tr_tile_is_ore(1) && !tr_tile_is_ore(53),
          "dirt stone sand not ore");
    check(tr_tile_is_ore(211) && !tr_tile_is_ore(56), "chlorophyte in, not 56");
}

static void test_can_clear_oracle_snapshot(void)
{
    static const int32_t k_blocked[] = {396, 400, 401, 397, 398, 399,
                                        404, 368, 367, 226, 237};
    int32_t t;

    for (t = 0; t < TR_TILE_ID_COUNT; t++) {
        int want = !in_list(t, k_blocked, 11);
        if (tr_tile_can_be_cleared_during_generation(t) != want) {
            fprintf(stderr, "FAIL can_clear type=%d got=%d want=%d\n", (int)t,
                    tr_tile_can_be_cleared_during_generation(t), want);
            g_fails++;
        }
    }
    check(!tr_tile_can_be_cleared_during_generation(-1), "can_clear -1 false");
    check(!tr_tile_can_be_cleared_during_generation(TR_TILE_ID_COUNT),
          "can_clear Count false");
    check(tr_tile_can_be_cleared_during_generation(0), "dirt can clear");
    check(tr_tile_can_be_cleared_during_generation(1), "stone can clear");
    check(tr_tile_can_be_cleared_during_generation(53), "sand can clear");
    check(!tr_tile_can_be_cleared_during_generation(396), "sandstone blocked");
}

/* SHA-256 of the 693 zero-or-one bytes for each dumped Main.tileMerge row. */
static const char k_row_sha256[] =
    "bcf6cdd1a15482e325f5695558031f98d643857ad669bf14127fe9b83e4711fd";
static const char k_dump_sha256[] =
    "03c312d7973909ab3a5f568e4c110d051cadc2fefd74543584085fd8a84e60b2";
static const int32_t k_merge_row_types[] = {0, 53, 396, 397, 404};
enum { TR_MERGE_ROW_COUNT = 5, TR_DUMP_CAP = 24576 };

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

static uint32_t rotr32(uint32_t x, int n)
{
    return (x >> n) | (x << (32 - n));
}

static void sha256_transform(sha256_t *c, const uint8_t block[64])
{
    uint32_t w[64];
    int i;
    for (i = 0; i < 16; i++) {
        w[i] = ((uint32_t)block[i * 4] << 24)
             | ((uint32_t)block[i * 4 + 1] << 16)
             | ((uint32_t)block[i * 4 + 2] << 8)
             | (uint32_t)block[i * 4 + 3];
    }
    for (i = 16; i < 64; i++) {
        uint32_t s0 = rotr32(w[i - 15], 7) ^ rotr32(w[i - 15], 18)
                      ^ (w[i - 15] >> 3);
        uint32_t s1 = rotr32(w[i - 2], 17) ^ rotr32(w[i - 2], 19)
                      ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    uint32_t a = c->s[0], b = c->s[1], cc = c->s[2], d = c->s[3];
    uint32_t e = c->s[4], f = c->s[5], g = c->s[6], h = c->s[7];
    for (i = 0; i < 64; i++) {
        uint32_t s1 = rotr32(e, 6) ^ rotr32(e, 11) ^ rotr32(e, 25);
        uint32_t ch = (e & f) ^ ((~e) & g);
        uint32_t t1 = h + s1 + ch + k_sha256[i] + w[i];
        uint32_t s0 = rotr32(a, 2) ^ rotr32(a, 13) ^ rotr32(a, 22);
        uint32_t maj = (a & b) ^ (a & cc) ^ (b & cc);
        uint32_t t2 = s0 + maj;
        h = g;
        g = f;
        f = e;
        e = d + t1;
        d = cc;
        cc = b;
        b = a;
        a = t1 + t2;
    }
    c->s[0] += a;
    c->s[1] += b;
    c->s[2] += cc;
    c->s[3] += d;
    c->s[4] += e;
    c->s[5] += f;
    c->s[6] += g;
    c->s[7] += h;
}

static void sha256_init(sha256_t *c)
{
    c->s[0] = 0x6a09e667u;
    c->s[1] = 0xbb67ae85u;
    c->s[2] = 0x3c6ef372u;
    c->s[3] = 0xa54ff53au;
    c->s[4] = 0x510e527fu;
    c->s[5] = 0x9b05688cu;
    c->s[6] = 0x1f83d9abu;
    c->s[7] = 0x5be0cd19u;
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

static void sha256_hex(const uint8_t *data, size_t n, char out[65])
{
    static const char k_hex[] = "0123456789abcdef";
    uint8_t digest[32];
    sha256_t ctx;
    int i;
    sha256_init(&ctx);
    if (n)
        sha256_update(&ctx, data, n);
    sha256_final(&ctx, digest);
    for (i = 0; i < 32; i++) {
        out[i * 2] = k_hex[(digest[i] >> 4) & 0xfu];
        out[i * 2 + 1] = k_hex[digest[i] & 0xfu];
    }
    out[64] = 0;
}

static int append_str(char *buf, size_t cap, size_t *n, const char *s)
{
    size_t len = strlen(s);
    if (*n + len >= cap)
        return 0;
    memcpy(buf + *n, s, len);
    *n += len;
    buf[*n] = 0;
    return 1;
}

static void sort_merge_key_order(int *order)
{
    int i, j;
    for (i = 0; i < TR_MERGE_ROW_COUNT; i++)
        order[i] = i;
    for (i = 0; i < TR_MERGE_ROW_COUNT; i++) {
        for (j = i + 1; j < TR_MERGE_ROW_COUNT; j++) {
            char a[16], b[16];
            snprintf(a, sizeof a, "%d", (int)k_merge_row_types[order[i]]);
            snprintf(b, sizeof b, "%d", (int)k_merge_row_types[order[j]]);
            if (strcmp(a, b) > 0) {
                int tmp = order[i];
                order[i] = order[j];
                order[j] = tmp;
            }
        }
    }
}

static int fill_row_bytes(int32_t type, uint8_t *raw)
{
    int32_t other;
    for (other = 0; other < TR_TILE_ID_COUNT; other++) {
        int v = tr_tile_merges(type, other);
        if (v != 0 && v != 1)
            return 0;
        raw[other] = (uint8_t)v;
    }
    return 1;
}

static int build_oracle_row_dump(char *buf, size_t cap, size_t *out_n)
{
    uint8_t raw[TR_TILE_ID_COUNT];
    char hex[TR_MERGE_ROW_COUNT][65];
    int order[TR_MERGE_ROW_COUNT];
    size_t n = 0;
    int i, j;

    for (i = 0; i < TR_MERGE_ROW_COUNT; i++) {
        if (!fill_row_bytes(k_merge_row_types[i], raw))
            return 0;
        sha256_hex(raw, (size_t)TR_TILE_ID_COUNT, hex[i]);
    }
    sort_merge_key_order(order);
    if (!append_str(buf, cap, &n, "{\"row_sha256\":{"))
        return 0;
    for (i = 0; i < TR_MERGE_ROW_COUNT; i++) {
        char key[96];
        int idx = order[i];
        snprintf(key, sizeof key, "%s\"%d\":\"%s\"", i ? "," : "",
                 (int)k_merge_row_types[idx], hex[idx]);
        if (!append_str(buf, cap, &n, key))
            return 0;
    }
    if (!append_str(buf, cap, &n, "},\"row_types\":["))
        return 0;
    for (i = 0; i < TR_MERGE_ROW_COUNT; i++) {
        char item[16];
        snprintf(item, sizeof item, "%s%d", i ? "," : "",
                 (int)k_merge_row_types[i]);
        if (!append_str(buf, cap, &n, item))
            return 0;
    }
    if (!append_str(buf, cap, &n, "],\"rows\":{"))
        return 0;
    for (i = 0; i < TR_MERGE_ROW_COUNT; i++) {
        char key[32];
        int idx = order[i];
        int32_t type = k_merge_row_types[idx];
        snprintf(key, sizeof key, "%s\"%d\":[", i ? "," : "", (int)type);
        if (!append_str(buf, cap, &n, key))
            return 0;
        for (j = 0; j < TR_TILE_ID_COUNT; j++) {
            const char *bit = tr_tile_merges(type, j) ? "true" : "false";
            if (j && !append_str(buf, cap, &n, ","))
                return 0;
            if (!append_str(buf, cap, &n, bit))
                return 0;
        }
        if (!append_str(buf, cap, &n, "]"))
            return 0;
    }
    if (!append_str(buf, cap, &n,
                    "},\"schema_version\":1,\"tile_type_count\":693}\n"))
        return 0;
    *out_n = n;
    return 1;
}

static void test_tile_merge_rows(void)
{
    static const int32_t k_range[] = {-1, TR_TILE_ID_COUNT, 1000, 694, -2};
    uint8_t raw[TR_TILE_ID_COUNT];
    char hex[65];
    char dump[TR_DUMP_CAP];
    size_t dump_n = 0;
    int i, r;
    int32_t t;

    for (i = 0; i < TR_MERGE_ROW_COUNT; i++) {
        int32_t type = k_merge_row_types[i];
        if (!fill_row_bytes(type, raw)) {
            fprintf(stderr, "FAIL merge row %d not 0/1\n", (int)type);
            g_fails++;
            continue;
        }
        sha256_hex(raw, (size_t)TR_TILE_ID_COUNT, hex);
        if (strcmp(hex, k_row_sha256) != 0) {
            fprintf(stderr, "FAIL merge row hash type=%d got=%s\n", (int)type,
                    hex);
            g_fails++;
        }
    }
    check(!tr_tile_merges(-1, 0), "merge type -1 false");
    check(!tr_tile_merges(0, -1), "merge other -1 false");
    check(!tr_tile_merges(TR_TILE_ID_COUNT, 0), "merge type Count false");
    check(!tr_tile_merges(0, TR_TILE_ID_COUNT), "merge other Count false");
    check(!tr_tile_merges(1000, 53), "merge type 1000 false");
    check(!tr_tile_merges(53, 1000), "merge other 1000 false");
    check(!tr_tile_merges(-1, -1), "merge both -1 false");
    check(!tr_tile_merges(TR_TILE_ID_COUNT, TR_TILE_ID_COUNT),
          "merge both Count false");
    for (r = 0; r < 5; r++) {
        for (i = 0; i < TR_MERGE_ROW_COUNT; i++) {
            check(!tr_tile_merges(k_range[r], k_merge_row_types[i]),
                  "merge type range");
            check(!tr_tile_merges(k_merge_row_types[i], k_range[r]),
                  "merge other range");
        }
    }
    check(!tr_tile_merges(1, 0) && !tr_tile_merges(1, 53)
              && !tr_tile_merges(1, 692),
          "unobserved type 1 fail-closed");
    for (t = 0; t < TR_TILE_ID_COUNT; t++) {
        if (in_list(t, k_merge_row_types, TR_MERGE_ROW_COUNT))
            continue;
        if (tr_tile_merges(t, 0) || tr_tile_merges(t, 53)
            || tr_tile_merges(t, 396) || tr_tile_merges(t, 692)) {
            fprintf(stderr, "FAIL unobserved merge type=%d\n", (int)t);
            g_fails++;
            break;
        }
    }
    if (!build_oracle_row_dump(dump, sizeof dump, &dump_n)) {
        fprintf(stderr, "FAIL merge dump build\n");
        g_fails++;
        return;
    }
    sha256_hex((const uint8_t *)dump, dump_n, hex);
    if (strcmp(hex, k_dump_sha256) != 0) {
        fprintf(stderr, "FAIL merge dump sha256 got=%s\n", hex);
        g_fails++;
    }
    check(dump_n == 21287, "merge dump length");
}

static int write_oracle_row_dump(const char *path)
{
    char dump[TR_DUMP_CAP];
    size_t dump_n = 0;
    FILE *fp;
    size_t wrote;

    if (!build_oracle_row_dump(dump, sizeof dump, &dump_n))
        return 0;
    fp = fopen(path, "wb");
    if (!fp)
        return 0;
    wrote = fwrite(dump, 1, dump_n, fp);
    if (fclose(fp) != 0)
        return 0;
    return wrote == dump_n;
}

int main(int argc, char **argv)
{
    test_tile_id_count();
    test_stone_oracle_snapshot();
    test_ore_oracle_snapshot();
    test_can_clear_oracle_snapshot();
    test_tile_merge_rows();
    if (g_fails != 0) {
        fprintf(stderr, "FAIL worldgen_tile_rules %d checks\n", g_fails);
        return 1;
    }
    if (argc >= 2) {
        if (!write_oracle_row_dump(argv[1])) {
            fprintf(stderr, "FAIL write merge dump %s\n", argv[1]);
            return 1;
        }
    }
    printf("PASS worldgen_tile_rules\n");
    return 0;
}
