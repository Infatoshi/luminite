#define _POSIX_C_SOURCE 200809L
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "terraria/checkpoint.h"

#define B0   "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b000"
#define B1   "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b001"
#define B2P  "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b002"
#define B3P  "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b003"
#define B107 "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b107"
/* Scratch directory for the negative cases: a private mkdtemp per run, so
 * concurrent make test runs (other worktrees, the .asan build) do not race. */
static char g_neg[64];
#define NEG g_neg
#define ARENA_BYTES ((size_t)768 * 1024 * 1024)
#define PACKED_FIELD_COUNT (387 + 141 + 1 + 7 + 20 + 4)

static int g_fails;
static void *g_mem;
static tr_ck_arena_t g_arena;

static void check(int ok, const char *name)
{
    if (!ok) {
        fprintf(stderr, "FAIL %s\n", name);
        g_fails++;
    }
}

static int mkdir_p(const char *path)
{
    char tmp[4096];
    size_t i;
    size_t n = strlen(path);
    if (n >= sizeof(tmp)) return -1;
    memcpy(tmp, path, n + 1);
    for (i = 1; i < n; i++) {
        if (tmp[i] == '/') {
            tmp[i] = 0;
            if (mkdir(tmp, 0755) != 0 && errno != EEXIST) return -1;
            tmp[i] = '/';
        }
    }
    if (mkdir(tmp, 0755) != 0 && errno != EEXIST) return -1;
    return 0;
}

static int write_all(const char *path, const uint8_t *data, size_t n)
{
    FILE *f = fopen(path, "wb");
    if (!f) return -1;
    if (n > 0 && fwrite(data, 1, n, f) != n) {
        fclose(f);
        return -1;
    }
    fclose(f);
    return 0;
}

static int read_all(const char *path, uint8_t **out, size_t *n)
{
    FILE *f = fopen(path, "rb");
    long sz;
    uint8_t *buf;
    if (!f) return -1;
    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        return -1;
    }
    sz = ftell(f);
    if (sz < 0 || fseek(f, 0, SEEK_SET) != 0) {
        fclose(f);
        return -1;
    }
    buf = (uint8_t *)malloc((size_t)sz + 1u);
    if (!buf) {
        fclose(f);
        return -1;
    }
    if ((size_t)sz > 0 && fread(buf, 1, (size_t)sz, f) != (size_t)sz) {
        free(buf);
        fclose(f);
        return -1;
    }
    fclose(f);
    buf[sz] = 0;
    *out = buf;
    *n = (size_t)sz;
    return 0;
}

static uint32_t wr_u32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v & 0xffu);
    p[1] = (uint8_t)((v >> 8) & 0xffu);
    p[2] = (uint8_t)((v >> 16) & 0xffu);
    p[3] = (uint8_t)((v >> 24) & 0xffu);
    return 4;
}

static uint32_t rd_u32le(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static int32_t rd_i32le(const uint8_t *p)
{
    return (int32_t)rd_u32le(p);
}

typedef struct {
    char name[256];
    uint8_t *payload;
    size_t n;
} raw_field;

static int unpack_raw(const uint8_t *data, size_t n, raw_field **out, int *count)
{
    size_t o = 0;
    int32_t i, cnt;
    raw_field *fs;
    if (n < 12) return -1;
    if (rd_u32le(data) != TR_CK_SECTION_MAGIC) return -1;
    if (rd_u32le(data + 4) != 1) return -1;
    cnt = rd_i32le(data + 8);
    o = 12;
    if (cnt < 0) return -1;
    fs = (raw_field *)calloc((size_t)cnt, sizeof(raw_field));
    if (!fs) return -1;
    for (i = 0; i < cnt; i++) {
        int32_t ln;
        int32_t pn;
        if (o + 4 > n) {
            free(fs);
            return -1;
        }
        ln = rd_i32le(data + o);
        o += 4;
        if (ln < 0 || o + (size_t)ln > n || (size_t)ln >= sizeof(fs[i].name)) {
            free(fs);
            return -1;
        }
        memcpy(fs[i].name, data + o, (size_t)ln);
        fs[i].name[ln] = 0;
        o += (size_t)ln;
        if (o + 4 > n) {
            free(fs);
            return -1;
        }
        pn = rd_i32le(data + o);
        o += 4;
        if (pn < 0 || o + (size_t)pn > n) {
            free(fs);
            return -1;
        }
        fs[i].payload = (uint8_t *)malloc((size_t)pn);
        if (!fs[i].payload) {
            free(fs);
            return -1;
        }
        memcpy(fs[i].payload, data + o, (size_t)pn);
        fs[i].n = (size_t)pn;
        o += (size_t)pn;
    }
    if (o != n) {
        free(fs);
        return -1;
    }
    *out = fs;
    *count = (int)cnt;
    return 0;
}

static void free_fields(raw_field *fs, int n)
{
    int i;
    if (!fs) return;
    for (i = 0; i < n; i++) free(fs[i].payload);
    free(fs);
}

static int pack_raw(raw_field *fs, int count, uint8_t **out, size_t *n)
{
    size_t cap = 16;
    size_t o = 0;
    int i;
    uint8_t *buf;
    for (i = 0; i < count; i++)
        cap += 8 + strlen(fs[i].name) + fs[i].n;
    buf = (uint8_t *)malloc(cap);
    if (!buf) return -1;
    o += wr_u32(buf + o, TR_CK_SECTION_MAGIC);
    o += wr_u32(buf + o, 1);
    o += wr_u32(buf + o, (uint32_t)count);
    for (i = 0; i < count; i++) {
        size_t ln = strlen(fs[i].name);
        o += wr_u32(buf + o, (uint32_t)ln);
        memcpy(buf + o, fs[i].name, ln);
        o += ln;
        o += wr_u32(buf + o, (uint32_t)fs[i].n);
        memcpy(buf + o, fs[i].payload, fs[i].n);
        o += fs[i].n;
    }
    *out = buf;
    *n = o;
    return 0;
}

static int replace_hex(char *text, const char *oldh, const char *newh)
{
    char *hit = strstr(text, oldh);
    if (!hit) return -1;
    if (strstr(hit + 64, oldh)) return -2;
    memcpy(hit, newh, 64);
    return 0;
}

static void recompute_root(char *manifest)
{
    static const char *keys[8] = {
        "identity", "tiles", "world_globals", "generation_globals",
        "structures", "collections", "work", "random"
    };
    uint8_t cat[8 * 32];
    uint8_t root[32];
    char hex[65];
    char old[65];
    char *r;
    int i;
    for (i = 0; i < 8; i++) {
        char needle[80];
        char *hit;
        snprintf(needle, sizeof(needle), "\"%s\":\"", keys[i]);
        hit = strstr(manifest, needle);
        if (!hit) return;
        hit += strlen(needle);
        if (tr_ck_parse_hex32(hit, 64, cat + (size_t)i * 32) != 0) return;
    }
    tr_ck_sha256(cat, sizeof(cat), root);
    tr_ck_hex32(root, hex);
    r = strstr(manifest, "\"root\":\"");
    if (!r) return;
    r += 8;
    memcpy(old, r, 64);
    old[64] = 0;
    replace_hex(manifest, old, hex);
}

static int setup_clone(const char *src, const char *dst)
{
    static const char *files[] = {
        "identity.json",
        "world_globals.bin",
        "generation_globals.bin",
        "structures.bin",
        "collections.bin",
        "work.bin",
        "random.bin"
    };
    char from[8192], to[8192], sec[8192];
    int i;
    if (mkdir_p(dst) != 0) return -1;
    snprintf(sec, sizeof(sec), "%s/sections", dst);
    if (mkdir_p(sec) != 0) return -1;
    snprintf(from, sizeof(from), "%s/manifest.json", src);
    snprintf(to, sizeof(to), "%s/manifest.json", dst);
    unlink(to);
    if (symlink(from, to) != 0) return -1;
    for (i = 0; i < 7; i++) {
        snprintf(from, sizeof(from), "%s/sections/%s", src, files[i]);
        snprintf(to, sizeof(to), "%s/sections/%s", dst, files[i]);
        unlink(to);
        if (symlink(from, to) != 0) return -1;
    }
    return 0;
}

static int materialize(const char *dir, const char *rel)
{
    char path[8192], tmp[9000];
    uint8_t *data;
    size_t n;
    snprintf(path, sizeof(path), "%s/%s", dir, rel);
    if (read_all(path, &data, &n) != 0) return -1;
    snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    unlink(path);
    if (write_all(tmp, data, n) != 0) {
        free(data);
        return -1;
    }
    if (rename(tmp, path) != 0) {
        free(data);
        return -1;
    }
    free(data);
    return 0;
}

static int load_path(const char *path, tr_checkpoint_t *ck, char *err, size_t err_cap)
{
    tr_ck_arena_reset(&g_arena);
    memset(g_mem, 0, 1);
    return tr_checkpoint_load(path, &g_arena, ck, err, err_cap);
}

static void test_sha256(void)
{
    uint8_t d[32];
    char hex[65];
    tr_ck_sha256((const uint8_t *)"", 0, d);
    tr_ck_hex32(d, hex);
    check(strcmp(hex, "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855") == 0,
          "sha256 empty");
    tr_ck_sha256((const uint8_t *)"abc", 3, d);
    tr_ck_hex32(d, hex);
    check(strcmp(hex, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad") == 0,
          "sha256 abc");
}

static void test_boundary(const char *path, int want_boundary)
{
    tr_checkpoint_t ck;
    char err[512];
    int rc;
    int i;
    memset(&ck, 0, sizeof(ck));
    rc = load_path(path, &ck, err, sizeof(err));
    if (rc != TR_CK_OK) {
        fprintf(stderr, "FAIL load %s (%s): %s\n", path, tr_ck_strerror(rc), err);
        g_fails++;
        return;
    }
    check(ck.boundary == want_boundary, "boundary id");
    check(ck.schema_version == 1, "schema 1");
    check(ck.width == 4200 && ck.height == 1200, "small world dims");
    check(ck.chunk_count == 66 * 19, "1254 chunks");
    check(ck.field_count == PACKED_FIELD_COUNT, "generated packed field count");
    check(strcmp(ck.schema_sha256, tr_ck_schema_sha256_hex()) == 0, "schema hash pinned");
    check(strcmp(tr_ck_schema_sha256_hex(),
                 "f08cece4b32061b53fad735bbcd16b6f2809768fc5706a76ab483cdce6faf420") == 0,
          "hardened schema hash");
    check(ck.value_count > 0, "decoded values");
    check(ck.has_rng == 1, "rng extracted");
    check(ck.world.width == 4200 && ck.world.tile_type != NULL, "tile arrays");
    for (i = 0; i < TR_CK_SECTION_COUNT; i++) {
        uint8_t parsed[32];
        check(tr_ck_parse_hex32(ck.section_hex[i], 64, parsed) == 0, "section hex parse");
        check(memcmp(parsed, ck.section_digest[i], 32) == 0, "section hex matches");
    }
    {
        uint8_t root[32];
        tr_ck_parse_hex32(ck.root_hex, 64, root);
        check(memcmp(root, ck.root, 32) == 0, "root hex matches");
    }
    tr_checkpoint_release(&ck);
}

static int expect_fail(const char *path, int want)
{
    tr_checkpoint_t ck;
    char err[512];
    int rc;
    memset(&ck, 0, sizeof(ck));
    rc = load_path(path, &ck, err, sizeof(err));
    tr_checkpoint_release(&ck);
    if (rc != want) {
        fprintf(stderr, "FAIL %s expected %s got %s (%s)\n",
                path, tr_ck_strerror(want), tr_ck_strerror(rc), err);
        g_fails++;
        return 0;
    }
    return 1;
}

static void test_negatives(void)
{
    char dir[4096], path[8192];
    uint8_t *man;
    size_t man_n;
    uint8_t *sec;
    size_t sec_n;

    if (mkdir_p(NEG) != 0) {
        fprintf(stderr, "FAIL mkdir neg\n");
        g_fails++;
        return;
    }

    /* truncation */
    snprintf(dir, sizeof(dir), "%s/trunc", NEG);
    if (setup_clone(B0, dir) != 0 || materialize(dir, "sections/random.bin") != 0) {
        fprintf(stderr, "FAIL clone trunc\n");
        g_fails++;
    } else {
        char hex_old[65], hex_new[65];
        uint8_t d[32];
        snprintf(path, sizeof(path), "%s/sections/random.bin", dir);
        if (read_all(path, &sec, &sec_n) != 0 || sec_n < 20) {
            fprintf(stderr, "FAIL read random\n");
            g_fails++;
        } else {
            sec_n /= 2;
            write_all(path, sec, sec_n);
            tr_ck_sha256(sec, sec_n, d);
            tr_ck_hex32(d, hex_new);
            snprintf(path, sizeof(path), "%s/manifest.json", dir);
            unlink(path);
            snprintf(path, sizeof(path), "%s/manifest.json", B0);
            read_all(path, &man, &man_n);
            memcpy(hex_old, strstr((char *)man, "\"random\":\"") + 10, 64);
            hex_old[64] = 0;
            replace_hex((char *)man, hex_old, hex_new);
            recompute_root((char *)man);
            snprintf(path, sizeof(path), "%s/manifest.json", dir);
            write_all(path, man, strlen((char *)man));
            free(man);
            free(sec);
            check(expect_fail(dir, TR_CK_ERR_TRUNCATED), "truncation");
        }
    }

    /* bad hash */
    snprintf(dir, sizeof(dir), "%s/badhash", NEG);
    if (setup_clone(B0, dir) != 0 || materialize(dir, "sections/world_globals.bin") != 0) {
        fprintf(stderr, "FAIL clone badhash\n");
        g_fails++;
    } else {
        snprintf(path, sizeof(path), "%s/sections/world_globals.bin", dir);
        if (read_all(path, &sec, &sec_n) != 0) {
            g_fails++;
        } else {
            sec[sec_n / 2] ^= 0x01u;
            write_all(path, sec, sec_n);
            free(sec);
            check(expect_fail(dir, TR_CK_ERR_HASH), "bad hash");
        }
    }

    /* bad section order */
    snprintf(dir, sizeof(dir), "%s/order", NEG);
    if (setup_clone(B0, dir) != 0 || materialize(dir, "sections/random.bin") != 0) {
        fprintf(stderr, "FAIL clone order\n");
        g_fails++;
    } else {
        raw_field *fs;
        int n = 0;
        uint8_t *packed;
        size_t pn;
        snprintf(path, sizeof(path), "%s/sections/random.bin", dir);
        if (read_all(path, &sec, &sec_n) != 0 || unpack_raw(sec, sec_n, &fs, &n) != 0 || n < 2) {
            fprintf(stderr, "FAIL unpack random\n");
            g_fails++;
        } else {
            raw_field tmp = fs[0];
            char hex_old[65], hex_new[65];
            uint8_t d[32];
            fs[0] = fs[1];
            fs[1] = tmp;
            pack_raw(fs, n, &packed, &pn);
            write_all(path, packed, pn);
            tr_ck_sha256(packed, pn, d);
            tr_ck_hex32(d, hex_new);
            snprintf(path, sizeof(path), "%s/manifest.json", B0);
            read_all(path, &man, &man_n);
            memcpy(hex_old, strstr((char *)man, "\"random\":\"") + 10, 64);
            hex_old[64] = 0;
            replace_hex((char *)man, hex_old, hex_new);
            recompute_root((char *)man);
            snprintf(path, sizeof(path), "%s/manifest.json", dir);
            unlink(path);
            write_all(path, man, strlen((char *)man));
            free(man);
            free(packed);
            free(sec);
            free_fields(fs, n);
            {
                tr_checkpoint_t ck;
                char err[512];
                int rc;
                memset(&ck, 0, sizeof(ck));
                rc = load_path(dir, &ck, err, sizeof(err));
                tr_checkpoint_release(&ck);
                check(rc == TR_CK_ERR_ORDER || rc == TR_CK_ERR_NAME, "bad section order");
            }
        }
    }

    /* bad section name */
    snprintf(dir, sizeof(dir), "%s/name", NEG);
    if (setup_clone(B0, dir) != 0 || materialize(dir, "sections/random.bin") != 0) {
        fprintf(stderr, "FAIL clone name\n");
        g_fails++;
    } else {
        raw_field *fs;
        int n = 0;
        uint8_t *packed;
        size_t pn;
        snprintf(path, sizeof(path), "%s/sections/random.bin", dir);
        if (read_all(path, &sec, &sec_n) != 0 || unpack_raw(sec, sec_n, &fs, &n) != 0) {
            g_fails++;
        } else {
            char hex_old[65], hex_new[65];
            uint8_t d[32];
            memcpy(fs[0].name, "Main._randX", 12);
            pack_raw(fs, n, &packed, &pn);
            write_all(path, packed, pn);
            tr_ck_sha256(packed, pn, d);
            tr_ck_hex32(d, hex_new);
            snprintf(path, sizeof(path), "%s/manifest.json", B0);
            read_all(path, &man, &man_n);
            memcpy(hex_old, strstr((char *)man, "\"random\":\"") + 10, 64);
            hex_old[64] = 0;
            replace_hex((char *)man, hex_old, hex_new);
            recompute_root((char *)man);
            snprintf(path, sizeof(path), "%s/manifest.json", dir);
            unlink(path);
            write_all(path, man, strlen((char *)man));
            free(man);
            free(packed);
            free(sec);
            free_fields(fs, n);
            {
                tr_checkpoint_t ck;
                char err[512];
                int rc;
                memset(&ck, 0, sizeof(ck));
                rc = load_path(dir, &ck, err, sizeof(err));
                tr_checkpoint_release(&ck);
                check(rc == TR_CK_ERR_NAME || rc == TR_CK_ERR_ORDER
                      || rc == TR_CK_ERR_UNKNOWN, "bad section name");
            }
        }
    }

    /* bad chunk extent */
    snprintf(dir, sizeof(dir), "%s/extent", NEG);
    if (setup_clone(B0, dir) != 0) {
        fprintf(stderr, "FAIL clone extent\n");
        g_fails++;
    } else {
        char *hit;
        snprintf(path, sizeof(path), "%s/manifest.json", B0);
        read_all(path, &man, &man_n);
        hit = strstr((char *)man, "\"x\":4160,\"y\":1152,\"width\":40,\"height\":48");
        if (!hit) {
            fprintf(stderr, "FAIL find last chunk\n");
            g_fails++;
        } else {
            memcpy(hit, "\"x\":4160,\"y\":1152,\"width\":41,\"height\":48", 40);
            snprintf(path, sizeof(path), "%s/manifest.json", dir);
            unlink(path);
            write_all(path, man, man_n);
            check(expect_fail(dir, TR_CK_ERR_CHUNK), "bad chunk extent");
        }
        free(man);
    }

    /* unknown field */
    snprintf(dir, sizeof(dir), "%s/unknown", NEG);
    if (setup_clone(B0, dir) != 0) {
        fprintf(stderr, "FAIL clone unknown\n");
        g_fails++;
    } else {
        snprintf(path, sizeof(path), "%s/manifest.json", B0);
        read_all(path, &man, &man_n);
        {
            char *extra = (char *)malloc(man_n + 32);
            memcpy(extra, man, man_n);
            extra[man_n - 1] = 0;
            strcat(extra, ",\"extra\":1}");
            snprintf(path, sizeof(path), "%s/manifest.json", dir);
            unlink(path);
            write_all(path, (uint8_t *)extra, strlen(extra));
            free(extra);
        }
        free(man);
        {
            tr_checkpoint_t ck;
            char err[512];
            int rc;
            memset(&ck, 0, sizeof(ck));
            rc = load_path(dir, &ck, err, sizeof(err));
            tr_checkpoint_release(&ck);
            check(rc == TR_CK_ERR_UNKNOWN || rc == TR_CK_ERR_JSON, "unknown field");
        }
    }

    /* unknown tag */
    snprintf(dir, sizeof(dir), "%s/kind", NEG);
    if (setup_clone(B0, dir) != 0 || materialize(dir, "sections/random.bin") != 0) {
        fprintf(stderr, "FAIL clone kind\n");
        g_fails++;
    } else {
        raw_field *fs;
        int n = 0;
        uint8_t *packed;
        size_t pn;
        snprintf(path, sizeof(path), "%s/sections/random.bin", dir);
        if (read_all(path, &sec, &sec_n) != 0 || unpack_raw(sec, sec_n, &fs, &n) != 0) {
            g_fails++;
        } else {
            char hex_old[65], hex_new[65];
            uint8_t d[32];
            fs[3].payload[0] = 99;
            pack_raw(fs, n, &packed, &pn);
            write_all(path, packed, pn);
            tr_ck_sha256(packed, pn, d);
            tr_ck_hex32(d, hex_new);
            snprintf(path, sizeof(path), "%s/manifest.json", B0);
            read_all(path, &man, &man_n);
            memcpy(hex_old, strstr((char *)man, "\"random\":\"") + 10, 64);
            hex_old[64] = 0;
            replace_hex((char *)man, hex_old, hex_new);
            recompute_root((char *)man);
            snprintf(path, sizeof(path), "%s/manifest.json", dir);
            unlink(path);
            write_all(path, man, strlen((char *)man));
            free(man);
            free(packed);
            free(sec);
            free_fields(fs, n);
            check(expect_fail(dir, TR_CK_ERR_KIND), "unknown tag");
        }
    }
}

static int write_mutated_manifest(const char *dir, uint8_t *man)
{
    char path[8192];
    snprintf(path, sizeof(path), "%s/manifest.json", dir);
    unlink(path);
    return write_all(path, man, strlen((char *)man));
}

static uint8_t *read_b0_manifest(size_t *n)
{
    uint8_t *man = NULL;
    char path[8192];
    snprintf(path, sizeof(path), "%s/manifest.json", B0);
    if (read_all(path, &man, n) != 0) return NULL;
    return man;
}

static void test_schema_hash_negatives(void)
{
    char dir[4096];
    uint8_t *man;
    size_t man_n;
    const char *pinned = tr_ck_schema_sha256_hex();

    snprintf(dir, sizeof(dir), "%s/schema_missing", NEG);
    if (setup_clone(B0, dir) != 0) {
        fprintf(stderr, "FAIL clone schema_missing\n");
        g_fails++;
        return;
    }
    man = read_b0_manifest(&man_n);
    if (!man) { g_fails++; return; }
    {
        char *hit = strstr((char *)man, "\"schema_sha256\":\"");
        char *end;
        if (!hit) {
            fprintf(stderr, "FAIL find schema_sha256\n");
            g_fails++;
            free(man);
            return;
        }
        end = hit + strlen("\"schema_sha256\":\"") + 64 + 2;
        memmove(hit, end, strlen(end) + 1);
        write_mutated_manifest(dir, man);
        {
            tr_checkpoint_t ck;
            char err[512];
            int rc;
            memset(&ck, 0, sizeof(ck));
            rc = load_path(dir, &ck, err, sizeof(err));
            tr_checkpoint_release(&ck);
            check(rc == TR_CK_ERR_SCHEMA || rc == TR_CK_ERR_JSON, "missing schema_sha256");
        }
    }
    free(man);

    snprintf(dir, sizeof(dir), "%s/schema_badhex", NEG);
    setup_clone(B0, dir);
    man = read_b0_manifest(&man_n);
    {
        char *hit = strstr((char *)man, "\"schema_sha256\":\"");
        if (hit)
            memcpy(hit + strlen("\"schema_sha256\":\""),
                   "gggggggggggggggggggggggggggggggggggggggggggggggggggggggggggggggg", 64);
        write_mutated_manifest(dir, man);
        check(expect_fail(dir, TR_CK_ERR_SCHEMA), "malformed schema_sha256");
    }
    free(man);

    snprintf(dir, sizeof(dir), "%s/schema_mismatch", NEG);
    setup_clone(B0, dir);
    man = read_b0_manifest(&man_n);
    {
        char flipped[65];
        memcpy(flipped, pinned, 64);
        flipped[0] = (char)(flipped[0] == '9' ? '8' : '9');
        flipped[64] = 0;
        {
            char *hit = strstr((char *)man, "\"schema_sha256\":\"");
            if (hit)
                memcpy(hit + strlen("\"schema_sha256\":\""), flipped, 64);
        }
        write_mutated_manifest(dir, man);
        check(expect_fail(dir, TR_CK_ERR_HASH), "different schema_sha256");
    }
    free(man);
}

static void test_nested_layout_ready(void)
{
    check(tr_ck_nested_layouts_ready() == 1, "format-2 nested layouts ready");
    check(tr_ck_nested_layout_blocker() == NULL, "no nested layout blocker");
}

static void test_arena_bounds(void)
{
    uint8_t memory[16];
    tr_ck_arena_t arena;
    check(tr_ck_arena_init(&arena, memory, sizeof(memory)) == TR_CK_OK,
          "arena bound init");
    check(tr_ck_test_arena_alloc(&arena, sizeof(memory), 1) == TR_CK_OK,
          "arena exact cap");
    check(tr_ck_test_arena_alloc(&arena, 1, 1) == TR_CK_ERR_ARENA,
          "arena cap exceeded");
    tr_ck_arena_reset(&arena);
    arena.used = SIZE_MAX - 3u;
    arena.cap = SIZE_MAX;
    check(tr_ck_test_arena_alloc(&arena, 1, 8) == TR_CK_ERR_ARENA,
          "arena alignment overflow");
}

static raw_field *raw_named(raw_field *fs, int n, const char *name)
{
    int i;
    for (i = 0; i < n; i++) {
        if (strcmp(fs[i].name, name) == 0) return &fs[i];
    }
    return NULL;
}

static raw_field *raw_kind(raw_field *fs, int n, uint8_t kind)
{
    int i;
    for (i = 0; i < n; i++) {
        if (fs[i].n >= 5 && fs[i].payload[0] == kind) return &fs[i];
    }
    return NULL;
}

static int payload_replace(raw_field *f, size_t off, size_t old_n,
                           const uint8_t *replacement, size_t replacement_n)
{
    uint8_t *p;
    size_t new_n;
    if (off > f->n || old_n > f->n - off) return -1;
    if (replacement_n > SIZE_MAX - (f->n - old_n)) return -1;
    new_n = f->n - old_n + replacement_n;
    p = (uint8_t *)malloc(new_n);
    if (!p) return -1;
    memcpy(p, f->payload, off);
    memcpy(p + off, replacement, replacement_n);
    memcpy(p + off + replacement_n, f->payload + off + old_n,
           f->n - off - old_n);
    free(f->payload);
    f->payload = p;
    f->n = new_n;
    return 0;
}

static int payload_string_replace(raw_field *f, size_t len_off, const char *s)
{
    int32_t old_len;
    size_t new_len = strlen(s);
    if (len_off > f->n || f->n - len_off < 4) return -1;
    old_len = rd_i32le(f->payload + len_off);
    if (old_len < 0 || (size_t)old_len > f->n - len_off - 4) return -1;
    if (new_len > UINT32_MAX) return -1;
    if (payload_replace(f, len_off + 4, (size_t)old_len,
                        (const uint8_t *)s, new_len) != 0)
        return -1;
    wr_u32(f->payload + len_off, (uint32_t)new_len);
    return 0;
}

static int object_offsets(const raw_field *f, size_t *count_off,
                          size_t *first_name_off, size_t *first_value_off,
                          size_t *second_name_off)
{
    int32_t n;
    size_t o;
    uint8_t kind;
    if (f->n < 9 || f->payload[0] != TR_CK_KIND_OBJECT) return -1;
    n = rd_i32le(f->payload + 1);
    if (n < 0 || (size_t)n > f->n - 5) return -1;
    o = 5 + (size_t)n;
    if (f->n - o < 4) return -1;
    *count_off = o;
    o += 4;
    *first_name_off = o;
    if (f->n - o < 4) return -1;
    n = rd_i32le(f->payload + o);
    if (n < 0 || (size_t)n > f->n - o - 4) return -1;
    o += 4 + (size_t)n;
    *first_value_off = o;
    if (o >= f->n) return -1;
    kind = f->payload[o++];
    if (kind == TR_CK_KIND_STRING) {
        if (f->n - o < 4) return -1;
        n = rd_i32le(f->payload + o);
        o += 4;
        if (n >= 0) {
            if ((size_t)n > f->n - o) return -1;
            o += (size_t)n;
        } else if (n != -1) {
            return -1;
        }
    } else if (kind != TR_CK_KIND_NULL) {
        return -1;
    }
    *second_name_off = o;
    return f->n - o >= 4 ? 0 : -1;
}

typedef int (*section_mutator)(raw_field *, int);

static void run_section_mutation(const char *case_name, const char *section_file,
                                 const char *manifest_key, int want,
                                 section_mutator mutate)
{
    char dir[4096];
    char path[8192];
    char needle[96];
    char old_hex[65];
    char new_hex[65];
    uint8_t digest[32];
    uint8_t *section = NULL;
    uint8_t *packed = NULL;
    uint8_t *manifest = NULL;
    size_t section_n = 0;
    size_t packed_n = 0;
    size_t manifest_n = 0;
    raw_field *fs = NULL;
    int field_count = 0;
    int ok = 0;
    snprintf(dir, sizeof(dir), "%s/%s", NEG, case_name);
    if (setup_clone(B0, dir) != 0) goto done;
    snprintf(path, sizeof(path), "sections/%s", section_file);
    if (materialize(dir, path) != 0) goto done;
    snprintf(path, sizeof(path), "%s/sections/%s", dir, section_file);
    if (read_all(path, &section, &section_n) != 0
        || unpack_raw(section, section_n, &fs, &field_count) != 0
        || mutate(fs, field_count) != 0
        || pack_raw(fs, field_count, &packed, &packed_n) != 0
        || write_all(path, packed, packed_n) != 0)
        goto done;
    tr_ck_sha256(packed, packed_n, digest);
    tr_ck_hex32(digest, new_hex);
    manifest = read_b0_manifest(&manifest_n);
    if (!manifest) goto done;
    snprintf(needle, sizeof(needle), "\"%s\":\"", manifest_key);
    {
        char *hit = strstr((char *)manifest, needle);
        if (!hit) goto done;
        memcpy(old_hex, hit + strlen(needle), 64);
        old_hex[64] = 0;
    }
    if (replace_hex((char *)manifest, old_hex, new_hex) != 0) goto done;
    recompute_root((char *)manifest);
    if (write_mutated_manifest(dir, manifest) != 0) goto done;
    check(expect_fail(dir, want), case_name);
    ok = 1;
done:
    if (!ok) {
        fprintf(stderr, "FAIL prepare %s\n", case_name);
        g_fails++;
    }
    free(manifest);
    free(packed);
    free(section);
    free_fields(fs, field_count);
}

static raw_field *world_file_field(raw_field *fs, int n)
{
    return raw_named(fs, n, "Main.ActiveWorldFileData");
}

static int mutate_unknown_wire(raw_field *fs, int n)
{
    raw_field *f = world_file_field(fs, n);
    return f ? payload_string_replace(f, 1, "Terraria.IO.NoSuchType") : -1;
}

static int mutate_wrong_known_wire(raw_field *fs, int n)
{
    raw_field *f = world_file_field(fs, n);
    return f ? payload_string_replace(f, 1, "Terraria.Item") : -1;
}

static int mutate_forged_wire(raw_field *fs, int n)
{
    raw_field *f = world_file_field(fs, n);
    return f ? payload_string_replace(f, 1, "Terraria.IO.WorldFileData,anything") : -1;
}

static int mutate_null_object_wire(raw_field *fs, int n)
{
    raw_field *f = world_file_field(fs, n);
    if (!f || f->n < 5) return -1;
    wr_u32(f->payload + 1, UINT32_MAX);
    return 0;
}

static int mutate_unknown_nested(raw_field *fs, int n)
{
    raw_field *f = world_file_field(fs, n);
    size_t count_off, first_name, first_value, second_name;
    if (!f || object_offsets(f, &count_off, &first_name, &first_value, &second_name) != 0)
        return -1;
    return payload_string_replace(f, first_name, "Namo");
}

static int mutate_reordered_nested(raw_field *fs, int n)
{
    raw_field *f = world_file_field(fs, n);
    size_t count_off, first_name, first_value, second_name;
    if (!f || object_offsets(f, &count_off, &first_name, &first_value, &second_name) != 0)
        return -1;
    return payload_string_replace(f, first_name, "_isCloudSave");
}

static int mutate_duplicate_nested(raw_field *fs, int n)
{
    raw_field *f = world_file_field(fs, n);
    size_t count_off, first_name, first_value, second_name;
    if (!f || object_offsets(f, &count_off, &first_name, &first_value, &second_name) != 0)
        return -1;
    return payload_string_replace(f, second_name, "Name");
}

static int mutate_missing_nested(raw_field *fs, int n)
{
    raw_field *f = world_file_field(fs, n);
    size_t count_off, first_name, first_value, second_name;
    if (!f || object_offsets(f, &count_off, &first_name, &first_value, &second_name) != 0)
        return -1;
    wr_u32(f->payload + count_off, 20);
    return 0;
}

static int mutate_wrong_nested_kind(raw_field *fs, int n)
{
    raw_field *f = world_file_field(fs, n);
    size_t count_off, first_name, first_value, second_name;
    if (!f || object_offsets(f, &count_off, &first_name, &first_value, &second_name) != 0)
        return -1;
    f->payload[first_value] = TR_CK_KIND_I32;
    return 0;
}

static int mutate_trailing_value(raw_field *fs, int n)
{
    raw_field *f = world_file_field(fs, n);
    const uint8_t byte = 0;
    return f ? payload_replace(f, f->n, 0, &byte, 1) : -1;
}

static int mutate_null_seq_wire(raw_field *fs, int n)
{
    raw_field *f = raw_kind(fs, n, TR_CK_KIND_ARRAY);
    if (!f) f = raw_kind(fs, n, TR_CK_KIND_LIST);
    if (!f || f->n < 5) return -1;
    wr_u32(f->payload + 1, UINT32_MAX);
    return 0;
}

static int mutate_null_dict_wire(raw_field *fs, int n)
{
    raw_field *f = raw_kind(fs, n, TR_CK_KIND_DICT);
    if (!f || f->n < 5) return -1;
    wr_u32(f->payload + 1, UINT32_MAX);
    return 0;
}

static void test_schema_layout_negatives(void)
{
    run_section_mutation("object_unknown_type", "world_globals.bin", "world_globals",
                         TR_CK_ERR_UNKNOWN, mutate_unknown_wire);
    run_section_mutation("object_wrong_known_type", "world_globals.bin", "world_globals",
                         TR_CK_ERR_SCHEMA, mutate_wrong_known_wire);
    run_section_mutation("object_forged_suffix", "world_globals.bin", "world_globals",
                         TR_CK_ERR_UNKNOWN, mutate_forged_wire);
    run_section_mutation("object_null_wire", "world_globals.bin", "world_globals",
                         TR_CK_ERR_UNKNOWN, mutate_null_object_wire);
    run_section_mutation("nested_unknown_name", "world_globals.bin", "world_globals",
                         TR_CK_ERR_UNKNOWN, mutate_unknown_nested);
    run_section_mutation("nested_reordered", "world_globals.bin", "world_globals",
                         TR_CK_ERR_ORDER, mutate_reordered_nested);
    run_section_mutation("nested_duplicate", "world_globals.bin", "world_globals",
                         TR_CK_ERR_NAME, mutate_duplicate_nested);
    run_section_mutation("nested_missing", "world_globals.bin", "world_globals",
                         TR_CK_ERR_NAME, mutate_missing_nested);
    run_section_mutation("nested_wrong_kind", "world_globals.bin", "world_globals",
                         TR_CK_ERR_KIND, mutate_wrong_nested_kind);
    run_section_mutation("value_trailing_bytes", "world_globals.bin", "world_globals",
                         TR_CK_ERR_SCHEMA, mutate_trailing_value);
    run_section_mutation("sequence_null_wire", "world_globals.bin", "world_globals",
                         TR_CK_ERR_SCHEMA, mutate_null_seq_wire);
    run_section_mutation("dict_null_wire", "world_globals.bin", "world_globals",
                         TR_CK_ERR_SCHEMA, mutate_null_dict_wire);
}

static int put_u8(uint8_t *buf, size_t cap, size_t *o, uint8_t v)
{
    if (*o >= cap) return -1;
    buf[(*o)++] = v;
    return 0;
}

static int put_u32(uint8_t *buf, size_t cap, size_t *o, uint32_t v)
{
    if (*o > cap || cap - *o < 4) return -1;
    *o += wr_u32(buf + *o, v);
    return 0;
}

static int put_string(uint8_t *buf, size_t cap, size_t *o, const char *s)
{
    size_t n = strlen(s);
    if (n > UINT32_MAX || put_u32(buf, cap, o, (uint32_t)n) != 0
        || *o > cap || n > cap - *o)
        return -1;
    memcpy(buf + *o, s, n);
    *o += n;
    return 0;
}

static int decode_synthetic(const uint8_t *buf, size_t n, int kind, const char *clr)
{
    char err[512];
    tr_ck_arena_reset(&g_arena);
    return tr_ck_test_decode_value(buf, n, &g_arena, kind, clr, err, sizeof(err));
}

static void test_recursive_clr_validation(void)
{
    static const char dict_clr[] =
        "System.Collections.Generic.Dictionary`2[[System.Int32, System.Private.CoreLib, Version=8.0.0.0, Culture=neutral, PublicKeyToken=7cec85d7bea7798e],[System.String, System.Private.CoreLib, Version=8.0.0.0, Culture=neutral, PublicKeyToken=7cec85d7bea7798e]]";
    static const char list_clr[] =
        "System.Collections.Generic.List`1[[System.String, System.Private.CoreLib, Version=8.0.0.0, Culture=neutral, PublicKeyToken=7cec85d7bea7798e]]";
    static const char object_dict_clr[] =
        "System.Collections.Generic.Dictionary`2[[System.Int32, System.Private.CoreLib, Version=8.0.0.0, Culture=neutral, PublicKeyToken=7cec85d7bea7798e],[Terraria.DataStructures.GameModeData, tModLoader, Version=1.4.4.9, Culture=neutral, PublicKeyToken=null]]";
    static const char tuple_clr[] =
        "System.Tuple`2[[System.Int32, System.Private.CoreLib, Version=8.0.0.0, Culture=neutral, PublicKeyToken=7cec85d7bea7798e],[System.String, System.Private.CoreLib, Version=8.0.0.0, Culture=neutral, PublicKeyToken=7cec85d7bea7798e]], System.Private.CoreLib, Version=8.0.0.0, Culture=neutral, PublicKeyToken=7cec85d7bea7798e";
    static const char enum_clr[] =
        "Terraria.GameContent.Tile_Entities.TELogicSensor+LogicCheckType";
    uint8_t buf[2048];
    size_t o;

    o = 0;
    check(put_u8(buf, sizeof(buf), &o, TR_CK_KIND_DICT) == 0
          && put_string(buf, sizeof(buf), &o, dict_clr) == 0
          && put_u32(buf, sizeof(buf), &o, 1) == 0
          && put_u8(buf, sizeof(buf), &o, TR_CK_KIND_I32) == 0
          && put_u32(buf, sizeof(buf), &o, 7) == 0
          && put_u8(buf, sizeof(buf), &o, TR_CK_KIND_STRING) == 0
          && put_string(buf, sizeof(buf), &o, "seven") == 0,
          "build assembly-qualified dictionary");
    check(decode_synthetic(buf, o, TR_CK_KIND_DICT, dict_clr) == TR_CK_OK,
          "assembly-qualified dictionary args");
    wr_u32(buf + 1, UINT32_MAX);
    check(decode_synthetic(buf, o, TR_CK_KIND_DICT, dict_clr) == TR_CK_ERR_SCHEMA,
          "dictionary null wire type");

    o = 0;
    check(put_u8(buf, sizeof(buf), &o, TR_CK_KIND_DICT) == 0
          && put_string(buf, sizeof(buf), &o, object_dict_clr) == 0
          && put_u32(buf, sizeof(buf), &o, 1) == 0
          && put_u8(buf, sizeof(buf), &o, TR_CK_KIND_I32) == 0
          && put_u32(buf, sizeof(buf), &o, 1) == 0
          && put_u8(buf, sizeof(buf), &o, TR_CK_KIND_OBJECT) == 0
          && put_string(buf, sizeof(buf), &o, "Terraria.DataStructures.GameModeData") == 0
          && put_u32(buf, sizeof(buf), &o, 0) == 0,
          "build dictionary with assembly-qualified object arg");
    check(decode_synthetic(buf, o, TR_CK_KIND_DICT, object_dict_clr) == TR_CK_OK,
          "assembly-qualified object generic arg");

    o = 0;
    check(put_u8(buf, sizeof(buf), &o, TR_CK_KIND_LIST) == 0
          && put_string(buf, sizeof(buf), &o, list_clr) == 0
          && put_u32(buf, sizeof(buf), &o, 1) == 0
          && put_u8(buf, sizeof(buf), &o, TR_CK_KIND_STRING) == 0
          && put_string(buf, sizeof(buf), &o, "value") == 0,
          "build assembly-qualified list");
    check(decode_synthetic(buf, o, TR_CK_KIND_LIST, list_clr) == TR_CK_OK,
          "assembly-qualified list arg");
    wr_u32(buf + 1, UINT32_MAX);
    check(decode_synthetic(buf, o, TR_CK_KIND_LIST, list_clr) == TR_CK_ERR_SCHEMA,
          "sequence null wire type");

    o = 0;
    check(put_u8(buf, sizeof(buf), &o, TR_CK_KIND_TUPLE2) == 0
          && put_string(buf, sizeof(buf), &o, tuple_clr) == 0
          && put_u8(buf, sizeof(buf), &o, TR_CK_KIND_I32) == 0
          && put_u32(buf, sizeof(buf), &o, 9) == 0
          && put_u8(buf, sizeof(buf), &o, TR_CK_KIND_STRING) == 0
          && put_string(buf, sizeof(buf), &o, "nine") == 0,
          "build assembly-qualified tuple");
    check(decode_synthetic(buf, o, TR_CK_KIND_TUPLE2, tuple_clr) == TR_CK_OK,
          "assembly-qualified tuple args");
    buf[5] = (uint8_t)'X';
    check(decode_synthetic(buf, o, TR_CK_KIND_TUPLE2, tuple_clr) == TR_CK_ERR_SCHEMA,
          "tuple wire type mismatch");

    o = 0;
    check(put_u8(buf, sizeof(buf), &o, TR_CK_KIND_ENUM) == 0
          && put_string(buf, sizeof(buf), &o, enum_clr) == 0
          && put_u32(buf, sizeof(buf), &o, 1) == 0,
          "build enum");
    check(decode_synthetic(buf, o, TR_CK_KIND_ENUM, enum_clr) == TR_CK_OK,
          "enum wire type matches");
    buf[5] = (uint8_t)'X';
    check(decode_synthetic(buf, o, TR_CK_KIND_ENUM, enum_clr) == TR_CK_ERR_SCHEMA,
          "enum wire type mismatch");
}

int main(void)
{
    snprintf(g_neg, sizeof(g_neg), "/tmp/luminite-checkpoint-neg-XXXXXX");
    if (!mkdtemp(g_neg)) {
        fprintf(stderr, "FAIL mkdtemp %s errno=%d\n", g_neg, errno);
        return 1;
    }
    g_mem = malloc(ARENA_BYTES);
    if (!g_mem) {
        fprintf(stderr, "FAIL arena malloc\n");
        return 1;
    }
    if (tr_ck_arena_init(&g_arena, g_mem, ARENA_BYTES) != TR_CK_OK) {
        fprintf(stderr, "FAIL arena init\n");
        return 1;
    }
    test_sha256();
    test_boundary(B0, 0);
    test_boundary(B1, 1);
    test_boundary(B2P, 2);
    test_boundary(B3P, 3);
    test_boundary(B107, 107);
    test_negatives();
    test_schema_hash_negatives();
    test_nested_layout_ready();
    test_arena_bounds();
    test_schema_layout_negatives();
    test_recursive_clr_validation();
    free(g_mem);
    {
        char cmd[96];
        snprintf(cmd, sizeof(cmd), "rm -rf '%s'", g_neg);
        if (system(cmd) != 0)
            fprintf(stderr, "warning: could not remove %s\n", g_neg);
    }
    return g_fails ? 1 : 0;
}
