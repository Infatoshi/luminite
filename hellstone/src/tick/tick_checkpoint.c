#define _POSIX_C_SOURCE 200809L
#define _DEFAULT_SOURCE /* madvise, MADV_HUGEPAGE */

#include "terraria/tick_checkpoint.h"
#include "terraria/tick_profile.h"

#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include <zstd.h>

enum { TR_TICK_MAX_DEPTH = 64 };
enum { TR_TICK_MAX_ARRAY = 16 * 1024 * 1024 };
enum { TR_TICK_KIND_SLOT = 30 };

enum {
    PACK_POOL_NONE = -1,
    PACK_POOL_PLAYER = 0,
    PACK_POOL_NPC = 1,
    PACK_POOL_PROJ = 2,
    PACK_POOL_ITEM = 3
};

static void (*g_col_shift_hook)(void);

void tr_tick_set_col_shift_hook(void (*fn)(void))
{
    g_col_shift_hook = fn;
}

static void col_before_shift(void)
{
    if (g_col_shift_hook)
        g_col_shift_hook();
}

static const char *const k_section_names[TR_CK_SECTION_COUNT] = {
    "identity",
    "tiles",
    "world_globals",
    "generation_globals",
    "structures",
    "collections",
    "work",
    "random"
};

static const char *const k_bin_names[TR_TICK_BIN_SECTION_COUNT] = {
    "world_globals",
    "generation_globals",
    "structures",
    "collections",
    "work",
    "random"
};

static const char *const k_bin_files[TR_TICK_BIN_SECTION_COUNT] = {
    "world_globals.bin",
    "generation_globals.bin",
    "structures.bin",
    "collections.bin",
    "work.bin",
    "random.bin"
};

static const char *const k_manifest_keys[] = {
    "schema_version", "format_version", "operation", "schema_sha256",
    "chunk_store", "identity", "digests", "tiles"
};

static const char *const k_digest_keys[] = {
    "root", "identity", "tiles", "world_globals", "generation_globals",
    "structures", "collections", "work", "random"
};

static const char *const k_tiles_keys[] = {
    "width", "height", "chunk_size", "chunk_count_x", "chunk_count_y", "chunks"
};

static const char *const k_chunk_keys[] = { "x", "y", "width", "height", "sha256" };

static const char *const k_identity_keys[] = {
    "format_version", "schema_sha256", "oracle_binary_sha256", "tick_source_sha256",
    "locale", "calendar_date", "dedicated_server", "net_mode", "max_tiles_x",
    "max_tiles_y", "game_mode", "requested_seed", "worldgen_checkpoint", "loadout"
};

typedef struct {
    tr_ck_arena_t *arena;
    char *err;
    size_t err_cap;
    int err_code;
    size_t *value_count;
} ck_ctx;

typedef struct {
    const uint8_t *p;
    size_t n;
    size_t o;
    ck_ctx *ctx;
} bin_t;

typedef struct {
    uint8_t *p;
    size_t n;
    size_t o;
    ck_ctx *ctx;
} bout_t;

typedef struct {
    const uint8_t *p;
    size_t n;
    size_t o;
    ck_ctx *ctx;
    int depth;
} json_in;

void tr_tick_checkpoint_init(tr_tick_checkpoint_t *ck)
{
    if (!ck) return;
    memset(ck, 0, sizeof(*ck));
}

tr_ck_field_t *tr_tick_ck_bin_field(tr_tick_checkpoint_t *ck, int32_t sec, const char *name)
{
    tr_ck_section_t *s;
    int32_t i, k;
    if (!ck || !name || sec < 0 || sec >= TR_TICK_BIN_SECTION_COUNT)
        return NULL;
    s = &ck->bin_section[sec];
    for (k = 0; k < ck->bin_memo_n; k++) {
        if (ck->bin_memo[k].name != name || ck->bin_memo[k].sec != sec)
            continue;
        i = ck->bin_memo[k].idx;
        if (i < 0)
            return NULL;
        if (i < s->field_count && s->fields[i].name)
            return &s->fields[i];
        break;
    }
    for (i = 0; i < s->field_count; i++)
        if (s->fields[i].name && strcmp(s->fields[i].name, name) == 0)
            break;
    if (k == ck->bin_memo_n && ck->bin_memo_n < (int32_t)(sizeof(ck->bin_memo) / sizeof(ck->bin_memo[0]))) {
        ck->bin_memo[k].name = name;
        ck->bin_memo[k].sec = sec;
        ck->bin_memo[k].idx = i < s->field_count ? i : -1;
        ck->bin_memo_n++;
    }
    return i < s->field_count ? &s->fields[i] : NULL;
}

void tr_tick_checkpoint_release(tr_tick_checkpoint_t *ck)
{
    int i;
    if (!ck) return;
    if (ck->world_owned) {
        tr_world_free(&ck->world);
        ck->world_owned = 0;
    }
    free(ck->pack_retain);
    ck->pack_retain = NULL;
    ck->pack_retain_n = 0;
    ck->pack_retain_cap = 0;
    ck->pack_retain_ready = 0;
    for (i = 0; i < 16; i++) {
        free(ck->col_slot_off[i]);
        free(ck->col_slot_len[i]);
        free(ck->log_slot_touched[i]);
        ck->col_slot_off[i] = NULL;
        ck->col_slot_len[i] = NULL;
        ck->log_slot_touched[i] = NULL;
        ck->col_nslots[i] = 0;
        ck->col_pool[i] = -1;
    }
    ck->col_idx_ready = 0;
    ck->col_nfields = 0;
    free(ck->pack_scratch);
    ck->pack_scratch = NULL;
    ck->pack_scratch_n = 0;
    free(ck->col_sha_mids);
    ck->col_sha_mids = NULL;
    ck->col_sha_nmid = 0;
    ck->col_sha_ready_n = 0;
    ck->col_digest_valid = 0;
}

size_t tr_tick_entity_index(int32_t slot, int32_t count)
{
    if (slot < 0 || slot >= count) return SIZE_MAX;
    return (size_t)slot * (size_t)TR_TICK_ENV_CAPACITY;
}

/* Process-wide by design: a monotonic epoch, unique per load. */
static uint64_t s_chunk_gen_epoch;

void tr_tick_mark_tile_dirty(tr_tick_checkpoint_t *ck, int32_t x, int32_t y)
{
    int32_t cx;
    int32_t cy;
    int32_t idx;
    int32_t cs;

    if (!ck || !ck->chunk_dirty || ck->chunk_count <= 0)
        return;
    cs = ck->chunk_size;
    if (cs <= 0)
        cs = TR_CK_CHUNK_SIZE;
    if (x < 0 || y < 0 || x >= ck->width || y >= ck->height)
        return;
    cx = x / cs;
    cy = y / cs;
    if (cx < 0 || cy < 0 || cx >= ck->chunk_count_x || cy >= ck->chunk_count_y)
        return;
    idx = cx * ck->chunk_count_y + cy;
    if (idx < 0 || idx >= ck->chunk_count)
        return;
    if (ck->chunk_gen)
        ck->chunk_gen[idx] = ++ck->chunk_gen_clock;
    if (!ck->chunk_dirty[idx]) {
        ck->chunk_dirty[idx] = 1;
        ck->chunk_dirty_any = 1;
    }
}

int tr_tick_checkpoint_refresh_dirty_tiles(tr_tick_checkpoint_t *ck)
{
    static uint8_t chunk_buf[(size_t)TR_CK_CHUNK_SIZE * (size_t)TR_CK_CHUNK_SIZE
                             * (size_t)TR_CK_TILE_BYTES];
    int32_t i;

    if (!ck || !ck->world_owned || !ck->chunks || ck->chunk_count <= 0
        || !ck->world.tile_type || !ck->chunk_digest_cat || !ck->chunk_dirty)
        return TR_CK_OK;
    if (!ck->chunk_dirty_any)
        return TR_CK_OK;
    for (i = 0; i < ck->chunk_count; i++) {
        tr_ck_chunk_t *ch;
        int32_t x;
        int32_t y;
        size_t o = 0;
        size_t want;
        if (!ck->chunk_dirty[i])
            continue;
        tprof_count(TPROF_DIRTY_CHUNKS, 1);
        ch = &ck->chunks[i];
        want = (size_t)ch->width * (size_t)ch->height
            * (size_t)TR_CK_TILE_BYTES;
        if (want > sizeof(chunk_buf))
            return TR_CK_ERR_CHUNK;
        for (x = 0; x < ch->width; x++) {
            for (y = 0; y < ch->height; y++) {
                size_t id = tr_tile_id(&ck->world, ch->x + x, ch->y + y);
                tr_tile_encode(&ck->world, id, chunk_buf + o);
                o += (size_t)TR_TILE_RECORD_BYTES;
            }
        }
        if (o != want)
            return TR_CK_ERR_CHUNK;
        tr_ck_sha256(chunk_buf, o, ch->digest);
        tr_ck_hex32(ch->digest, ch->digest_hex);
        memcpy(ck->chunk_digest_cat + (size_t)i * (size_t)TR_CK_DIGEST_LEN,
               ch->digest, TR_CK_DIGEST_LEN);
    }
    memset(ck->chunk_dirty, 0, (size_t)ck->chunk_count);
    ck->chunk_dirty_any = 0;
    return TR_CK_OK;
}

/* MADV_HUGEPAGE on a freshly allocated region: THP sits in madvise mode on
 * the build host, and the load's 264 MB section buffers otherwise fault in
 * 4 kB pages (385k minor faults per replay). Page-aligned inside, best
 * effort - a kernel without THP keeps small pages and the bytes are the
 * same either way. */
static void buf_huge(const void *p, size_t n)
{
    uintptr_t a = ((uintptr_t)p + 0x1fffff) & ~(uintptr_t)0x1fffff;
    uintptr_t e = ((uintptr_t)p + n) & ~(uintptr_t)0x1fffff;
    if (e > a) (void)madvise((void *)a, e - a, MADV_HUGEPAGE);
}

static int fail(ck_ctx *ctx, int code, const char *fmt, ...)
{
    if (ctx->err_code != TR_CK_OK) return ctx->err_code;
    ctx->err_code = code;
    if (ctx->err && ctx->err_cap > 0) {
        va_list ap;
        va_start(ap, fmt);
        vsnprintf(ctx->err, ctx->err_cap, fmt, ap);
        va_end(ap);
    }
    return code;
}

/* Bump allocation with an atomic reserve so decode threads can share one
 * arena (parallel entity-array decode); the serial path pays one atomic
 * add per allocation. The reserved range is aligned inside the block, so
 * any align works. On exhaustion the whole load aborts, so no rollback. */
static void *arena_alloc(ck_ctx *ctx, size_t n, size_t align)
{
    size_t mask;
    size_t want;
    size_t old;
    if (ctx->err_code != TR_CK_OK) return NULL;
    if (n == 0) return ctx->arena->base;
    if (align < 1) align = 1;
    mask = align - 1;
    if (n > SIZE_MAX - mask) {
        fail(ctx, TR_CK_ERR_ARENA, "load arena alignment overflow");
        return NULL;
    }
    want = n + mask;
    old = __atomic_fetch_add(&ctx->arena->used, want, __ATOMIC_RELAXED);
    if (old > ctx->arena->cap || want > ctx->arena->cap - old) {
        fail(ctx, TR_CK_ERR_ARENA, "load arena exhausted (used %zu need %zu cap %zu)",
             old, want, ctx->arena->cap);
        return NULL;
    }
    return ctx->arena->base + ((old + mask) & ~mask);
}

static char *arena_str(ck_ctx *ctx, const uint8_t *p, int32_t n)
{
    char *s;
    if (n < 0) return NULL;
    s = (char *)arena_alloc(ctx, (size_t)n + 1u, 1);
    if (!s) return NULL;
    if (n > 0) memcpy(s, p, (size_t)n);
    s[n] = 0;
    return s;
}

/* TICK_VERIFY_CACHE=DIR (sweeps set it): a section file whose SHA-256
 * matched its manifest digest leaves a stamp DIR/<hash of path> holding
 * "size mtime_ns ino digest path"; a later load whose file stat matches the
 * stamp and whose manifest names the same digest skips re-hashing (the
 * 264 MB collections section of every input, once per run). Any change to
 * the file's size, mtime or inode, or a different manifest digest, hashes
 * again. */
static int verify_stamp_path(const char *path, char *out, size_t cap)
{
    const char *dir = getenv("TICK_VERIFY_CACHE");
    uint64_t h = 1469598103934665603ull;
    const char *p;
    if (!dir || !dir[0])
        return -1;
    for (p = path; *p; p++) {
        h ^= (uint8_t)*p;
        h *= 1099511628211ull;
    }
    return snprintf(out, cap, "%s/%016llx", dir, (unsigned long long)h) < (int)cap ? 0 : -1;
}

static void verify_stamp_line(const char *path, const struct stat *st, const uint8_t *digest,
                              char *line, size_t cap)
{
    char hex[2 * TR_CK_DIGEST_LEN + 1];
    int i;
    for (i = 0; i < TR_CK_DIGEST_LEN; i++)
        snprintf(hex + 2 * i, 3, "%02x", digest[i]);
    snprintf(line, cap, "%lld %lld.%09ld %llu %s %s\n", (long long)st->st_size,
             (long long)st->st_mtim.tv_sec, (long)st->st_mtim.tv_nsec,
             (unsigned long long)st->st_ino, hex, path);
}

/* 1 when the stamp SP records PATH's current stat against DIGEST. */
static int verify_stamp_ok_at(const char *sp, const char *path, const uint8_t *digest)
{
    char want[4600];
    char have[4600];
    struct stat st;
    FILE *f;
    size_t n;
    if (stat(path, &st) != 0)
        return 0;
    verify_stamp_line(path, &st, digest, want, sizeof(want));
    f = fopen(sp, "rb");
    if (!f)
        return 0;
    n = fread(have, 1, sizeof(have) - 1, f);
    fclose(f);
    have[n] = 0;
    return strcmp(have, want) == 0;
}

/* 1 when PATH carries a stamp for DIGEST at its current stat. */
static int verify_stamp_ok(const char *path, const uint8_t *digest)
{
    char sp[4096];
    if (verify_stamp_path(path, sp, sizeof(sp)) != 0)
        return 0;
    return verify_stamp_ok_at(sp, path, digest);
}

static void verify_stamp_write_at(const char *sp, const char *path, const uint8_t *digest)
{
    char tmp[4200];
    char line[4600];
    struct stat st;
    FILE *f;
    if (stat(path, &st) != 0)
        return;
    verify_stamp_line(path, &st, digest, line, sizeof(line));
    snprintf(tmp, sizeof(tmp), "%s.%ld", sp, (long)getpid());
    f = fopen(tmp, "wb");
    if (!f)
        return;
    fputs(line, f);
    fclose(f);
    if (rename(tmp, sp) != 0)
        remove(tmp);
}

static void verify_stamp_write(const char *path, const uint8_t *digest)
{
    char sp[4096];
    if (verify_stamp_path(path, sp, sizeof(sp)) != 0)
        return;
    verify_stamp_write_at(sp, path, digest);
}

/* The chunk store is content-addressed (store/<digest hex>) and immutable,
 * so a stamp written by THIS binary proves the file hashed to its digest
 * and its tiles round-tripped. The loader binary's stat rides in the stamp
 * name: a rebuild misses, re-verifies and rewrites (other lanes' binaries
 * get their own stamps instead of thrashing one file). */
static int chunk_stamp_path(const char *path, char *out, size_t cap)
{
    struct stat est;
    uint64_t h = 1469598103934665603ull;
    const char *dir = getenv("TICK_VERIFY_CACHE");
    const char *p;
    if (!dir || !dir[0] || stat("/proc/self/exe", &est) != 0)
        return -1;
    for (p = path; *p; p++) {
        h ^= (uint8_t)*p;
        h *= 1099511628211ull;
    }
    return snprintf(out, cap, "%s/%016llx-%lld.%09ld-%llu", dir,
                    (unsigned long long)h, (long long)est.st_mtim.tv_sec,
                    (long)est.st_mtim.tv_nsec, (unsigned long long)est.st_size)
           < (int)cap ? 0 : -1;
}

static int chunk_stamp_ok(const char *path, const uint8_t *digest)
{
    char sp[4200];
    if (chunk_stamp_path(path, sp, sizeof(sp)) != 0)
        return 0;
    return verify_stamp_ok_at(sp, path, digest);
}

static void chunk_stamp_write(const char *path, const uint8_t *digest)
{
    char sp[4200];
    if (chunk_stamp_path(path, sp, sizeof(sp)) != 0)
        return;
    verify_stamp_write_at(sp, path, digest);
}

/* The collections .zst is ~113 KB but decompresses to 264 MB, and a
 * segment resume reloads the same snapshot from every run that resumes
 * from it. After a decompress the payload is stored under
 * $TICK_VERIFY_CACHE/colcache/<sha256 of the .zst bytes> and later loads
 * mmap it MAP_PRIVATE instead of decompressing. Keyed by the compressed
 * bytes' digest, so the directory is content-addressed and shared safely
 * by every build and worktree (unlike the binary-keyed stamps above).
 * The stamp records the cache file's stat; a missing or stale stamp, a
 * size mismatch or a mapping failure all fall back to the plain
 * decompress (fail closed). Cache files are immutable once renamed into
 * place; the oldest files are unlinked to keep the directory under
 * TICK_COLCACHE_GB (default 20, 0 disables the cap). Storing is skipped
 * on a snapshot's first load (no prior stamp for the .zst means nothing
 * has been seen to re-load it yet), so per-run unique checkpoints never
 * pay the write. */
static int colcache_dir(char *out, size_t cap)
{
    const char *dir = getenv("TICK_VERIFY_CACHE");
    if (!dir || !dir[0])
        return -1;
    return snprintf(out, cap, "%s/colcache", dir) < (int)cap ? 0 : -1;
}

/* Fill DIR/PATH/STAMP for the cache entry keyed by the already-known
 * DIGEST; 0 when the cache is usable. TAG namespaces the file layout:
 * "s1" entries carry one trailing zero sentinel byte, so entries written
 * by older builds (plain payload, no sentinel) never match. */
static int colcache_key_digest_tag(const uint8_t digest[TR_CK_DIGEST_LEN],
                                   const char *tag,
                                   char *dir, size_t dcap,
                                   char *path, size_t pcap, char *sp, size_t scap)
{
    char hex[2 * TR_CK_DIGEST_LEN + 1];
    int i;
    if (colcache_dir(dir, dcap) != 0)
        return -1;
    for (i = 0; i < TR_CK_DIGEST_LEN; i++)
        snprintf(hex + 2 * i, 3, "%02x", digest[i]);
    if (snprintf(path, pcap, "%s/%s-%s", dir, tag, hex) >= (int)pcap
        || snprintf(sp, scap, "%s.stamp", path) >= (int)scap)
        return -1;
    return 0;
}

static int colcache_key_digest(const uint8_t digest[TR_CK_DIGEST_LEN],
                               char *dir, size_t dcap,
                               char *path, size_t pcap, char *sp, size_t scap)
{
    return colcache_key_digest_tag(digest, "s1", dir, dcap, path, pcap, sp, scap);
}

/* Fill DIR/PATH/STAMP and DIGEST for the cache entry of the compressed
 * bytes CBUF/CN; 0 when the cache is usable. Its file layout is the
 * plain payload (no sentinel), namespaced under "z1". */
static int colcache_key(const uint8_t *cbuf, size_t cn, char *dir, size_t dcap,
                        char *path, size_t pcap, char *sp, size_t scap,
                        uint8_t digest[TR_CK_DIGEST_LEN])
{
    tr_ck_sha256(cbuf, cn, digest);
    return colcache_key_digest_tag(digest, "z1", dir, dcap, path, pcap, sp, scap);
}

/* 1 when a verify stamp already exists for PATH from any prior load:
 * the file was hashed before, by this or another build, so the snapshot
 * it belongs to is known to be re-loaded. The cache only stores payloads
 * for such snapshots; a checkpoint no other run resumes from never pays
 * the 264 MB write. */
static int any_stamp_exists(const char *path)
{
    char sp[4096];
    struct stat st;
    if (verify_stamp_path(path, sp, sizeof(sp)) != 0)
        return 0;
    return stat(sp, &st) == 0;
}

/* MAP_PRIVATE view of the cached decompressed payload for the compressed
 * bytes CBUF/CN, or NULL on any miss. EXPECT is the frame's decompressed
 * size; a cache file of any other size is ignored. */
static uint8_t *colcache_map(const uint8_t *cbuf, size_t cn, size_t expect)
{
    char dir[4096], path[4200], sp[4200];
    uint8_t digest[TR_CK_DIGEST_LEN];
    struct stat st;
    uint8_t *map;
    int fd;
    if (colcache_key(cbuf, cn, dir, sizeof(dir), path, sizeof(path), sp,
                     sizeof(sp), digest) != 0)
        return NULL;
    if (stat(path, &st) != 0 || !S_ISREG(st.st_mode)
        || st.st_size != (off_t)expect || !verify_stamp_ok_at(sp, path, digest))
        return NULL;
    fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0)
        return NULL;
    map = (uint8_t *)mmap(NULL, expect, PROT_READ | PROT_WRITE, MAP_PRIVATE, fd, 0);
    close(fd);
    if (map == MAP_FAILED)
        return NULL;
    return map;
}

/* Unlink the oldest cache files until the directory fits the byte cap
 * (TICK_COLCACHE_GB, default 20; 0 or a negative value disables the
 * cap). KEEP is exempt (the file just stored). */
struct colcache_ent {
    const char *name;
    long long mtime;
    long long size;
};

static int colcache_cmp(const void *a, const void *b)
{
    const struct colcache_ent *x = (const struct colcache_ent *)a;
    const struct colcache_ent *y = (const struct colcache_ent *)b;
    if (x->mtime != y->mtime)
        return x->mtime < y->mtime ? -1 : 1;
    return strcmp(x->name, y->name);
}

static void colcache_evict(const char *keep)
{
    char dir[4096];
    const char *gb = getenv("TICK_COLCACHE_GB");
    long long cap = 20, total = 0;
    struct dirent **list;
    struct colcache_ent *ents;
    int n, i;
    if (colcache_dir(dir, sizeof(dir)) != 0)
        return;
    if (gb && gb[0]) {
        cap = (long long)atoll(gb);
        if (cap <= 0)
            return;
    }
    cap *= 1024ll * 1024ll * 1024ll;
    n = scandir(dir, &list, NULL, alphasort);
    if (n <= 0)
        return;
    ents = (struct colcache_ent *)malloc((size_t)n * sizeof(*ents));
    if (!ents) {
        while (n-- > 0) free(list[n]);
        free(list);
        return;
    }
    for (i = 0; i < n; i++) {
        char path[4200];
        struct stat st;
        ents[i].name = NULL;
        if (snprintf(path, sizeof(path), "%s/%s", dir, list[i]->d_name) < (int)sizeof(path)
            && stat(path, &st) == 0 && S_ISREG(st.st_mode)) {
            ents[i].name = list[i]->d_name;
            ents[i].mtime = (long long)st.st_mtim.tv_sec;
            ents[i].size = (long long)st.st_size;
            total += ents[i].size;
        }
    }
    /* A concurrent server can unlink a cache file between scandir and the
     * stat above; those entries keep a NULL name. Compact them out so the
     * comparator below only ever compares stat'ed entries. */
    {
        int w = 0;
        for (i = 0; i < n; i++) {
            if (ents[i].name)
                ents[w++] = ents[i];
        }
        n = w;
    }
    qsort(ents, (size_t)n, sizeof(*ents), colcache_cmp);
    for (i = 0; i < n && total > cap; i++) {
        char path[4200];
        if (!ents[i].name || strcmp(ents[i].name, keep) == 0)
            continue;
        snprintf(path, sizeof(path), "%s/%s", dir, ents[i].name);
        if (unlink(path) == 0)
            total -= ents[i].size;
    }
    for (i = 0; i < n; i++)
        free(list[i]);
    free(list);
    free(ents);
}

/* Store the decompressed payload for the compressed bytes CBUF/CN and
 * stamp it. Best effort: any failure leaves the next load on the
 * decompress path. */
static void colcache_store(const uint8_t *cbuf, size_t cn, const uint8_t *payload,
                           size_t len)
{
    char dir[4096], path[4200], sp[4200], tmp[4200];
    uint8_t digest[TR_CK_DIGEST_LEN];
    struct stat st;
    FILE *f;
    if (colcache_key(cbuf, cn, dir, sizeof(dir), path, sizeof(path), sp,
                     sizeof(sp), digest) != 0)
        return;
    if (mkdir(dir, 0777) != 0 && errno != EEXIST)
        return;
    if (stat(path, &st) == 0 && st.st_size == (off_t)len) {
        verify_stamp_write_at(sp, path, digest);
        return;
    }
    snprintf(tmp, sizeof(tmp), "%.4096s.tmp.%ld", path, (long)getpid());
    f = fopen(tmp, "wb");
    if (!f)
        return;
    if (fwrite(payload, 1, len, f) != len || fclose(f) != 0) {
        remove(tmp);
        return;
    }
    if (rename(tmp, path) != 0) {
        remove(tmp);
        return;
    }
    verify_stamp_write_at(sp, path, digest);
    colcache_evict(strrchr(path, '/') + 1);
}

/* MAP_PRIVATE view of the cached payload for an already-known expected
 * DIGEST (the manifest's section digest), or NULL on any miss. There is
 * no frame size to expect on this path: the stamp pins the cache file's
 * stat, and the stamp is validated against the expected digest, so a
 * validating stamp proves the payload hashes to it (fail closed to the
 * plain read otherwise). The file carries one trailing zero sentinel
 * byte after the payload; entries without it (legacy layout) miss. */
static uint8_t *colcache_map_digest(const uint8_t digest[TR_CK_DIGEST_LEN],
                                    size_t *len)
{
    char dir[4096], path[4200], sp[4200];
    struct stat st;
    uint8_t *map;
    int fd;
    if (colcache_key_digest(digest, dir, sizeof(dir), path, sizeof(path), sp,
                            sizeof(sp)) != 0)
        return NULL;
    if (stat(path, &st) != 0 || !S_ISREG(st.st_mode) || st.st_size < 1
        || !verify_stamp_ok_at(sp, path, digest))
        return NULL;
    fd = open(path, O_RDONLY | O_CLOEXEC);
    if (fd < 0)
        return NULL;
    map = (uint8_t *)mmap(NULL, (size_t)st.st_size, PROT_READ | PROT_WRITE,
                          MAP_PRIVATE, fd, 0);
    close(fd);
    if (map == MAP_FAILED)
        return NULL;
    if (map[st.st_size - 1] != 0) {
        /* Legacy file without the sentinel byte: fail closed to a miss
         * rather than hand out a payload whose size reads one short. */
        munmap(map, (size_t)st.st_size);
        return NULL;
    }
    *len = (size_t)st.st_size - 1u;
    return map;
}

/* Store the payload under an already-verified section DIGEST (no re-hash
 * of the 264 MB here). Same best-effort contract as colcache_store. The
 * file is the payload plus one trailing zero sentinel byte (see
 * colcache_map_digest); a legacy sentinel-less file is overwritten. */
static void colcache_store_digest(const uint8_t digest[TR_CK_DIGEST_LEN],
                                  const uint8_t *payload, size_t len)
{
    char dir[4096], path[4200], sp[4200], tmp[4200];
    struct stat st;
    FILE *f;
    if (colcache_key_digest(digest, dir, sizeof(dir), path, sizeof(path), sp,
                            sizeof(sp)) != 0)
        return;
    if (mkdir(dir, 0777) != 0 && errno != EEXIST)
        return;
    if (stat(path, &st) == 0 && st.st_size == (off_t)len + 1) {
        verify_stamp_write_at(sp, path, digest);
        return;
    }
    snprintf(tmp, sizeof(tmp), "%.4096s.tmp.%ld", path, (long)getpid());
    f = fopen(tmp, "wb");
    if (!f)
        return;
    if (fwrite(payload, 1, len, f) != len || fputc(0, f) == EOF || fclose(f) != 0) {
        remove(tmp);
        return;
    }
    if (rename(tmp, path) != 0) {
        remove(tmp);
        return;
    }
    verify_stamp_write_at(sp, path, digest);
    colcache_evict(strrchr(path, '/') + 1);
}

/* A packed reference copy (scripts/ref-pack.sh) keeps each section as
 * PATH.zst; the plain file wins when both exist. Decompressed in process
 * with libzstd; the recordings were packed by the zstd CLI with --long=31,
 * so the decoder window limit is raised to match. */
/* The decompressed collections payload stashed by read_file_zst so
 * collections_retain_init can adopt it instead of copying the 264 MB
 * section again (the load-arena copy stays pristine for the lazy slot
 * ranges). Consumed by retain_init, freed at the start of each load. */
static uint8_t *g_col_adopt;
static size_t g_col_adopt_n;
static size_t g_col_adopt_cap;

/* Kept-alive MAP_PRIVATE colcache view serving the collections section
 * bytes for this load: sec->bytes and the lazy player payload point into
 * it for the checkpoint's lifetime, so the 264 MB arena copy is skipped.
 * Munmapped at the start of the next load, the same contract as
 * g_col_adopt. The mapping is file-backed and clean pages are evictable,
 * so unlike an anonymous copy it shrinks under memory pressure. */
static uint8_t *g_col_mmap;
static size_t g_col_mmap_n;

static int read_file_zst(ck_ctx *ctx, const char *path, const uint8_t **out, size_t *len,
                         int adopt)
{
    char zpath[4096];
    uint8_t inbuf[1 << 16];
    FILE *f;
    ZSTD_DCtx *d;
    size_t cap = 1u << 20, n = 0, got, last = 0;
    uint8_t *tmp, *buf;
    int started = 0;
    if (snprintf(zpath, sizeof(zpath), "%s.zst", path) >= (int)sizeof(zpath))
        return fail(ctx, TR_CK_ERR_IO, "path too long %s", path);
    f = fopen(zpath, "rb");
    if (!f) return fail(ctx, TR_CK_ERR_IO, "cannot open %s", path);
    d = ZSTD_createDCtx();
    if (!d) {
        fclose(f);
        return fail(ctx, TR_CK_ERR_IO, "cannot run zstd for %s", zpath);
    }
    ZSTD_DCtx_setParameter(d, ZSTD_d_windowLogMax, 31);
    /* The collections .zst is ~112 KB but decompresses to 264 MB: the
     * streaming loop's doubling realloc recopies the payload ~2x on the
     * way out. The frame header carries the exact size, so read the file
     * whole and decompress one shot into a right-sized buffer instead;
     * the streaming loop stays for frames without a content size. */
    if (fseek(f, 0, SEEK_END) == 0) {
        long fsz = ftell(f);
        size_t cn;
        unsigned long long fs;
        uint8_t *cbuf;
        if (fsz < 0 || fseek(f, 0, SEEK_SET) != 0) {
            ZSTD_freeDCtx(d);
            fclose(f);
            return fail(ctx, TR_CK_ERR_IO, "seek failed %s", zpath);
        }
        cn = (size_t)fsz;
        cbuf = (uint8_t *)malloc(cn ? cn : 1);
        if (!cbuf) {
            ZSTD_freeDCtx(d);
            fclose(f);
            return fail(ctx, TR_CK_ERR_IO, "out of memory reading %s", zpath);
        }
        if (fread(cbuf, 1, cn, f) != cn) {
            free(cbuf);
            ZSTD_freeDCtx(d);
            fclose(f);
            return fail(ctx, TR_CK_ERR_IO, "short read on %s", zpath);
        }
        fclose(f);
        fs = ZSTD_getFrameContentSize(cbuf, cn);
        if (fs != ZSTD_CONTENTSIZE_ERROR && fs != ZSTD_CONTENTSIZE_UNKNOWN
            && fs <= 0x7fffffffull) {
            size_t want = (size_t)fs + 1u;
            if (adopt) want += (size_t)32 * 1024u * 1024u;
            tmp = (uint8_t *)malloc(want);
            if (!tmp) {
                free(cbuf);
                ZSTD_freeDCtx(d);
                return fail(ctx, TR_CK_ERR_IO, "out of memory reading %s", zpath);
            }
            buf_huge(tmp, want);
            if (adopt) {
                /* The collections payload: serve a previous decompress
                 * from the content-addressed cache when one is stored,
                 * otherwise decompress and (when this snapshot was
                 * loaded before) store it for the next load. */
                uint8_t *cmap = colcache_map(cbuf, cn, (size_t)fs);
                if (cmap) {
                    memcpy(tmp, cmap, (size_t)fs);
                    munmap(cmap, (size_t)fs);
                    n = (size_t)fs;
                } else {
                    n = ZSTD_decompressDCtx(d, tmp, fs, cbuf, cn);
                    if (!ZSTD_isError(n) && n == (size_t)fs && any_stamp_exists(zpath))
                        colcache_store(cbuf, cn, tmp, (size_t)fs);
                }
            } else {
                n = ZSTD_decompressDCtx(d, tmp, fs, cbuf, cn);
            }
            free(cbuf);
            ZSTD_freeDCtx(d);
            if (ZSTD_isError(n) || n != (size_t)fs) {
                free(tmp);
                return fail(ctx, TR_CK_ERR_IO, "zstd failed on %s", zpath);
            }
            if (adopt) {
                /* Right-sized for collections_retain_init up front: it
                 * grows by 32 MiB for splice headroom and keeps the
                 * section bytes out of a second full copy. On failure
                 * the plain copy below still runs and retain_init
                 * memcpys as before. */
                g_col_adopt = tmp;
                g_col_adopt_n = n;
                g_col_adopt_cap = want;
            }
            buf = (uint8_t *)arena_alloc(ctx, n + 1u, 1);
            if (!buf) {
                free(tmp);
                return ctx->err_code;
            }
            buf_huge(buf, n + 1u);
            memcpy(buf, tmp, n);
            if (g_col_adopt != tmp)
                free(tmp);
            buf[n] = 0;
            *out = buf;
            *len = n;
            return TR_CK_OK;
        }
        /* No usable content size: rewind and take the streaming path. */
        f = fopen(zpath, "rb");
        free(cbuf);
        if (!f) return fail(ctx, TR_CK_ERR_IO, "cannot open %s", zpath);
    }
    tmp = (uint8_t *)malloc(cap);
    if (!tmp) {
        ZSTD_freeDCtx(d);
        fclose(f);
        return fail(ctx, TR_CK_ERR_IO, "out of memory reading %s", zpath);
    }
    buf_huge(tmp, cap);
    while ((got = fread(inbuf, 1, sizeof(inbuf), f)) > 0) {
        ZSTD_inBuffer in = {inbuf, got, 0};
        while (in.pos < in.size) {
            ZSTD_outBuffer o = {tmp + n, cap - n, 0};
            last = ZSTD_decompressStream(d, &o, &in);
            started = 1;
            n += o.pos;
            if (ZSTD_isError(last)) {
                free(tmp);
                ZSTD_freeDCtx(d);
                fclose(f);
                return fail(ctx, TR_CK_ERR_IO, "zstd failed on %s", zpath);
            }
            if (n == cap) {
                uint8_t *g = (uint8_t *)realloc(tmp, cap * 2u);
                if (!g) {
                    free(tmp);
                    ZSTD_freeDCtx(d);
                    fclose(f);
                    return fail(ctx, TR_CK_ERR_IO, "out of memory reading %s", zpath);
                }
                tmp = g;
                cap *= 2u;
            }
        }
    }
    ZSTD_freeDCtx(d);
    if (ferror(f) || !started || last != 0) {
        free(tmp);
        fclose(f);
        return fail(ctx, TR_CK_ERR_IO, "zstd failed on %s", zpath);
    }
    fclose(f);
    if (adopt) {
        /* Hand the malloc'd buffer to collections_retain_init: it grows
         * by 32 MiB for splice headroom and keeps the section bytes out
         * of a second full copy. On failure the plain copy below still
         * runs and retain_init memcpys as before. */
        uint8_t *g = (uint8_t *)realloc(tmp, n + 1u + (size_t)32 * 1024u * 1024u);
        if (g) {
            tmp = g;
            g_col_adopt = tmp;
            g_col_adopt_n = n;
            g_col_adopt_cap = n + 1u + (size_t)32 * 1024u * 1024u;
        }
    }
    buf = (uint8_t *)arena_alloc(ctx, n + 1u, 1);
    if (!buf) {
        free(tmp);
        return ctx->err_code;
    }
    memcpy(buf, tmp, n);
    if (g_col_adopt != tmp)
        free(tmp);
    buf[n] = 0;
    *out = buf;
    *len = n;
    return TR_CK_OK;
}

static int read_file(ck_ctx *ctx, const char *path, const uint8_t **out, size_t *len,
                     int adopt)
{
    FILE *f;
    long sz;
    size_t n;
    uint8_t *buf;
    f = fopen(path, "rb");
    if (!f) return read_file_zst(ctx, path, out, len, adopt);
    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        return fail(ctx, TR_CK_ERR_IO, "seek failed %s", path);
    }
    sz = ftell(f);
    if (sz < 0) {
        fclose(f);
        return fail(ctx, TR_CK_ERR_IO, "size failed %s", path);
    }
    if (fseek(f, 0, SEEK_SET) != 0) {
        fclose(f);
        return fail(ctx, TR_CK_ERR_IO, "rewind failed %s", path);
    }
    n = (size_t)sz;
    buf = (uint8_t *)arena_alloc(ctx, n + 1u, 1);
    if (!buf) {
        fclose(f);
        return ctx->err_code;
    }
    if (n > 0 && fread(buf, 1, n, f) != n) {
        fclose(f);
        return fail(ctx, TR_CK_ERR_IO, "read failed %s", path);
    }
    fclose(f);
    buf[n] = 0;
    *out = buf;
    *len = n;
    return TR_CK_OK;
}

static int parent_dir(const char *path, char *out, size_t cap)
{
    size_t n = strlen(path);
    while (n > 0 && path[n - 1] == '/') n--;
    while (n > 0 && path[n - 1] != '/') n--;
    if (n == 0 || n >= cap) return -1;
    memcpy(out, path, n);
    if (n > 1 && out[n - 1] == '/') n--;
    out[n] = 0;
    return 0;
}

static int join_path(char *dst, size_t cap, const char *a, const char *b)
{
    int n = snprintf(dst, cap, "%s/%s", a, b);
    if (n < 0 || (size_t)n >= cap) return -1;
    return 0;
}

static int is_abs(const char *p)
{
    return p && p[0] == '/';
}

static int digest_eq(const uint8_t a[32], const uint8_t b[32])
{
    return memcmp(a, b, 32) == 0;
}

static int section_wanted(uint32_t mask, const uint8_t *skip, int sec,
                          const uint8_t have[TR_CK_DIGEST_LEN])
{
    if (sec < 0 || sec >= TR_CK_SECTION_COUNT) return 0;
    if ((mask & TR_TICK_MASK_BIT(sec)) == 0) return 0;
    if (skip && digest_eq(skip + (size_t)sec * (size_t)TR_CK_DIGEST_LEN, have)) return 0;
    return 1;
}

static int need(bin_t *b, size_t n)
{
    /* No sticky err_code check here: fail() keeps the first error, and no
     * read advances o past n, so the recorded error is identical without
     * the per-read ctx chase; post-error decode output is discarded. */
    if (n > b->n - b->o)
        return fail(b->ctx, TR_CK_ERR_TRUNCATED, "checkpoint truncated at offset %zu", b->o);
    return TR_CK_OK;
}

static uint8_t rd_u8(bin_t *b)
{
    if (need(b, 1) != TR_CK_OK) return 0;
    return b->p[b->o++];
}

static uint16_t rd_u16(bin_t *b)
{
    uint16_t v;
    if (need(b, 2) != TR_CK_OK) return 0;
    v = (uint16_t)((uint16_t)b->p[b->o] | ((uint16_t)b->p[b->o + 1] << 8));
    b->o += 2;
    return v;
}

static uint32_t rd_u32(bin_t *b)
{
    uint32_t v;
    if (need(b, 4) != TR_CK_OK) return 0;
    v = (uint32_t)b->p[b->o]
      | ((uint32_t)b->p[b->o + 1] << 8)
      | ((uint32_t)b->p[b->o + 2] << 16)
      | ((uint32_t)b->p[b->o + 3] << 24);
    b->o += 4;
    return v;
}

static int32_t rd_i32(bin_t *b)
{
    return (int32_t)rd_u32(b);
}

static uint64_t rd_u64(bin_t *b)
{
    uint32_t lo = rd_u32(b);
    uint32_t hi = rd_u32(b);
    return (uint64_t)lo | ((uint64_t)hi << 32);
}

static int64_t rd_i64(bin_t *b)
{
    return (int64_t)rd_u64(b);
}

static const uint8_t *rd_raw(bin_t *b, size_t n)
{
    const uint8_t *p;
    if (need(b, n) != TR_CK_OK) return NULL;
    p = b->p + b->o;
    b->o += n;
    return p;
}

static int rd_str_intern(bin_t *b, const char *intern, const char **out, int32_t *out_len)
{
    int32_t n = rd_i32(b);
    const uint8_t *p;
    size_t in;
    if (b->ctx->err_code != TR_CK_OK) return b->ctx->err_code;
    if (n < -1) return fail(b->ctx, TR_CK_ERR_SCHEMA, "invalid string length %d", (int)n);
    if (n < 0) {
        *out = NULL;
        *out_len = -1;
        return TR_CK_OK;
    }
    p = rd_raw(b, (size_t)n);
    if (!p && n > 0) return b->ctx->err_code;
    if (intern) {
        /* First-byte reject: the expected name is a literal and most decoded
         * strings are not it, so skip the strlen before the full compare.
         * Match still returns the intern pointer itself (callers compare
         * type-name pointers for identity). */
        if (n > 0 && intern[0] == p[0]) {
            in = strlen(intern);
            if (in == (size_t)n && memcmp(p, intern, in) == 0) {
                *out = intern;
                *out_len = n;
                return TR_CK_OK;
            }
        } else if (n == 0 && strlen(intern) == 0) {
            *out = intern;
            *out_len = n;
            return TR_CK_OK;
        }
    }
    *out = arena_str(b->ctx, p, n);
    *out_len = n;
    if (n > 0 && !*out) return b->ctx->err_code;
    return TR_CK_OK;
}

static int rd_str(bin_t *b, const char **out, int32_t *out_len)
{
    return rd_str_intern(b, NULL, out, out_len);
}

static int rd_payload(bin_t *b, const uint8_t **out, size_t *out_len)
{
    int32_t n = rd_i32(b);
    if (b->ctx->err_code != TR_CK_OK) return b->ctx->err_code;
    if (n < 0) return fail(b->ctx, TR_CK_ERR_SCHEMA, "negative field payload");
    *out = rd_raw(b, (size_t)n);
    *out_len = (size_t)n;
    if (n > 0 && !*out) return b->ctx->err_code;
    return TR_CK_OK;
}

static float bits_f32(uint32_t u)
{
    float f;
    memcpy(&f, &u, 4);
    return f;
}

static double bits_f64(uint64_t u)
{
    double d;
    memcpy(&d, &u, 8);
    return d;
}

static uint32_t bits_u32(float f)
{
    uint32_t u;
    memcpy(&u, &f, 4);
    return u;
}

static uint64_t bits_u64(double d)
{
    uint64_t u;
    memcpy(&u, &d, 8);
    return u;
}

static void count_value(ck_ctx *ctx)
{
    if (ctx->value_count) (*ctx->value_count)++;
}

static size_t clr_name_len(const char *s)
{
    size_t n = 0;
    int depth = 0;
    if (!s) return 0;
    while (s[n]) {
        if (s[n] == '[') depth++;
        else if (s[n] == ']') depth--;
        else if (s[n] == ',' && depth == 0) break;
        n++;
    }
    return n;
}

static int type_eq(const char *a, const char *b)
{
    size_t na;
    size_t nb;
    if (!a || !b) return 0;
    if (strcmp(a, b) == 0) return 1;
    na = clr_name_len(a);
    nb = clr_name_len(b);
    return na == nb && strncmp(a, b, na) == 0;
}

static int layout_index_clr(const char *clr)
{
    if (!clr) return -1;
    return tr_tick_layout_index_n(clr, clr_name_len(clr));
}

static int assignable_to(const char *encoded_wire, const char *expected_clr)
{
    const char *cur;
    int hops;
    if (!expected_clr || !expected_clr[0]) return 1;
    if (type_eq(encoded_wire, expected_clr)) return 1;
    cur = encoded_wire;
    for (hops = 0; hops < 32; hops++) {
        int idx = tr_tick_layout_index(cur);
        const char *base;
        if (idx < 0) return 0;
        base = tr_tick_layout_base(idx);
        if (!base || !base[0]) return 0;
        if (type_eq(base, expected_clr)) return 1;
        if (strcmp(base, "System.Object") == 0) return 0;
        cur = base;
    }
    return 0;
}

static int is_entity_clr(const char *clr)
{
    return type_eq(clr, "Terraria.NPC")
        || type_eq(clr, "Terraria.Player")
        || type_eq(clr, "Terraria.Projectile");
}

static uint8_t kind_from_clr(const char *clr)
{
    int idx;
    size_t n;
    if (!clr || !clr[0]) return 255;
    idx = layout_index_clr(clr);
    if (idx >= 0) return TR_CK_KIND_OBJECT;
    if (strncmp(clr, "System.Collections.Generic.List`1", 33) == 0) return TR_CK_KIND_LIST;
    if (strncmp(clr, "System.Collections.Generic.Queue`1", 34) == 0) return TR_CK_KIND_QUEUE;
    if (strncmp(clr, "System.Collections.Generic.HashSet`1", 36) == 0) return TR_CK_KIND_HASHSET;
    if (strncmp(clr, "System.Collections.Generic.Dictionary`2", 39) == 0) return TR_CK_KIND_DICT;
    if (strncmp(clr, "System.Nullable`1", 17) == 0) return TR_CK_KIND_NULLABLE;
    if (strncmp(clr, "System.Tuple`2", 14) == 0) return TR_CK_KIND_TUPLE2;
    n = clr_name_len(clr);
    if (n >= 2 && clr[n - 1] == ']' && strchr(clr, '`') == NULL) return TR_CK_KIND_ARRAY;
#define CLR_IS(s) (n == sizeof(s) - 1u && strncmp(clr, s, n) == 0)
    if (CLR_IS("System.Boolean")) return TR_CK_KIND_BOOL;
    if (CLR_IS("System.SByte")) return TR_CK_KIND_I8;
    if (CLR_IS("System.Byte")) return TR_CK_KIND_U8;
    if (CLR_IS("System.Int16")) return TR_CK_KIND_I16;
    if (CLR_IS("System.UInt16") || CLR_IS("System.Char")) return TR_CK_KIND_U16;
    if (CLR_IS("System.Int32")) return TR_CK_KIND_I32;
    if (CLR_IS("System.UInt32")) return TR_CK_KIND_U32;
    if (CLR_IS("System.Int64") || CLR_IS("System.TimeSpan")) return TR_CK_KIND_I64;
    if (CLR_IS("System.UInt64")) return TR_CK_KIND_U64;
    if (CLR_IS("System.Single")) return TR_CK_KIND_F32;
    if (CLR_IS("System.Double") || CLR_IS("System.Decimal")) return TR_CK_KIND_F64;
    if (CLR_IS("System.String")) return TR_CK_KIND_STRING;
    if (CLR_IS("System.Guid")) return TR_CK_KIND_GUID;
    if (CLR_IS("System.DateTime")) return TR_CK_KIND_DATETIME;
    if (CLR_IS("Microsoft.Xna.Framework.Point")) return TR_CK_KIND_POINT;
    if (CLR_IS("Terraria.DataStructures.Point16")) return TR_CK_KIND_POINT16;
    if (CLR_IS("Microsoft.Xna.Framework.Rectangle")) return TR_CK_KIND_RECT;
    if (CLR_IS("Microsoft.Xna.Framework.Vector2")) return TR_CK_KIND_VEC2;
    if (CLR_IS("ReLogic.Utilities.Vector2D")) return TR_CK_KIND_VEC2D;
    if (CLR_IS("Microsoft.Xna.Framework.Color")) return TR_CK_KIND_COLOR;
#undef CLR_IS
    return TR_CK_KIND_ENUM;
}

static int strip_array_clr(const char *clr, char *elem, size_t cap)
{
    size_t n = 0;
    size_t i;
    if (!clr) return -1;
    n = clr_name_len(clr);
    if (n < 2 || clr[n - 1] != ']') return -1;
    i = n - 1;
    while (i > 0 && clr[i] != '[') i--;
    if (clr[i] != '[' || i == 0) return -1;
    if (i >= cap) return -1;
    memcpy(elem, clr, i);
    if (clr[n] == ',') {
        size_t suffix = strlen(clr + n);
        if (i + suffix >= cap) return -1;
        memcpy(elem + i, clr + n, suffix + 1u);
    } else {
        elem[i] = 0;
    }
    return 0;
}

static int generic_arg(const char *clr, int which, char *out, size_t cap)
{
    const char *p;
    int depth, idx;
    size_t n;
    if (!clr) return -1;
    p = strstr(clr, "[[");
    if (!p) return -1;
    p += 2;
    depth = 0;
    idx = 0;
    while (*p) {
        const char *start = p;
        while (*p) {
            if (*p == '[') depth++;
            else if (*p == ']') {
                if (depth == 0) break;
                depth--;
            }
            p++;
        }
        if (*p != ']') return -1;
        if (idx == which) {
            n = (size_t)(p - start);
            if (n >= cap || n == 0) return -1;
            memcpy(out, start, n);
            out[n] = 0;
            return 0;
        }
        if (p[1] == ']') break;
        if (p[1] == ',' && p[2] == '[') {
            p += 3;
            idx++;
            continue;
        }
        break;
    }
    return -1;
}

static int null_ok(int expected_kind, const char *expected_clr)
{
    if (expected_clr && strncmp(expected_clr, "System.Nullable`1", 17) == 0)
        return 1;
    switch (expected_kind) {
    case TR_CK_KIND_STRING:
    case TR_CK_KIND_ARRAY:
    case TR_CK_KIND_LIST:
    case TR_CK_KIND_QUEUE:
    case TR_CK_KIND_HASHSET:
    case TR_CK_KIND_DICT:
    case TR_CK_KIND_OBJECT:
    case TR_CK_KIND_NULLABLE:
    case TR_CK_KIND_TUPLE2:
        return 1;
    default:
        return 0;
    }
}

static int kind_ok(uint8_t kind, int expected_kind, const char *expected_clr)
{
    if (expected_kind < 0) return 1;
    if (kind == (uint8_t)expected_kind) return 1;
    if (kind == TR_TICK_KIND_SLOT && expected_kind == TR_CK_KIND_OBJECT
        && is_entity_clr(expected_clr))
        return 1;
    return 0;
}

static int decode_value(bin_t *b, tr_ck_value_t *v, int depth,
                        int expected_kind, const char *expected_clr);

static int decode_seq(bin_t *b, tr_ck_value_t *v, uint8_t kind, int depth,
                      const char *expected_clr)
{
    int32_t i;
    int32_t count;
    char elem_clr[512];
    uint8_t elem_kind = 255;
    const char *elem = NULL;
    if (rd_str_intern(b, expected_clr, &v->u.seq.type_name, &v->u.seq.type_len) != TR_CK_OK)
        return b->ctx->err_code;
    if (!v->u.seq.type_name)
        return fail(b->ctx, TR_CK_ERR_SCHEMA, "null sequence wire type");
    if (expected_clr && expected_clr[0]
        && v->u.seq.type_name != expected_clr
        && !type_eq(v->u.seq.type_name, expected_clr))
        return fail(b->ctx, TR_CK_ERR_SCHEMA, "sequence type mismatch");
    if (expected_clr && expected_clr[0]) {
        if (kind == TR_CK_KIND_ARRAY) {
            if (strip_array_clr(expected_clr, elem_clr, sizeof(elem_clr)) != 0)
                return fail(b->ctx, TR_CK_ERR_SCHEMA, "bad array clr_type");
        } else if (generic_arg(expected_clr, 0, elem_clr, sizeof(elem_clr)) != 0) {
            return fail(b->ctx, TR_CK_ERR_SCHEMA, "bad sequence clr_type");
        }
        elem = elem_clr;
        elem_kind = kind_from_clr(elem);
        if (elem_kind == 255)
            return fail(b->ctx, TR_CK_ERR_SCHEMA, "unknown sequence element type");
    }
    if (kind == TR_CK_KIND_ARRAY) {
        int32_t r = rd_i32(b);
        int32_t *lens;
        size_t total = 1;
        int32_t k;
        if (b->ctx->err_code != TR_CK_OK) return b->ctx->err_code;
        if (r < 1 || r > 8)
            return fail(b->ctx, TR_CK_ERR_SCHEMA, "bad array rank %d", (int)r);
        lens = (int32_t *)arena_alloc(b->ctx, (size_t)r * sizeof(int32_t), 4);
        if (!lens) return b->ctx->err_code;
        for (k = 0; k < r; k++) {
            int32_t L = rd_i32(b);
            if (b->ctx->err_code != TR_CK_OK) return b->ctx->err_code;
            if (L < 0) return fail(b->ctx, TR_CK_ERR_SCHEMA, "negative array length");
            lens[k] = L;
            if (L != 0 && total > (size_t)TR_TICK_MAX_ARRAY / (size_t)L)
                return fail(b->ctx, TR_CK_ERR_SCHEMA, "array size overflow");
            total *= (size_t)L;
        }
        if (total > (size_t)TR_TICK_MAX_ARRAY)
            return fail(b->ctx, TR_CK_ERR_SCHEMA, "array too large");
        v->u.seq.rank = r;
        v->u.seq.lengths = lens;
        count = (int32_t)total;
    } else {
        count = rd_i32(b);
        if (b->ctx->err_code != TR_CK_OK) return b->ctx->err_code;
        if (count < 0) return fail(b->ctx, TR_CK_ERR_SCHEMA, "negative sequence count");
        if (count > TR_TICK_MAX_ARRAY)
            return fail(b->ctx, TR_CK_ERR_SCHEMA, "sequence too large");
        v->u.seq.rank = 1;
        v->u.seq.lengths = (int32_t *)arena_alloc(b->ctx, sizeof(int32_t), 4);
        if (!v->u.seq.lengths) return b->ctx->err_code;
        v->u.seq.lengths[0] = count;
    }
    v->n = count;
    v->u.seq.items = NULL;
    if (count > 0) {
        v->u.seq.items = (tr_ck_value_t *)arena_alloc(b->ctx, (size_t)count * sizeof(tr_ck_value_t), 8);
        if (!v->u.seq.items) return b->ctx->err_code;
        /* decode_value zeroes each element, so no array memset here */
        for (i = 0; i < count; i++) {
            if (decode_value(b, &v->u.seq.items[i], depth + 1,
                             elem ? (int)elem_kind : -1, elem) != TR_CK_OK)
                return b->ctx->err_code;
        }
    }
    return TR_CK_OK;
}

static int decode_value(bin_t *b, tr_ck_value_t *v, int depth,
                        int expected_kind, const char *expected_clr)
{
    uint8_t kind;
    if (depth > TR_TICK_MAX_DEPTH)
        return fail(b->ctx, TR_CK_ERR_SCHEMA, "value nesting too deep");
    memset(v, 0, sizeof(*v));
    kind = rd_u8(b);
    if (b->ctx->err_code != TR_CK_OK) return b->ctx->err_code;
    v->kind = kind;
    count_value(b->ctx);
    if (expected_kind >= 0 && kind == TR_CK_KIND_NULL) {
        if (!null_ok(expected_kind, expected_clr))
            return fail(b->ctx, TR_CK_ERR_KIND, "null not allowed for kind %d", expected_kind);
        return TR_CK_OK;
    }
    if (!kind_ok(kind, expected_kind, expected_clr))
        return fail(b->ctx, TR_CK_ERR_KIND, "wrong value kind %u expected %d",
                    (unsigned)kind, expected_kind);
    switch (kind) {
    case TR_CK_KIND_NULL:
        return TR_CK_OK;
    case TR_CK_KIND_BOOL: {
        uint8_t x = rd_u8(b);
        if (b->ctx->err_code != TR_CK_OK) return b->ctx->err_code;
        if (x > 1) return fail(b->ctx, TR_CK_ERR_SCHEMA, "invalid bool encoding");
        v->b = x;
        return TR_CK_OK;
    }
    case TR_CK_KIND_I8:
        v->i8v = (int8_t)rd_u8(b);
        return b->ctx->err_code;
    case TR_CK_KIND_U8:
        v->u8v = rd_u8(b);
        return b->ctx->err_code;
    case TR_CK_KIND_I16:
        v->u.i16 = (int16_t)rd_u16(b);
        return b->ctx->err_code;
    case TR_CK_KIND_U16:
        v->u.u16 = rd_u16(b);
        return b->ctx->err_code;
    case TR_CK_KIND_I32:
        v->u.i32 = rd_i32(b);
        return b->ctx->err_code;
    case TR_CK_KIND_U32:
        v->u.u32 = rd_u32(b);
        return b->ctx->err_code;
    case TR_CK_KIND_I64:
        v->u.i64 = rd_i64(b);
        return b->ctx->err_code;
    case TR_CK_KIND_U64:
        v->u.u64 = rd_u64(b);
        return b->ctx->err_code;
    case TR_CK_KIND_F32:
        v->u.f32 = bits_f32(rd_u32(b));
        return b->ctx->err_code;
    case TR_CK_KIND_F64:
        v->u.f64 = bits_f64(rd_u64(b));
        return b->ctx->err_code;
    case TR_CK_KIND_STRING:
        return rd_str(b, &v->u.str.ptr, &v->u.str.len);
    case TR_CK_KIND_ENUM:
        if (rd_str_intern(b, expected_clr, &v->u.enumv.type_name, &v->u.enumv.type_len) != TR_CK_OK)
            return b->ctx->err_code;
        if (!v->u.enumv.type_name)
            return fail(b->ctx, TR_CK_ERR_SCHEMA, "null enum wire type");
        if (expected_clr && expected_clr[0]
            && v->u.enumv.type_name != expected_clr
            && !type_eq(v->u.enumv.type_name, expected_clr))
            return fail(b->ctx, TR_CK_ERR_SCHEMA, "enum type mismatch");
        v->u.enumv.raw = rd_i32(b);
        return b->ctx->err_code;
    case TR_CK_KIND_GUID: {
        const uint8_t *p = rd_raw(b, 16);
        if (!p) return b->ctx->err_code;
        memcpy(v->u.guid, p, 16);
        return TR_CK_OK;
    }
    case TR_CK_KIND_DATETIME:
        v->u.datetime.ticks = rd_i64(b);
        v->u.datetime.kind = rd_i32(b);
        return b->ctx->err_code;
    case TR_CK_KIND_POINT:
        v->u.point.x = rd_i32(b);
        v->u.point.y = rd_i32(b);
        return b->ctx->err_code;
    case TR_CK_KIND_POINT16:
        v->u.point16.x = (int16_t)rd_u16(b);
        v->u.point16.y = (int16_t)rd_u16(b);
        return b->ctx->err_code;
    case TR_CK_KIND_RECT:
        v->u.rect.x = rd_i32(b);
        v->u.rect.y = rd_i32(b);
        v->u.rect.w = rd_i32(b);
        v->u.rect.h = rd_i32(b);
        return b->ctx->err_code;
    case TR_CK_KIND_VEC2:
        v->u.vec2.x = bits_f32(rd_u32(b));
        v->u.vec2.y = bits_f32(rd_u32(b));
        return b->ctx->err_code;
    case TR_CK_KIND_VEC2D:
        v->u.vec2d.x = bits_f64(rd_u64(b));
        v->u.vec2d.y = bits_f64(rd_u64(b));
        return b->ctx->err_code;
    case TR_CK_KIND_COLOR:
        v->u.color.r = rd_u8(b);
        v->u.color.g = rd_u8(b);
        v->u.color.b = rd_u8(b);
        v->u.color.a = rd_u8(b);
        return b->ctx->err_code;
    case TR_CK_KIND_NULLABLE: {
        char inner_clr[512];
        uint8_t inner_kind = 255;
        const char *inner = NULL;
        v->u.inner = (tr_ck_value_t *)arena_alloc(b->ctx, sizeof(tr_ck_value_t), 8);
        if (!v->u.inner) return b->ctx->err_code;
        if (expected_clr && generic_arg(expected_clr, 0, inner_clr, sizeof(inner_clr)) == 0) {
            inner = inner_clr;
            inner_kind = kind_from_clr(inner);
        }
        return decode_value(b, v->u.inner, depth + 1, inner ? (int)inner_kind : -1, inner);
    }
    case TR_CK_KIND_ARRAY:
    case TR_CK_KIND_LIST:
    case TR_CK_KIND_QUEUE:
    case TR_CK_KIND_HASHSET:
        return decode_seq(b, v, kind, depth, expected_clr);
    case TR_CK_KIND_DICT: {
        int32_t count;
        int32_t i;
        char kclr[512], vclr[512];
        uint8_t kkind = 255, vkind = 255;
        const char *ks = NULL, *vs = NULL;
        if (rd_str_intern(b, expected_clr, &v->u.dict.type_name, &v->u.dict.type_len) != TR_CK_OK)
            return b->ctx->err_code;
        if (!v->u.dict.type_name)
            return fail(b->ctx, TR_CK_ERR_SCHEMA, "null dict wire type");
        if (expected_clr && expected_clr[0]
            && v->u.dict.type_name != expected_clr
            && !type_eq(v->u.dict.type_name, expected_clr))
            return fail(b->ctx, TR_CK_ERR_SCHEMA, "dict type mismatch");
        if (expected_clr && expected_clr[0]) {
            if (generic_arg(expected_clr, 0, kclr, sizeof(kclr)) != 0
                || generic_arg(expected_clr, 1, vclr, sizeof(vclr)) != 0)
                return fail(b->ctx, TR_CK_ERR_SCHEMA, "bad dict clr_type");
            ks = kclr; vs = vclr;
            kkind = kind_from_clr(ks);
            vkind = kind_from_clr(vs);
        }
        count = rd_i32(b);
        if (b->ctx->err_code != TR_CK_OK) return b->ctx->err_code;
        if (count < 0) return fail(b->ctx, TR_CK_ERR_SCHEMA, "negative dict count");
        if (count > TR_TICK_MAX_ARRAY)
            return fail(b->ctx, TR_CK_ERR_SCHEMA, "dict too large");
        v->n = count;
        if (count > 0) {
            v->u.dict.keys = (tr_ck_value_t *)arena_alloc(b->ctx, (size_t)count * sizeof(tr_ck_value_t), 8);
            v->u.dict.vals = (tr_ck_value_t *)arena_alloc(b->ctx, (size_t)count * sizeof(tr_ck_value_t), 8);
            if (!v->u.dict.keys || !v->u.dict.vals) return b->ctx->err_code;
            /* decode_value zeroes each element, so no array memsets here */
            for (i = 0; i < count; i++) {
                if (decode_value(b, &v->u.dict.keys[i], depth + 1, ks ? (int)kkind : -1, ks) != TR_CK_OK)
                    return b->ctx->err_code;
                if (decode_value(b, &v->u.dict.vals[i], depth + 1, vs ? (int)vkind : -1, vs) != TR_CK_OK)
                    return b->ctx->err_code;
            }
        }
        return TR_CK_OK;
    }
    case TR_CK_KIND_TUPLE2: {
        char aclr[512], bclr[512];
        uint8_t ak = 255, bk = 255;
        const char *as = NULL, *bs = NULL;
        if (rd_str_intern(b, expected_clr, &v->u.seq.type_name, &v->u.seq.type_len) != TR_CK_OK)
            return b->ctx->err_code;
        if (!v->u.seq.type_name)
            return fail(b->ctx, TR_CK_ERR_SCHEMA, "null tuple wire type");
        if (expected_clr && expected_clr[0]) {
            if (v->u.seq.type_name != expected_clr
                && !type_eq(v->u.seq.type_name, expected_clr))
                return fail(b->ctx, TR_CK_ERR_SCHEMA, "tuple type mismatch");
            if (generic_arg(expected_clr, 0, aclr, sizeof(aclr)) == 0) {
                as = aclr; ak = kind_from_clr(as);
            }
            if (generic_arg(expected_clr, 1, bclr, sizeof(bclr)) == 0) {
                bs = bclr; bk = kind_from_clr(bs);
            }
        }
        v->n = 2;
        v->u.seq.rank = 1;
        v->u.seq.items = (tr_ck_value_t *)arena_alloc(b->ctx, 2 * sizeof(tr_ck_value_t), 8);
        if (!v->u.seq.items) return b->ctx->err_code;
        /* decode_value zeroes each element, so no array memset here */
        if (decode_value(b, &v->u.seq.items[0], depth + 1, as ? (int)ak : -1, as) != TR_CK_OK)
            return b->ctx->err_code;
        return decode_value(b, &v->u.seq.items[1], depth + 1, bs ? (int)bk : -1, bs);
    }
    case TR_CK_KIND_OBJECT: {
        int32_t count;
        int32_t i;
        int idx;
        int32_t tn;
        const uint8_t *tp;
        const char *wire;
        int32_t layout_n;
        tn = rd_i32(b);
        if (b->ctx->err_code != TR_CK_OK) return b->ctx->err_code;
        if (tn < 0)
            return fail(b->ctx, TR_CK_ERR_UNKNOWN, "null object wire type");
        tp = rd_raw(b, (size_t)tn);
        if (!tp && tn > 0) return b->ctx->err_code;
        idx = tr_tick_layout_index_n((const char *)tp, (size_t)tn);
        if (idx < 0) {
            const char *copied = arena_str(b->ctx, tp, tn);
            return fail(b->ctx, TR_CK_ERR_UNKNOWN, "unknown object wire type %s",
                        copied ? copied : "");
        }
        wire = tr_tick_layout_wire(idx);
        v->u.object.type_name = wire;
        v->u.object.type_len = tn;
        if (expected_clr && expected_clr[0]
            && expected_clr != wire
            && !assignable_to(wire, expected_clr)
            && !type_eq((const char *)tp, expected_clr))
            return fail(b->ctx, TR_CK_ERR_SCHEMA, "unassignable wire type %s expected %s",
                        wire, expected_clr);
        count = rd_i32(b);
        if (b->ctx->err_code != TR_CK_OK) return b->ctx->err_code;
        layout_n = tr_tick_layout_n(idx);
        if (count < 0) return fail(b->ctx, TR_CK_ERR_SCHEMA, "negative object field count");
        if (count != layout_n)
            return fail(b->ctx, TR_CK_ERR_NAME, "object field count %d want %d for %s",
                        (int)count, (int)layout_n, wire);
        v->n = count;
        if (count > 0) {
            v->u.object.names = (const char **)arena_alloc(b->ctx, (size_t)count * sizeof(char *), 8);
            v->u.object.fields = (tr_ck_value_t *)arena_alloc(b->ctx, (size_t)count * sizeof(tr_ck_value_t), 8);
            if (!v->u.object.names || !v->u.object.fields) return b->ctx->err_code;
            memset(v->u.object.fields, 0, (size_t)count * sizeof(tr_ck_value_t));
            for (i = 0; i < count; i++) {
                int32_t nlen = 0;
                const char *want = tr_tick_layout_field_name(idx, i);
                if (rd_str_intern(b, want, &v->u.object.names[i], &nlen) != TR_CK_OK)
                    return b->ctx->err_code;
                if (!v->u.object.names[i])
                    return fail(b->ctx, TR_CK_ERR_NAME, "null instance field name");
                if (v->u.object.names[i] != want) {
                    int found = 0;
                    int32_t j;
                    if (want && strcmp(v->u.object.names[i], want) == 0) {
                        v->u.object.names[i] = want;
                    } else {
                        for (j = 0; j < layout_n; j++) {
                            const char *nm = tr_tick_layout_field_name(idx, j);
                            if (nm && strcmp(v->u.object.names[i], nm) == 0) {
                                found = 1;
                                break;
                            }
                        }
                        if (!found)
                            return fail(b->ctx, TR_CK_ERR_UNKNOWN, "unknown nested field '%s' on %s",
                                        v->u.object.names[i], wire);
                        return fail(b->ctx, TR_CK_ERR_ORDER, "reordered nested field '%s' on %s",
                                    v->u.object.names[i], wire);
                    }
                }
                if (decode_value(b, &v->u.object.fields[i], depth + 1,
                                 (int)tr_tick_layout_field_kind(idx, i),
                                 tr_tick_layout_field_clr(idx, i)) != TR_CK_OK)
                    return b->ctx->err_code;
            }
        }
        return TR_CK_OK;
    }
    case TR_TICK_KIND_SLOT: {
        uint8_t pool = rd_u8(b);
        int32_t slot = rd_i32(b);
        if (b->ctx->err_code != TR_CK_OK) return b->ctx->err_code;
        if (pool > TR_TICK_POOL_PROJECTILE)
            return fail(b->ctx, TR_CK_ERR_UNKNOWN, "unknown entity pool %u", (unsigned)pool);
        if (slot < 0)
            return fail(b->ctx, TR_CK_ERR_SCHEMA, "negative entity slot");
        v->u8v = pool;
        v->u.i32 = slot;
        return TR_CK_OK;
    }
    default:
        return fail(b->ctx, TR_CK_ERR_KIND, "unknown value kind %u", (unsigned)kind);
    }
}

static int bout_need(bout_t *b, size_t n)
{
    if (b->ctx->err_code != TR_CK_OK) return b->ctx->err_code;
    if (n > b->n - b->o)
        return fail(b->ctx, TR_CK_ERR_ARENA, "encode buffer exhausted at %zu need %zu cap %zu",
                    b->o, n, b->n);
    return TR_CK_OK;
}

static int wr_u8(bout_t *b, uint8_t v)
{
    if (bout_need(b, 1) != TR_CK_OK) return b->ctx->err_code;
    b->p[b->o++] = v;
    return TR_CK_OK;
}

static int wr_u16(bout_t *b, uint16_t v)
{
    if (bout_need(b, 2) != TR_CK_OK) return b->ctx->err_code;
    b->p[b->o++] = (uint8_t)(v & 0xffu);
    b->p[b->o++] = (uint8_t)((v >> 8) & 0xffu);
    return TR_CK_OK;
}

static int wr_u32(bout_t *b, uint32_t v)
{
    if (bout_need(b, 4) != TR_CK_OK) return b->ctx->err_code;
    b->p[b->o++] = (uint8_t)(v & 0xffu);
    b->p[b->o++] = (uint8_t)((v >> 8) & 0xffu);
    b->p[b->o++] = (uint8_t)((v >> 16) & 0xffu);
    b->p[b->o++] = (uint8_t)((v >> 24) & 0xffu);
    return TR_CK_OK;
}

static int wr_i32(bout_t *b, int32_t v)
{
    return wr_u32(b, (uint32_t)v);
}

static int wr_u64(bout_t *b, uint64_t v)
{
    if (wr_u32(b, (uint32_t)(v & 0xffffffffu)) != TR_CK_OK) return b->ctx->err_code;
    return wr_u32(b, (uint32_t)(v >> 32));
}

static int wr_i64(bout_t *b, int64_t v)
{
    return wr_u64(b, (uint64_t)v);
}

static int wr_raw(bout_t *b, const void *p, size_t n)
{
    if (bout_need(b, n) != TR_CK_OK) return b->ctx->err_code;
    if (n) memcpy(b->p + b->o, p, n);
    b->o += n;
    return TR_CK_OK;
}

static int wr_str(bout_t *b, const char *s, int32_t len)
{
    if (s == NULL || len < 0) return wr_i32(b, -1);
    if (wr_i32(b, len) != TR_CK_OK) return b->ctx->err_code;
    return wr_raw(b, s, (size_t)len);
}

/* The oracle writes a HashSet's elements sorted by their encoded bytes
 * (LuminiteTickCheckpoint.WriteHashSet / CompareBytes: lexicographic, then
 * shorter first), so set order never depends on insertion or hashing. The
 * port's encoders do the same: encode the items in tree order into
 * p[start..], then reorder those byte ranges. off holds n + 1 offsets.
 * Merge sort on indices, no global state (the state log encodes on worker
 * threads). Returns 0, or -1 when out of memory. */
static int enc_cmp(const uint8_t *p, const size_t *off, int32_t a, int32_t b, int pairs)
{
    /* pairs: item i spans off[2i]..off[2i+2], compared on its key off[2i]..off[2i+1]. */
    size_t sa = pairs ? off[2 * a] : off[a];
    size_t sb = pairs ? off[2 * b] : off[b];
    size_t la = (pairs ? off[2 * a + 1] : off[a + 1]) - sa;
    size_t lb = (pairs ? off[2 * b + 1] : off[b + 1]) - sb;
    size_t n = la < lb ? la : lb;
    int c = n ? memcmp(p + sa, p + sb, n) : 0;
    if (c != 0)
        return c;
    return la < lb ? -1 : (la > lb ? 1 : 0);
}

static int sort_encoded_items(uint8_t *p, const size_t *off, int32_t n, int pairs)
{
    int32_t *idx;
    int32_t *tmp;
    uint8_t *copy;
    size_t start;
    size_t total;
    size_t o;
    int32_t width;
    int32_t i;
    int sorted = 1;
    if (n < 2)
        return 0;
    for (i = 1; i < n && sorted; i++)
        if (enc_cmp(p, off, i - 1, i, pairs) > 0)
            sorted = 0;
    if (sorted)
        return 0;
    start = off[0];
    total = (pairs ? off[2 * n] : off[n]) - start;
    idx = (int32_t *)malloc((size_t)n * sizeof(*idx));
    tmp = (int32_t *)malloc((size_t)n * sizeof(*tmp));
    copy = (uint8_t *)malloc(total);
    if (!idx || !tmp || !copy) {
        free(idx);
        free(tmp);
        free(copy);
        return -1;
    }
    for (i = 0; i < n; i++)
        idx[i] = i;
    for (width = 1; width < n; width *= 2) {
        int32_t lo;
        for (lo = 0; lo < n; lo += 2 * width) {
            int32_t mid = lo + width < n ? lo + width : n;
            int32_t hi = lo + 2 * width < n ? lo + 2 * width : n;
            int32_t a = lo, b = mid, k = lo;
            while (a < mid && b < hi)
                tmp[k++] = enc_cmp(p, off, idx[a], idx[b], pairs) <= 0 ? idx[a++] : idx[b++];
            while (a < mid)
                tmp[k++] = idx[a++];
            while (b < hi)
                tmp[k++] = idx[b++];
        }
        memcpy(idx, tmp, (size_t)n * sizeof(*idx));
    }
    memcpy(copy, p + start, total);
    o = start;
    for (i = 0; i < n; i++) {
        size_t s0 = pairs ? off[2 * idx[i]] : off[idx[i]];
        size_t s1 = pairs ? off[2 * idx[i] + 2] : off[idx[i] + 1];
        memcpy(p + o, copy + (s0 - start), s1 - s0);
        o += s1 - s0;
    }
    free(idx);
    free(tmp);
    free(copy);
    return 0;
}

static int encode_value(bout_t *b, const tr_ck_value_t *v);

static int encode_seq(bout_t *b, const tr_ck_value_t *v, uint8_t kind)
{
    int32_t i;
    if (wr_u8(b, kind) != TR_CK_OK) return b->ctx->err_code;
    if (wr_str(b, v->u.seq.type_name, v->u.seq.type_len) != TR_CK_OK) return b->ctx->err_code;
    if (kind == TR_CK_KIND_ARRAY) {
        int32_t r = v->u.seq.rank;
        int32_t k;
        if (wr_i32(b, r) != TR_CK_OK) return b->ctx->err_code;
        for (k = 0; k < r; k++) {
            if (wr_i32(b, v->u.seq.lengths[k]) != TR_CK_OK) return b->ctx->err_code;
        }
    } else {
        if (wr_i32(b, v->n) != TR_CK_OK) return b->ctx->err_code;
    }
    if (kind == TR_CK_KIND_HASHSET && v->n > 1) {
        size_t *off = (size_t *)malloc(((size_t)v->n + 1) * sizeof(*off));
        if (!off)
            return fail(b->ctx, TR_CK_ERR_ARENA, "hashset sort out of memory");
        for (i = 0; i < v->n; i++) {
            off[i] = b->o;
            if (encode_value(b, &v->u.seq.items[i]) != TR_CK_OK) {
                free(off);
                return b->ctx->err_code;
            }
        }
        off[v->n] = b->o;
        if (sort_encoded_items(b->p, off, v->n, 0) != 0) {
            free(off);
            return fail(b->ctx, TR_CK_ERR_ARENA, "hashset sort out of memory");
        }
        free(off);
        return TR_CK_OK;
    }
    for (i = 0; i < v->n; i++) {
        if (encode_value(b, &v->u.seq.items[i]) != TR_CK_OK) return b->ctx->err_code;
    }
    return TR_CK_OK;
}

static int encode_value(bout_t *b, const tr_ck_value_t *v)
{
    int32_t i;
    switch (v->kind) {
    case TR_CK_KIND_NULL:
        return wr_u8(b, TR_CK_KIND_NULL);
    case TR_CK_KIND_BOOL:
        if (wr_u8(b, TR_CK_KIND_BOOL) != TR_CK_OK) return b->ctx->err_code;
        return wr_u8(b, v->b);
    case TR_CK_KIND_I8:
        if (wr_u8(b, TR_CK_KIND_I8) != TR_CK_OK) return b->ctx->err_code;
        return wr_u8(b, (uint8_t)v->i8v);
    case TR_CK_KIND_U8:
        if (wr_u8(b, TR_CK_KIND_U8) != TR_CK_OK) return b->ctx->err_code;
        return wr_u8(b, v->u8v);
    case TR_CK_KIND_I16:
        if (wr_u8(b, TR_CK_KIND_I16) != TR_CK_OK) return b->ctx->err_code;
        return wr_u16(b, (uint16_t)v->u.i16);
    case TR_CK_KIND_U16:
        if (wr_u8(b, TR_CK_KIND_U16) != TR_CK_OK) return b->ctx->err_code;
        return wr_u16(b, v->u.u16);
    case TR_CK_KIND_I32:
        if (wr_u8(b, TR_CK_KIND_I32) != TR_CK_OK) return b->ctx->err_code;
        return wr_i32(b, v->u.i32);
    case TR_CK_KIND_U32:
        if (wr_u8(b, TR_CK_KIND_U32) != TR_CK_OK) return b->ctx->err_code;
        return wr_u32(b, v->u.u32);
    case TR_CK_KIND_I64:
        if (wr_u8(b, TR_CK_KIND_I64) != TR_CK_OK) return b->ctx->err_code;
        return wr_i64(b, v->u.i64);
    case TR_CK_KIND_U64:
        if (wr_u8(b, TR_CK_KIND_U64) != TR_CK_OK) return b->ctx->err_code;
        return wr_u64(b, v->u.u64);
    case TR_CK_KIND_F32:
        if (wr_u8(b, TR_CK_KIND_F32) != TR_CK_OK) return b->ctx->err_code;
        return wr_u32(b, bits_u32(v->u.f32));
    case TR_CK_KIND_F64:
        if (wr_u8(b, TR_CK_KIND_F64) != TR_CK_OK) return b->ctx->err_code;
        return wr_u64(b, bits_u64(v->u.f64));
    case TR_CK_KIND_STRING:
        if (wr_u8(b, TR_CK_KIND_STRING) != TR_CK_OK) return b->ctx->err_code;
        return wr_str(b, v->u.str.ptr, v->u.str.len);
    case TR_CK_KIND_ENUM:
        if (wr_u8(b, TR_CK_KIND_ENUM) != TR_CK_OK) return b->ctx->err_code;
        if (wr_str(b, v->u.enumv.type_name, v->u.enumv.type_len) != TR_CK_OK)
            return b->ctx->err_code;
        return wr_i32(b, v->u.enumv.raw);
    case TR_CK_KIND_GUID:
        if (wr_u8(b, TR_CK_KIND_GUID) != TR_CK_OK) return b->ctx->err_code;
        return wr_raw(b, v->u.guid, 16);
    case TR_CK_KIND_DATETIME:
        if (wr_u8(b, TR_CK_KIND_DATETIME) != TR_CK_OK) return b->ctx->err_code;
        if (wr_i64(b, v->u.datetime.ticks) != TR_CK_OK) return b->ctx->err_code;
        return wr_i32(b, v->u.datetime.kind);
    case TR_CK_KIND_POINT:
        if (wr_u8(b, TR_CK_KIND_POINT) != TR_CK_OK) return b->ctx->err_code;
        if (wr_i32(b, v->u.point.x) != TR_CK_OK) return b->ctx->err_code;
        return wr_i32(b, v->u.point.y);
    case TR_CK_KIND_POINT16:
        if (wr_u8(b, TR_CK_KIND_POINT16) != TR_CK_OK) return b->ctx->err_code;
        if (wr_u16(b, (uint16_t)v->u.point16.x) != TR_CK_OK) return b->ctx->err_code;
        return wr_u16(b, (uint16_t)v->u.point16.y);
    case TR_CK_KIND_RECT:
        if (wr_u8(b, TR_CK_KIND_RECT) != TR_CK_OK) return b->ctx->err_code;
        if (wr_i32(b, v->u.rect.x) != TR_CK_OK) return b->ctx->err_code;
        if (wr_i32(b, v->u.rect.y) != TR_CK_OK) return b->ctx->err_code;
        if (wr_i32(b, v->u.rect.w) != TR_CK_OK) return b->ctx->err_code;
        return wr_i32(b, v->u.rect.h);
    case TR_CK_KIND_VEC2:
        if (wr_u8(b, TR_CK_KIND_VEC2) != TR_CK_OK) return b->ctx->err_code;
        if (wr_u32(b, bits_u32(v->u.vec2.x)) != TR_CK_OK) return b->ctx->err_code;
        return wr_u32(b, bits_u32(v->u.vec2.y));
    case TR_CK_KIND_VEC2D:
        if (wr_u8(b, TR_CK_KIND_VEC2D) != TR_CK_OK) return b->ctx->err_code;
        if (wr_u64(b, bits_u64(v->u.vec2d.x)) != TR_CK_OK) return b->ctx->err_code;
        return wr_u64(b, bits_u64(v->u.vec2d.y));
    case TR_CK_KIND_COLOR:
        if (wr_u8(b, TR_CK_KIND_COLOR) != TR_CK_OK) return b->ctx->err_code;
        if (wr_u8(b, v->u.color.r) != TR_CK_OK) return b->ctx->err_code;
        if (wr_u8(b, v->u.color.g) != TR_CK_OK) return b->ctx->err_code;
        if (wr_u8(b, v->u.color.b) != TR_CK_OK) return b->ctx->err_code;
        return wr_u8(b, v->u.color.a);
    case TR_CK_KIND_NULLABLE:
        if (wr_u8(b, TR_CK_KIND_NULLABLE) != TR_CK_OK) return b->ctx->err_code;
        return encode_value(b, v->u.inner);
    case TR_CK_KIND_ARRAY:
    case TR_CK_KIND_LIST:
    case TR_CK_KIND_QUEUE:
    case TR_CK_KIND_HASHSET:
        return encode_seq(b, v, v->kind);
    case TR_CK_KIND_DICT:
        if (wr_u8(b, TR_CK_KIND_DICT) != TR_CK_OK) return b->ctx->err_code;
        if (wr_str(b, v->u.dict.type_name, v->u.dict.type_len) != TR_CK_OK)
            return b->ctx->err_code;
        if (wr_i32(b, v->n) != TR_CK_OK) return b->ctx->err_code;
        {
            /* The oracle sorts pairs by key bytes (WriteDict). */
            size_t *off = v->n > 1 ? (size_t *)malloc((2 * (size_t)v->n + 1) * sizeof(*off)) : NULL;
            if (v->n > 1 && !off)
                return fail(b->ctx, TR_CK_ERR_ARENA, "dict sort out of memory");
            for (i = 0; i < v->n; i++) {
                if (off) off[2 * i] = b->o;
                if (encode_value(b, &v->u.dict.keys[i]) != TR_CK_OK) { free(off); return b->ctx->err_code; }
                if (off) off[2 * i + 1] = b->o;
                if (encode_value(b, &v->u.dict.vals[i]) != TR_CK_OK) { free(off); return b->ctx->err_code; }
            }
            if (off) {
                off[2 * v->n] = b->o;
                if (sort_encoded_items(b->p, off, v->n, 1) != 0) {
                    free(off);
                    return fail(b->ctx, TR_CK_ERR_ARENA, "dict sort out of memory");
                }
                free(off);
            }
        }
        return TR_CK_OK;
    case TR_CK_KIND_TUPLE2:
        if (wr_u8(b, TR_CK_KIND_TUPLE2) != TR_CK_OK) return b->ctx->err_code;
        if (wr_str(b, v->u.seq.type_name, v->u.seq.type_len) != TR_CK_OK)
            return b->ctx->err_code;
        if (encode_value(b, &v->u.seq.items[0]) != TR_CK_OK) return b->ctx->err_code;
        return encode_value(b, &v->u.seq.items[1]);
    case TR_CK_KIND_OBJECT:
        if (wr_u8(b, TR_CK_KIND_OBJECT) != TR_CK_OK) return b->ctx->err_code;
        if (wr_str(b, v->u.object.type_name, v->u.object.type_len) != TR_CK_OK)
            return b->ctx->err_code;
        if (wr_i32(b, v->n) != TR_CK_OK) return b->ctx->err_code;
        for (i = 0; i < v->n; i++) {
            int32_t nlen = (int32_t)strlen(v->u.object.names[i]);
            if (wr_str(b, v->u.object.names[i], nlen) != TR_CK_OK) return b->ctx->err_code;
            if (encode_value(b, &v->u.object.fields[i]) != TR_CK_OK) return b->ctx->err_code;
        }
        return TR_CK_OK;
    case TR_TICK_KIND_SLOT:
        if (wr_u8(b, TR_TICK_KIND_SLOT) != TR_CK_OK) return b->ctx->err_code;
        if (wr_u8(b, v->u8v) != TR_CK_OK) return b->ctx->err_code;
        return wr_i32(b, v->u.i32);
    default:
        return fail(b->ctx, TR_CK_ERR_KIND, "cannot encode unknown kind %u", (unsigned)v->kind);
    }
}

/* Parallel decode of the collections entity arrays (Main.player is 236 of
 * the 264 MB payload, 84 independent slots). A skip_value pass marks each
 * slot's byte range (the same walk collections_index does over the retain
 * pack), then threads decode disjoint slots into the shared items array;
 * the arena bump is atomic, everything else the threads touch is theirs.
 * Falls back to plain decode_value on any shape it does not recognize, so
 * the serial checks stay the ones that fire. */
static int skip_value(bin_t *b, int depth);
/* Same names collections_pool_for_name maps to a pool. */
static int collections_pool_name(const char *name, int32_t nlen)
{
    if (nlen == 11 && memcmp(name, "Main.player", 11) == 0) return 1;
    if (nlen == 8 && memcmp(name, "Main.npc", 8) == 0) return 1;
    if (nlen == 15 && memcmp(name, "Main.projectile", 15) == 0) return 1;
    if (nlen == 9 && memcmp(name, "Main.item", 9) == 0) return 1;
    return 0;
}



/* Like statelog_threads: 2 under slot.sh or a --batch/--serve child (a
 * sweep runs many replays at once), else 8. TICK_CK_THREADS overrides. */
static int decode_thread_count(void)
{
    const char *e = getenv("TICK_CK_THREADS");
    if (e && e[0]) {
        int v = atoi(e);
        if (v >= 0 && v <= 64) return v; /* 0: keep the serial decode */
    }
    if (getenv("LUMINITE_SLOT") || getenv("LUMINITE_BATCH"))
        return 2;
    return 8;
}

/* Slot boundaries collections_index computed for the retained collections
 * pack, kept so the parallel decode's boundary scan can copy them instead of
 * skip_value-walking the payload a second time (the retain pack holds the
 * same bytes as the section, so offsets match once BASE is subtracted).
 * BASE is the section buffer unpack_section walks; reset at load start. */
static struct {
    int valid;
    const uint8_t *base;
    size_t base_n;
    tr_tick_checkpoint_t *ck;
} g_col_bounds;

/* Fill END with slot boundaries taken from the col index; 0 when no
 * matching field applies and the caller must scan. Matches the field by
 * position: the first slot must start at HDR_END and the last one must
 * end at the payload end, exactly what the scan verifies afterwards. */
static int col_bounds_copy(const bin_t *pb, size_t hdr_end, int32_t nslots,
                           size_t *end)
{
    const tr_tick_checkpoint_t *ck;
    size_t rel;
    int32_t fi, s;
    if (!g_col_bounds.valid) return 0;
    if (pb->p < g_col_bounds.base
        || (size_t)(pb->p - g_col_bounds.base) > g_col_bounds.base_n)
        return 0;
    rel = (size_t)(pb->p - g_col_bounds.base);
    ck = g_col_bounds.ck;
    for (fi = 0; fi < ck->col_nfields; fi++) {
        const size_t *off = ck->col_slot_off[fi];
        const size_t *len = ck->col_slot_len[fi];
        if (!off || !len || ck->col_nslots[fi] != nslots) continue;
        if (off[0] < rel || off[0] - rel != hdr_end) continue;
        if (off[nslots - 1] + len[nslots - 1] != rel + pb->n) continue;
        for (s = 0; s < nslots; s++)
            end[s] = off[s] + len[s] - rel;
        return 1;
    }
    return 0;
}

typedef struct {
    tr_ck_arena_t *arena;
    const uint8_t *p;
    size_t n;
    tr_ck_value_t *items;
    const size_t *end;      /* slot end offsets, relative to p */
    size_t start0;          /* first slot: right after the array header */
    int32_t a, b;
    int depth;
    int elem_kind;
    const char *elem;
    size_t values;
    int rc;
    char err[256];
} par_dec_t;

/* Main.player slots are kept raw at load (they are most of the collections
 * payload and only some slots are ever bound or spliced); decode into the
 * tree on first use via tr_tick_player_pool_decode. TICK_CK_LAZY=0 keeps
 * the eager parallel decode. */
static int player_lazy_enabled(void)
{
    const char *e = getenv("TICK_CK_LAZY");
    return !(e && e[0] == '0' && e[1] == 0);
}

/* Set by decode_entity_array_parallel when the Main.player slots were kept
 * raw; handed to extract_players in the same load, which moves the arena
 * allocations into the pool. Cleared at the start of every load. */
static struct {
    int valid;
    int32_t nslots;
    size_t *end;            /* arena-owned slot end offsets */
    size_t start0;
    int depth;
    int elem_kind;
    char *elem;             /* arena-owned element CLR */
    tr_ck_arena_t *arena;
    const uint8_t *payload; /* arena-adjacent: the Main.player field bytes */
    size_t payload_n;
} g_player_lazy;

/* The lazy scalar walk (players_slot_scalars_raw) runs once per Main.player
 * slot: ~1000 fields x 255 slots per load, nearly all of them skipped. Every
 * slot serializes the same CLR type, so the first slot walked records each
 * ordinal's name bytes and which load scalar (if any) sits there; later
 * slots match the raw name bytes against that record instead of copying
 * every name into the arena and strcmp-ing the chain. A slot whose bytes
 * disagree with the record falls back to the per-name path from that field
 * on, so a schema oddity still reports the way the walk always did. */
static struct {
    const uint8_t *payload; /* the lazy payload the record was built from */
    int32_t nfields;
    const char **name; /* per ordinal: first slot's arena name copy */
    int32_t *len;      /* per ordinal: name length */
    int32_t *id;       /* per ordinal: load-scalar id, -1 = skipped */
} g_pslot_memo;

/* Load-scalar ids for g_pslot_memo.id and the switch in
 * players_slot_scalars_raw; the order matches the pl-> writes there. */
enum {
    PSCAL_POSITION = 0,
    PSCAL_VELOCITY,
    PSCAL_ACTIVE,
    PSCAL_WHOAMI,
    PSCAL_WIDTH,
    PSCAL_HEIGHT,
    PSCAL_DIRECTION,
    PSCAL_LIFE,
    PSCAL_LIFEMAX,
    PSCAL_MANA,
    PSCAL_SELECTED,
    PSCAL_N
};

/* Which load scalar a field name binds, -1 when the walk skips it. */
static int pslot_scalar_id(const char *name)
{
    switch (name[0]) {
    case 'p': return strcmp(name, "position") == 0 ? PSCAL_POSITION
                  : strcmp(name, "velocity") == 0 ? PSCAL_VELOCITY : -1;
    case 'a': return strcmp(name, "active") == 0 ? PSCAL_ACTIVE : -1;
    case 'w': return strcmp(name, "whoAmI") == 0 ? PSCAL_WHOAMI
                  : strcmp(name, "width") == 0 ? PSCAL_WIDTH : -1;
    case 'h': return strcmp(name, "height") == 0 ? PSCAL_HEIGHT : -1;
    case 'd': return strcmp(name, "direction") == 0 ? PSCAL_DIRECTION : -1;
    case 's': return strcmp(name, "statLife") == 0 ? PSCAL_LIFE
                  : strcmp(name, "statLifeMax") == 0 ? PSCAL_LIFEMAX
                  : strcmp(name, "statMana") == 0 ? PSCAL_MANA
                  : strcmp(name, "selectedItem") == 0 ? PSCAL_SELECTED : -1;
    }
    return -1;
}

/* TICK_SLOT_DIFF=1 probe: keep the original raw bytes of every decoded
 * player slot; at splice time the live (post-store) tree is diffed against a
 * fresh decode of those bytes to name the fields sim/store rewrote. Debug
 * only, never compiled out paths are gated on the env flag. */
static uint8_t **g_slotdiff_raw;
static size_t *g_slotdiff_len;
static int g_slotdiff_on = -1;
static int g_encmemo_on = -1;
static int32_t g_slotdiff_nslots;
static long g_slotdiff_lines;

static void slotdiff_save(tr_tick_player_pool_t *p, int32_t slot)
{
    size_t st, ln;
    if (g_slotdiff_on < 0)
        g_slotdiff_on = getenv("TICK_SLOT_DIFF") != NULL;
    if (!g_slotdiff_on || g_slotdiff_raw) return;
    g_slotdiff_nslots = p->count;
    g_slotdiff_raw = (uint8_t **)calloc((size_t)p->count, sizeof(*g_slotdiff_raw));
    g_slotdiff_len = (size_t *)calloc((size_t)p->count, sizeof(*g_slotdiff_len));
    if (!g_slotdiff_raw || !g_slotdiff_len) return;
    st = slot > 0 ? p->lazy_end[slot - 1] : p->lazy_start0;
    ln = p->lazy_end[slot] - st;
    g_slotdiff_raw[slot] = (uint8_t *)malloc(ln);
    if (!g_slotdiff_raw[slot]) return;
    memcpy(g_slotdiff_raw[slot], p->lazy_p + st, ln);
    g_slotdiff_len[slot] = ln;
}

static void slotdiff_print(const tr_ck_value_t *a, const tr_ck_value_t *b,
                           const char *path, int32_t slot);

static void slotdiff_print(const tr_ck_value_t *a, const tr_ck_value_t *b,
                           const char *path, int32_t slot)
{
    char npath[512];
    if (g_slotdiff_lines > 400) return;
    if (a->kind != b->kind) {
        fprintf(stderr, "SLOTDIFF s=%d %s kind %u -> %u\n", (int)slot, path,
                (unsigned)a->kind, (unsigned)b->kind);
        g_slotdiff_lines++;
        return;
    }
    switch (a->kind) {
    case TR_CK_KIND_OBJECT: {
        int32_t i;
        if (a->n != b->n) {
            fprintf(stderr, "SLOTDIFF s=%d %s nfields %d -> %d\n", (int)slot, path,
                    (int)a->n, (int)b->n);
            g_slotdiff_lines++;
            return;
        }
        for (i = 0; i < a->n; i++) {
            const tr_ck_value_t *bf = NULL;
            int32_t j;
            for (j = 0; j < b->n; j++) {
                if (b->u.object.names[j] && a->u.object.names[i]
                    && strcmp(b->u.object.names[j], a->u.object.names[i]) == 0) {
                    bf = &b->u.object.fields[j];
                    break;
                }
            }
            if (snprintf(npath, sizeof(npath), "%s.%s", path,
                         a->u.object.names[i]) >= (int)sizeof(npath))
                continue;
            if (!bf) {
                fprintf(stderr, "SLOTDIFF s=%d %s field missing in live tree\n",
                        (int)slot, npath);
                g_slotdiff_lines++;
                continue;
            }
            slotdiff_print(&a->u.object.fields[i], bf, npath, slot);
        }
        break;
    }
    case TR_CK_KIND_ARRAY:
    case TR_CK_KIND_LIST:
    case TR_CK_KIND_QUEUE:
    case TR_CK_KIND_HASHSET: {
        int32_t i;
        if (a->n != b->n) {
            fprintf(stderr, "SLOTDIFF s=%d %s count %d -> %d\n", (int)slot, path,
                    (int)a->n, (int)b->n);
            g_slotdiff_lines++;
            return;
        }
        for (i = 0; i < a->n; i++) {
            if (snprintf(npath, sizeof(npath), "%s[%d]", path, (int)i) < (int)sizeof(npath))
                slotdiff_print(&a->u.seq.items[i], &b->u.seq.items[i], npath, slot);
        }
        break;
    }
    case TR_CK_KIND_DICT:
        break;
    default: {
        int same = 0;
        char va[128], vb[128];
        va[0] = vb[0] = 0;
        switch (a->kind) {
        case TR_CK_KIND_BOOL:
            same = a->b == b->b;
            snprintf(va, sizeof(va), "%d", (int)a->b);
            snprintf(vb, sizeof(vb), "%d", (int)b->b);
            break;
        case TR_CK_KIND_I8:
            same = a->i8v == b->i8v;
            snprintf(va, sizeof(va), "%d", (int)a->i8v);
            snprintf(vb, sizeof(vb), "%d", (int)b->i8v);
            break;
        case TR_CK_KIND_U8:
            same = a->u8v == b->u8v;
            snprintf(va, sizeof(va), "%u", (unsigned)a->u8v);
            snprintf(vb, sizeof(vb), "%u", (unsigned)b->u8v);
            break;
        case TR_CK_KIND_I16:
            same = a->u.i16 == b->u.i16;
            snprintf(va, sizeof(va), "%d", (int)a->u.i16);
            snprintf(vb, sizeof(vb), "%d", (int)b->u.i16);
            break;
        case TR_CK_KIND_U16:
            same = a->u.u16 == b->u.u16;
            snprintf(va, sizeof(va), "%u", (unsigned)a->u.u16);
            snprintf(vb, sizeof(vb), "%u", (unsigned)b->u.u16);
            break;
        case TR_CK_KIND_I32:
            same = a->u.i32 == b->u.i32;
            snprintf(va, sizeof(va), "%d", (int)a->u.i32);
            snprintf(vb, sizeof(vb), "%d", (int)b->u.i32);
            break;
        case TR_CK_KIND_U32:
            same = a->u.u32 == b->u.u32;
            snprintf(va, sizeof(va), "%u", (unsigned)a->u.u32);
            snprintf(vb, sizeof(vb), "%u", (unsigned)b->u.u32);
            break;
        case TR_CK_KIND_I64:
            same = a->u.i64 == b->u.i64;
            snprintf(va, sizeof(va), "%lld", (long long)a->u.i64);
            snprintf(vb, sizeof(vb), "%lld", (long long)b->u.i64);
            break;
        case TR_CK_KIND_U64:
            same = a->u.u64 == b->u.u64;
            snprintf(va, sizeof(va), "%llu", (unsigned long long)a->u.u64);
            snprintf(vb, sizeof(vb), "%llu", (unsigned long long)b->u.u64);
            break;
        case TR_CK_KIND_F32:
            same = a->u.f32 == b->u.f32;
            snprintf(va, sizeof(va), "%.9g", (double)a->u.f32);
            snprintf(vb, sizeof(vb), "%.9g", (double)b->u.f32);
            break;
        case TR_CK_KIND_F64:
            same = a->u.f64 == b->u.f64;
            snprintf(va, sizeof(va), "%.17g", a->u.f64);
            snprintf(vb, sizeof(vb), "%.17g", b->u.f64);
            break;
        case TR_CK_KIND_STRING:
            same = a->u.str.len == b->u.str.len
                   && (!a->u.str.ptr || !b->u.str.ptr
                       ? a->u.str.ptr == b->u.str.ptr
                       : memcmp(a->u.str.ptr, b->u.str.ptr, (size_t)a->u.str.len) == 0);
            snprintf(va, sizeof(va), "len %d", (int)a->u.str.len);
            snprintf(vb, sizeof(vb), "len %d", (int)b->u.str.len);
            break;
        default:
            same = memcmp(&a->u, &b->u, sizeof(a->u)) == 0;
            break;
        }
        if (!same) {
            fprintf(stderr, "SLOTDIFF s=%d %s : %s -> %s\n", (int)slot, path, va, vb);
            g_slotdiff_lines++;
        }
        break;
    }
    }
}

static void slotdiff_check(tr_tick_checkpoint_t *ck, int32_t slot)
{
    tr_tick_player_pool_t *p = &ck->players;
    tr_ck_value_t a;
    bin_t sb;
    ck_ctx c;
    int rc;
    if (!g_slotdiff_raw || !g_slotdiff_raw[slot]) return;
    memset(&c, 0, sizeof(c));
    c.arena = p->lazy_arena;
    memset(&sb, 0, sizeof(sb));
    sb.p = g_slotdiff_raw[slot];
    sb.n = g_slotdiff_len[slot];
    sb.ctx = &c;
    memset(&a, 0, sizeof(a));
    rc = decode_value(&sb, &a, p->lazy_depth, p->lazy_elem_kind, p->lazy_elem);
    if (rc != TR_CK_OK || sb.o != g_slotdiff_len[slot]) {
        fprintf(stderr, "SLOTDIFF s=%d saved-copy decode rc=%d o=%zu n=%zu\n",
                (int)slot, rc, sb.o, g_slotdiff_len[slot]);
        g_slotdiff_lines++;
        return;
    }
    slotdiff_print(&a, &p->objects[slot], "player", slot);
}

static void *par_dec_thread(void *vp)
{
    par_dec_t *t = (par_dec_t *)vp;
    ck_ctx c;
    int32_t s;
    memset(&c, 0, sizeof(c));
    c.arena = t->arena;
    c.err = t->err;
    c.err_cap = sizeof(t->err);
    c.value_count = &t->values;
    t->rc = TR_CK_OK;
    for (s = t->a; s < t->b; s++) {
        bin_t sb;
        memset(&sb, 0, sizeof(sb));
        sb.p = t->p;
        sb.n = t->n;
        sb.o = s > 0 ? t->end[s - 1] : t->start0;
        sb.ctx = &c;
        c.err_code = TR_CK_OK;
        if (decode_value(&sb, &t->items[s], t->depth, t->elem_kind, t->elem) != TR_CK_OK) {
            t->rc = c.err_code ? c.err_code : TR_CK_ERR_SCHEMA;
            break;
        }
        if (sb.o != t->end[s]) {
            fail(&c, TR_CK_ERR_SCHEMA, "slot trailing bytes");
            t->rc = c.err_code;
            break;
        }
    }
    return NULL;
}

/* Decode the entity array payload PB into V on threads; 0 when the serial
 * path must run (unexpected shape), 1 when V is filled (or errored). */
static int decode_entity_array_parallel(ck_ctx *ctx, bin_t *pb, tr_ck_value_t *v,
                                        int expected_kind, const char *expected_clr,
                                        int depth)
{
    par_dec_t pt[16];
    pthread_t th[16];
    int npt;
    int32_t nslots;
    uint8_t kind;
    char elem_clr[512];
    const char *elem = NULL;
    int elem_kind = -1;
    size_t *end = NULL;
    size_t hdr_end = 0;
    bin_t b = *pb;
    int32_t s;
    int i;
    int rc = 0;
    memset(v, 0, sizeof(*v));
    kind = rd_u8(&b);
    if (ctx->err_code != TR_CK_OK) return 0;
    if (kind != TR_CK_KIND_ARRAY)
        return 0;
    if (expected_kind >= 0 && !kind_ok(kind, expected_kind, expected_clr))
        return 0;
    v->kind = (uint8_t)kind;
    count_value(ctx);
    if (rd_str_intern(&b, expected_clr, &v->u.seq.type_name, &v->u.seq.type_len) != TR_CK_OK)
        return 0;
    if (!v->u.seq.type_name)
        return 0;
    if (expected_clr && expected_clr[0]) {
        if (v->u.seq.type_name != expected_clr && !type_eq(v->u.seq.type_name, expected_clr))
            return 0;
        if (strip_array_clr(expected_clr, elem_clr, sizeof(elem_clr)) != 0)
            return 0;
        elem = elem_clr;
        elem_kind = kind_from_clr(elem);
        if (elem_kind == 255)
            return 0;
    }
    {
        int32_t r = rd_i32(&b);
        int32_t k;
        int32_t *lens;
        size_t total = 1;
        if (ctx->err_code != TR_CK_OK) return 0;
        if (r < 1 || r > 8) return 0;
        lens = (int32_t *)arena_alloc(ctx, (size_t)r * sizeof(int32_t), 4);
        if (!lens) return 1;
        for (k = 0; k < r; k++) {
            int32_t L = rd_i32(&b);
            if (ctx->err_code != TR_CK_OK) return 0;
            if (L < 0) return 0;
            lens[k] = L;
            if (L != 0 && total > (size_t)TR_TICK_MAX_ARRAY / (size_t)L) return 0;
            total *= (size_t)L;
        }
        if (total > (size_t)TR_TICK_MAX_ARRAY) return 0;
        v->u.seq.rank = r;
        v->u.seq.lengths = lens;
        nslots = (int32_t)total;
        v->n = nslots;
    }
    if (nslots <= 0) return 0; /* serial path handles empty arrays */
    hdr_end = b.o;
    v->u.seq.items = (tr_ck_value_t *)arena_alloc(ctx, (size_t)nslots * sizeof(tr_ck_value_t), 8);
    if (!v->u.seq.items) return 1;
    memset(v->u.seq.items, 0, (size_t)nslots * sizeof(tr_ck_value_t));
    /* Pass 1: slot boundaries (no allocation, no tree). The col index
     * built before the unpack walked this payload already: copy it. */
    end = (size_t *)malloc((size_t)nslots * sizeof(*end));
    if (!end) return 0;
    if (!col_bounds_copy(pb, hdr_end, nslots, end)) {
        for (s = 0; s < nslots; s++) {
            if (skip_value(&b, depth + 1) != TR_CK_OK) goto fallback;
            end[s] = b.o;
        }
        if (b.o != pb->n) goto fallback;
    }
    /* Lazy: keep the slots as raw byte ranges; the pool decodes them on
     * first bind or splice. The arena holds everything, so the handoff is
     * just the pointers. */
    if (player_lazy_enabled() && decode_thread_count() != 0 && elem
        && strcmp(elem, "Terraria.Player") == 0) {
        char *ecopy = (char *)arena_alloc(ctx, strlen(elem) + 1, 8);
        size_t *endcopy;
        if (!ecopy) return 1;
        memcpy(ecopy, elem, strlen(elem) + 1);
        endcopy = (size_t *)arena_alloc(ctx, (size_t)nslots * sizeof(*endcopy), 8);
        if (!endcopy) return 1;
        memcpy(endcopy, end, (size_t)nslots * sizeof(*endcopy));
        g_player_lazy.valid = 1;
        g_player_lazy.nslots = nslots;
        g_player_lazy.end = endcopy;
        g_player_lazy.start0 = hdr_end;
        g_player_lazy.depth = depth;
        g_player_lazy.elem_kind = elem_kind;
        g_player_lazy.elem = ecopy;
        g_player_lazy.arena = ctx->arena;
        g_player_lazy.payload = pb->p;
        g_player_lazy.payload_n = pb->n;
        rc = 1;
        goto done;
    }
    /* Pass 2: decode the slots on threads. */
    memset(pt, 0, sizeof(pt));
    npt = decode_thread_count();
    if (npt == 0) goto fallback;
    if (npt > nslots) npt = nslots;
    if (npt > 16) npt = 16;
    for (i = 0; i < npt; i++) {
        memset(&pt[i], 0, sizeof(pt[i]));
        pt[i].arena = ctx->arena;
        pt[i].p = pb->p;
        pt[i].n = pb->n;
        pt[i].items = v->u.seq.items;
        pt[i].end = end;
        pt[i].start0 = hdr_end;
        pt[i].a = (int32_t)((int64_t)nslots * i / npt);
        pt[i].b = (int32_t)((int64_t)nslots * (i + 1) / npt);
        pt[i].depth = depth + 1;
        pt[i].elem_kind = elem_kind;
        pt[i].elem = elem;
        pt[i].rc = TR_CK_OK;
    }
    for (i = 1; i < npt; i++)
        if (pthread_create(&th[i], NULL, par_dec_thread, &pt[i]) != 0)
            par_dec_thread(&pt[i]), th[i] = 0;
    par_dec_thread(&pt[0]);
    for (i = 1; i < npt; i++)
        if (th[i]) pthread_join(th[i], NULL);
    for (i = 0; i < npt; i++) {
        if (pt[i].rc != TR_CK_OK) {
            fail(ctx, pt[i].rc, "%s", pt[i].err[0] ? pt[i].err : "slot decode failed");
            goto done;
        }
        if (ctx->value_count) *ctx->value_count += pt[i].values;
    }
    rc = 1;
    goto done;
fallback:
    /* Re-run the serial decode from the payload start; V is overwritten. */
    memset(v, 0, sizeof(*v));
    {
        bin_t sb = *pb;
        sb.o = 0;
        if (decode_value(&sb, v, depth, expected_kind, expected_clr) != TR_CK_OK)
            rc = 1;
    }
done:
    free(end);
    return rc;
}

static int unpack_section(ck_ctx *ctx, const uint8_t *data, size_t n, tr_ck_section_t *sec,
                          int sec_index, const uint8_t digest[TR_CK_DIGEST_LEN])
{
    bin_t b;
    uint32_t magic;
    uint32_t ver;
    int32_t count;
    int32_t i;
    const char *prev = NULL;
    memset(sec, 0, sizeof(*sec));
    sec->bytes = data;
    sec->size = n;
    memcpy(sec->digest, digest, TR_CK_DIGEST_LEN);
    tr_ck_hex32(sec->digest, sec->digest_hex);
    b.p = data;
    b.n = n;
    b.o = 0;
    b.ctx = ctx;
    magic = rd_u32(&b);
    ver = rd_u32(&b);
    count = rd_i32(&b);
    if (ctx->err_code != TR_CK_OK) return ctx->err_code;
    if (magic != TR_CK_SECTION_MAGIC)
        return fail(ctx, TR_CK_ERR_SCHEMA, "bad section magic");
    if (ver != 1)
        return fail(ctx, TR_CK_ERR_SCHEMA, "unsupported section version %u", ver);
    if (count < 0) return fail(ctx, TR_CK_ERR_SCHEMA, "negative field count");
    if (count != tr_tick_packed_count(sec_index))
        return fail(ctx, TR_CK_ERR_NAME, "%s field count %d want %d",
                    k_bin_names[sec_index], (int)count, (int)tr_tick_packed_count(sec_index));
    sec->field_count = count;
    if (count > 0) {
        sec->fields = (tr_ck_field_t *)arena_alloc(ctx, (size_t)count * sizeof(tr_ck_field_t), 8);
        if (!sec->fields) return ctx->err_code;
        memset(sec->fields, 0, (size_t)count * sizeof(tr_ck_field_t));
    }
    for (i = 0; i < count; i++) {
        tr_ck_field_t *f = &sec->fields[i];
        bin_t pb;
        uint8_t ek;
        const char *clr;
        const char *want = tr_tick_packed_name(sec_index, i);
        if (rd_str_intern(&b, want, &f->name, &f->name_len) != TR_CK_OK) return ctx->err_code;
        if (!f->name) return fail(ctx, TR_CK_ERR_NAME, "null field name");
        if (rd_payload(&b, &f->bytes, &f->size) != TR_CK_OK) return ctx->err_code;
        if (prev && strcmp(prev, f->name) >= 0)
            return fail(ctx, TR_CK_ERR_ORDER, "section fields are not strictly increasing: '%s' then '%s'",
                        prev, f->name);
        prev = f->name;
        if (!want || f->name != want) {
            if (!want || strcmp(f->name, want) != 0)
                return fail(ctx, TR_CK_ERR_NAME, "%s field %d got '%s' want '%s'",
                            k_bin_names[sec_index], (int)i, f->name, want ? want : "<null>");
            f->name = want;
        }
        ek = tr_tick_packed_kind(sec_index, i);
        clr = tr_tick_packed_clr(sec_index, i);
        if (ek == 255)
            return fail(ctx, TR_CK_ERR_UNKNOWN, "packed field not in schema tables: %s", f->name);
        pb.p = f->bytes;
        pb.n = f->size;
        pb.o = 0;
        pb.ctx = ctx;
        if (sec_index == 3
            && collections_pool_name(f->name, f->name_len)
            && decode_entity_array_parallel(ctx, &pb, &f->value, (int)ek, clr, 0)) {
            /* The parallel path consumed the payload (or errored). */
            if (ctx->err_code != TR_CK_OK) return ctx->err_code;
            pb.o = pb.n;
        } else if (decode_value(&pb, &f->value, 0, (int)ek, clr) != TR_CK_OK) {
            return ctx->err_code;
        }
        if (pb.o != pb.n)
            return fail(ctx, TR_CK_ERR_SCHEMA, "trailing bytes in field %s", f->name);
    }
    if (b.o != b.n)
        return fail(ctx, TR_CK_ERR_SCHEMA, "trailing section bytes");
    return TR_CK_OK;
}

static int pack_section(ck_ctx *ctx, const tr_ck_section_t *sec, bout_t *out);

int tr_tick_section_sha256(const tr_ck_section_t *sec, tr_ck_arena_t *arena,
                           uint8_t digest[TR_CK_DIGEST_LEN], char *err, size_t err_cap)
{
    ck_ctx ctx;
    bout_t out;
    size_t aligned;
    int rc;
    if (!sec || !arena || !digest) return TR_CK_ERR_ARG;
    memset(&ctx, 0, sizeof(ctx));
    ctx.arena = arena;
    ctx.err = err;
    ctx.err_cap = err_cap;
    if (err && err_cap) err[0] = 0;
    aligned = (arena->used + 7u) & ~(size_t)7u;
    if (aligned >= arena->cap)
        return fail(&ctx, TR_CK_ERR_ARENA, "section pack buffer empty");
    out.p = (uint8_t *)arena->base + aligned;
    out.n = arena->cap - aligned;
    out.o = 0;
    out.ctx = &ctx;
    rc = pack_section(&ctx, sec, &out);
    if (rc == TR_CK_OK)
        tr_ck_sha256(out.p, out.o, digest);
    return rc;
}

static int pack_section(ck_ctx *ctx, const tr_ck_section_t *sec, bout_t *out)
{
    int32_t i;
    bout_t field;
    out->o = 0;
    if (wr_u32(out, TR_CK_SECTION_MAGIC) != TR_CK_OK) return ctx->err_code;
    if (wr_u32(out, 1) != TR_CK_OK) return ctx->err_code;
    if (wr_i32(out, sec->field_count) != TR_CK_OK) return ctx->err_code;
    field.ctx = ctx;
    for (i = 0; i < sec->field_count; i++) {
        const tr_ck_field_t *f = &sec->fields[i];
        if (wr_str(out, f->name, f->name_len) != TR_CK_OK) return ctx->err_code;
        if (out->o + 4 > out->n)
            return fail(ctx, TR_CK_ERR_ARENA, "encode buffer exhausted before field payload");
        field.p = out->p + out->o + 4;
        field.n = out->n - (out->o + 4);
        field.o = 0;
        if (encode_value(&field, &f->value) != TR_CK_OK) return ctx->err_code;
        if (field.o > (size_t)INT32_MAX)
            return fail(ctx, TR_CK_ERR_SCHEMA, "field payload too large");
        if (wr_i32(out, (int32_t)field.o) != TR_CK_OK) return ctx->err_code;
        out->o += field.o;
    }
    return TR_CK_OK;
}

static const tr_ck_field_t *find_field(const tr_ck_section_t *sec, const char *name)
{
    int32_t i;
    for (i = 0; i < sec->field_count; i++) {
        if (strcmp(sec->fields[i].name, name) == 0) return &sec->fields[i];
    }
    return NULL;
}

static int extract_urand(ck_ctx *ctx, const tr_ck_value_t *v, tr_unified_random_t *out, const char *path)
{
    int32_t i;
    int got_seed = 0, got_i = 0, got_p = 0;
    if (v->kind != TR_CK_KIND_OBJECT)
        return fail(ctx, TR_CK_ERR_SCHEMA, "%s is not an object", path);
    memset(out, 0, sizeof(*out));
    for (i = 0; i < v->n; i++) {
        const char *name = v->u.object.names[i];
        const tr_ck_value_t *f = &v->u.object.fields[i];
        if (strcmp(name, "SeedArray") == 0) {
            int32_t k;
            if (f->kind != TR_CK_KIND_ARRAY || f->u.seq.rank != 1 || f->n != 56)
                return fail(ctx, TR_CK_ERR_SCHEMA, "%s.SeedArray must be int[56]", path);
            for (k = 0; k < 56; k++) {
                if (f->u.seq.items[k].kind != TR_CK_KIND_I32)
                    return fail(ctx, TR_CK_ERR_SCHEMA, "%s.SeedArray[%d] is not i32", path, (int)k);
                out->r.seed_array[k] = f->u.seq.items[k].u.i32;
            }
            got_seed = 1;
        } else if (strcmp(name, "inext") == 0) {
            if (f->kind != TR_CK_KIND_I32)
                return fail(ctx, TR_CK_ERR_SCHEMA, "%s.inext is not i32", path);
            out->r.inext = f->u.i32;
            got_i = 1;
        } else if (strcmp(name, "inextp") == 0) {
            if (f->kind != TR_CK_KIND_I32)
                return fail(ctx, TR_CK_ERR_SCHEMA, "%s.inextp is not i32", path);
            out->r.inextp = f->u.i32;
            got_p = 1;
        }
    }
    if (!got_seed || !got_i || !got_p)
        return fail(ctx, TR_CK_ERR_SCHEMA, "%s missing UnifiedRandom fields", path);
    return TR_CK_OK;
}

static const tr_ck_value_t *obj_field(const tr_ck_value_t *v, const char *name)
{
    int32_t i;
    if (!v || v->kind != TR_CK_KIND_OBJECT) return NULL;
    for (i = 0; i < v->n; i++) {
        if (v->u.object.names[i] && strcmp(v->u.object.names[i], name) == 0)
            return &v->u.object.fields[i];
    }
    return NULL;
}

static int obj_bool(const tr_ck_value_t *v, const char *name, uint8_t *out)
{
    const tr_ck_value_t *f = obj_field(v, name);
    if (!f || f->kind != TR_CK_KIND_BOOL) return 0;
    *out = f->b;
    return 1;
}

static int obj_i32(const tr_ck_value_t *v, const char *name, int32_t *out)
{
    const tr_ck_value_t *f = obj_field(v, name);
    if (!f || f->kind != TR_CK_KIND_I32) return 0;
    *out = f->u.i32;
    return 1;
}

static int obj_f32(const tr_ck_value_t *v, const char *name, float *out)
{
    const tr_ck_value_t *f = obj_field(v, name);
    if (!f || f->kind != TR_CK_KIND_F32) return 0;
    *out = f->u.f32;
    return 1;
}

static int obj_vec2(const tr_ck_value_t *v, const char *name, float *x, float *y)
{
    const tr_ck_value_t *f = obj_field(v, name);
    if (!f || f->kind != TR_CK_KIND_VEC2) return 0;
    *x = f->u.vec2.x;
    *y = f->u.vec2.y;
    return 1;
}

static void copy_f32_arr(const tr_ck_value_t *v, const char *name, float **dst, int n, size_t idx)
{
    const tr_ck_value_t *f = obj_field(v, name);
    int32_t i;
    if (!f || f->kind != TR_CK_KIND_ARRAY) return;
    for (i = 0; i < n && i < f->n; i++) {
        if (f->u.seq.items[i].kind == TR_CK_KIND_F32)
            dst[i][idx] = f->u.seq.items[i].u.f32;
    }
}

static void copy_i32_arr(const tr_ck_value_t *v, const char *name, int32_t **dst, int n, size_t idx)
{
    const tr_ck_value_t *f = obj_field(v, name);
    int32_t i;
    if (!f || f->kind != TR_CK_KIND_ARRAY) return;
    for (i = 0; i < n && i < f->n; i++) {
        if (f->u.seq.items[i].kind == TR_CK_KIND_I32)
            dst[i][idx] = f->u.seq.items[i].u.i32;
    }
}

static void *zalloc(ck_ctx *ctx, size_t n, size_t align)
{
    void *p = arena_alloc(ctx, n, align);
    if (p && n) memset(p, 0, n);
    return p;
}

static int extract_entity_array(ck_ctx *ctx, const tr_ck_section_t *sec, const char *name,
                                tr_ck_value_t **objects, int32_t *count)
{
    const tr_ck_field_t *f = find_field(sec, name);
    if (!f) return fail(ctx, TR_CK_ERR_SCHEMA, "missing entity array %s", name);
    if (f->value.kind == TR_CK_KIND_NULL) {
        *objects = NULL;
        *count = 0;
        return TR_CK_OK;
    }
    if (f->value.kind != TR_CK_KIND_ARRAY || f->value.u.seq.rank != 1)
        return fail(ctx, TR_CK_ERR_SCHEMA, "%s is not a rank-1 array", name);
    *objects = f->value.u.seq.items;
    *count = f->value.n;
    return TR_CK_OK;
}

static int extract_npcs(ck_ctx *ctx, tr_tick_checkpoint_t *ck)
{
    tr_tick_npc_pool_t *p = &ck->npcs;
    int32_t i;
    if (extract_entity_array(ctx, &ck->bin_section[3], "Main.npc", &p->objects, &p->count) != TR_CK_OK)
        return ctx->err_code;
    if (p->count <= 0) return TR_CK_OK;
    {
        size_t n = (size_t)p->count;
        p->active = (uint8_t *)zalloc(ctx, n, 1);
        p->type = (int32_t *)zalloc(ctx, n * sizeof(int32_t), 4);
        p->net_id = (int32_t *)zalloc(ctx, n * sizeof(int32_t), 4);
        p->ai_style = (int32_t *)zalloc(ctx, n * sizeof(int32_t), 4);
        p->position_x = (float *)zalloc(ctx, n * sizeof(float), 4);
        p->position_y = (float *)zalloc(ctx, n * sizeof(float), 4);
        p->velocity_x = (float *)zalloc(ctx, n * sizeof(float), 4);
        p->velocity_y = (float *)zalloc(ctx, n * sizeof(float), 4);
        p->old_position_x = (float *)zalloc(ctx, n * sizeof(float), 4);
        p->old_position_y = (float *)zalloc(ctx, n * sizeof(float), 4);
        p->old_velocity_x = (float *)zalloc(ctx, n * sizeof(float), 4);
        p->old_velocity_y = (float *)zalloc(ctx, n * sizeof(float), 4);
        p->width = (int32_t *)zalloc(ctx, n * sizeof(int32_t), 4);
        p->height = (int32_t *)zalloc(ctx, n * sizeof(int32_t), 4);
        p->life = (int32_t *)zalloc(ctx, n * sizeof(int32_t), 4);
        p->life_max = (int32_t *)zalloc(ctx, n * sizeof(int32_t), 4);
        p->damage = (int32_t *)zalloc(ctx, n * sizeof(int32_t), 4);
        p->defense = (int32_t *)zalloc(ctx, n * sizeof(int32_t), 4);
        p->target = (int32_t *)zalloc(ctx, n * sizeof(int32_t), 4);
        p->time_left = (int32_t *)zalloc(ctx, n * sizeof(int32_t), 4);
        p->direction = (int32_t *)zalloc(ctx, n * sizeof(int32_t), 4);
        p->direction_y = (int32_t *)zalloc(ctx, n * sizeof(int32_t), 4);
        p->sprite_direction = (int32_t *)zalloc(ctx, n * sizeof(int32_t), 4);
        p->gravity = (float *)zalloc(ctx, n * sizeof(float), 4);
        p->max_fall_speed = (float *)zalloc(ctx, n * sizeof(float), 4);
        p->scale = (float *)zalloc(ctx, n * sizeof(float), 4);
        p->rotation = (float *)zalloc(ctx, n * sizeof(float), 4);
        p->flags = (uint64_t *)zalloc(ctx, n * sizeof(uint64_t), 8);
        for (i = 0; i < TR_NPC_AI_VALUES; i++)
            p->ai[i] = (float *)zalloc(ctx, n * sizeof(float), 4);
        for (i = 0; i < TR_NPC_AI_VALUES; i++)
            p->local_ai[i] = (float *)zalloc(ctx, n * sizeof(float), 4);
        for (i = 0; i < TR_MAX_NPC_BUFFS; i++) {
            p->buff_type[i] = (int32_t *)zalloc(ctx, n * sizeof(int32_t), 4);
            p->buff_time[i] = (int32_t *)zalloc(ctx, n * sizeof(int32_t), 4);
        }
        if (ctx->err_code != TR_CK_OK) return ctx->err_code;
    }
    for (i = 0; i < p->count; i++) {
        const tr_ck_value_t *obj = &p->objects[i];
        size_t idx = tr_tick_entity_index(i, p->count);
        uint8_t active = 0, b = 0;
        if (obj->kind != TR_CK_KIND_OBJECT) continue;
        if (obj_bool(obj, "active", &active)) p->active[idx] = active;
        obj_i32(obj, "type", &p->type[idx]);
        obj_i32(obj, "netID", &p->net_id[idx]);
        obj_i32(obj, "aiStyle", &p->ai_style[idx]);
        obj_vec2(obj, "position", &p->position_x[idx], &p->position_y[idx]);
        obj_vec2(obj, "velocity", &p->velocity_x[idx], &p->velocity_y[idx]);
        obj_vec2(obj, "oldPosition", &p->old_position_x[idx], &p->old_position_y[idx]);
        obj_vec2(obj, "oldVelocity", &p->old_velocity_x[idx], &p->old_velocity_y[idx]);
        obj_i32(obj, "width", &p->width[idx]);
        obj_i32(obj, "height", &p->height[idx]);
        obj_i32(obj, "life", &p->life[idx]);
        obj_i32(obj, "lifeMax", &p->life_max[idx]);
        obj_i32(obj, "damage", &p->damage[idx]);
        obj_i32(obj, "defense", &p->defense[idx]);
        obj_i32(obj, "target", &p->target[idx]);
        obj_i32(obj, "timeLeft", &p->time_left[idx]);
        obj_i32(obj, "direction", &p->direction[idx]);
        obj_i32(obj, "directionY", &p->direction_y[idx]);
        obj_i32(obj, "spriteDirection", &p->sprite_direction[idx]);
        obj_f32(obj, "vanillaGravity", &p->gravity[idx]);
        obj_f32(obj, "vanillaMaxFallSpeed", &p->max_fall_speed[idx]);
        obj_f32(obj, "scale", &p->scale[idx]);
        obj_f32(obj, "rotation", &p->rotation[idx]);
        copy_f32_arr(obj, "ai", p->ai, TR_NPC_AI_VALUES, idx);
        copy_f32_arr(obj, "localAI", p->local_ai, TR_NPC_AI_VALUES, idx);
        copy_i32_arr(obj, "buffType", p->buff_type, TR_MAX_NPC_BUFFS, idx);
        copy_i32_arr(obj, "buffTime", p->buff_time, TR_MAX_NPC_BUFFS, idx);
        if (p->active[idx]) p->flags[idx] |= TR_ENTITY_ACTIVE;
        if (obj_bool(obj, "CanBeReplacedByOtherNPCs", &b) && b) p->flags[idx] |= TR_NPC_REPLACEABLE;
        if (obj_bool(obj, "noGravity", &b) && b) p->flags[idx] |= TR_NPC_NO_GRAVITY;
        if (obj_bool(obj, "noTileCollide", &b) && b) p->flags[idx] |= TR_NPC_NO_TILE_COLLIDE;
        if (obj_bool(obj, "collideX", &b) && b) p->flags[idx] |= TR_NPC_COLLIDE_X;
        if (obj_bool(obj, "collideY", &b) && b) p->flags[idx] |= TR_NPC_COLLIDE_Y;
        if (obj_bool(obj, "wet", &b) && b) p->flags[idx] |= TR_NPC_WET;
        if (obj_bool(obj, "lavaWet", &b) && b) p->flags[idx] |= TR_NPC_LAVA_WET;
        if (obj_bool(obj, "honeyWet", &b) && b) p->flags[idx] |= TR_NPC_HONEY_WET;
        if (obj_bool(obj, "shimmerWet", &b) && b) p->flags[idx] |= TR_NPC_SHIMMER_WET;
        if (obj_bool(obj, "friendly", &b) && b) p->flags[idx] |= TR_NPC_FRIENDLY;
        if (obj_bool(obj, "boss", &b) && b) p->flags[idx] |= TR_NPC_BOSS;
    }
    return TR_CK_OK;
}

/* Read the 12 load scalars of one player slot straight from the raw object
 * bytes (lazy pools keep no tree). The walk mirrors the OBJECT case of
 * decode_value -- same intern path for the names -- and decodes only the
 * matched fields; everything else is skipped. Returns the stream offset for
 * the caller's trailing check. */
static size_t players_slot_scalars_raw(ck_ctx *ctx, const uint8_t *p, size_t n, size_t o,
                                       tr_tick_player_pool_t *pl, size_t idx, int depth,
                                       size_t end_off)
{
    bin_t sb;
    ck_ctx c;
    uint8_t kind;
    int32_t nfields, i;
    int building, use_memo;
    memset(&c, 0, sizeof(c));
    c.arena = ctx->arena;
    c.err = ctx->err;
    c.err_cap = ctx->err_cap;
    memset(&sb, 0, sizeof(sb));
    sb.p = p;
    sb.n = n;
    sb.o = o;
    sb.ctx = &c;
    kind = rd_u8(&sb);
    if (c.err_code) return 0;
    if (kind != TR_CK_KIND_OBJECT) {
        fail(&c, TR_CK_ERR_SCHEMA, "lazy player slot is kind %u", (unsigned)kind);
        return 0;
    }
    {
        const char *cls;
        int32_t clen;
        if (rd_str_intern(&sb, NULL, &cls, &clen) != TR_CK_OK) return 0;
    }
    nfields = rd_i32(&sb);
    if (c.err_code) return 0;
    building = g_pslot_memo.payload != p;
    use_memo = !building;
    if (building) {
        /* First slot of this payload: record the ordinals as we walk. */
        g_pslot_memo.payload = NULL; /* valid only once the slot completes */
        g_pslot_memo.nfields = nfields;
        g_pslot_memo.name = (const char **)arena_alloc(ctx, (size_t)nfields * sizeof(*g_pslot_memo.name), 8);
        g_pslot_memo.len = arena_alloc(ctx, (size_t)nfields * sizeof(*g_pslot_memo.len), 8);
        g_pslot_memo.id = arena_alloc(ctx, (size_t)nfields * sizeof(*g_pslot_memo.id), 8);
        if (!g_pslot_memo.name || !g_pslot_memo.len || !g_pslot_memo.id) return 0;
    } else if (g_pslot_memo.nfields != nfields) {
        use_memo = 0;
    }
    for (i = 0; i < nfields; i++) {
        const char *name;
        int32_t nlen;
        tr_ck_value_t v;
        int id;
        if (use_memo) {
            int32_t n2 = rd_i32(&sb);
            const uint8_t *raw;
            if (c.err_code) return 0;
            if (n2 < 0) {
                /* rd_str_intern's reports, reached the record path's way */
                if (n2 < -1)
                    fail(&c, TR_CK_ERR_SCHEMA, "invalid string length %d", (int)n2);
                else
                    fail(&c, TR_CK_ERR_NAME, "null lazy player field name");
                return 0;
            }
            raw = rd_raw(&sb, (size_t)n2);
            if (!raw && n2 > 0) return 0;
            if (n2 == g_pslot_memo.len[i]
                && (n2 == 0 || memcmp(raw, g_pslot_memo.name[i], (size_t)n2) == 0)) {
                id = g_pslot_memo.id[i];
                name = g_pslot_memo.name[i];
            } else {
                /* This slot's field order differs from the record: intern
                 * and match by name from here on, like the first slot. */
                name = arena_str(&c, raw, n2);
                if (!name) {
                    fail(&c, TR_CK_ERR_NAME, "null lazy player field name");
                    return 0;
                }
                use_memo = 0;
                id = pslot_scalar_id(name);
            }
        } else {
            if (rd_str_intern(&sb, NULL, &name, &nlen) != TR_CK_OK) return 0;
            if (!name) {
                fail(&c, TR_CK_ERR_NAME, "null lazy player field name");
                return 0;
            }
            id = pslot_scalar_id(name);
            if (building) {
                g_pslot_memo.name[i] = name;
                g_pslot_memo.len[i] = nlen;
                g_pslot_memo.id[i] = id;
            }
        }
        switch (id) {
        case PSCAL_POSITION:
        case PSCAL_VELOCITY: {
            float *x = id == PSCAL_POSITION ? &pl->position_x[idx] : &pl->velocity_x[idx];
            float *y = id == PSCAL_POSITION ? &pl->position_y[idx] : &pl->velocity_y[idx];
            if (decode_value(&sb, &v, depth + 1, -1, NULL) != TR_CK_OK) return 0;
            if (v.kind == TR_CK_KIND_VEC2) {
                *x = v.u.vec2.x;
                *y = v.u.vec2.y;
            }
            break;
        }
        case PSCAL_ACTIVE:
            if (decode_value(&sb, &v, depth + 1, -1, NULL) != TR_CK_OK) return 0;
            if (v.kind == TR_CK_KIND_BOOL) pl->active[idx] = v.b;
            break;
        case PSCAL_WHOAMI:
            if (decode_value(&sb, &v, depth + 1, -1, NULL) != TR_CK_OK) return 0;
            if (v.kind == TR_CK_KIND_I32) pl->who_am_i[idx] = v.u.i32;
            break;
        case PSCAL_WIDTH:
            if (decode_value(&sb, &v, depth + 1, -1, NULL) != TR_CK_OK) return 0;
            if (v.kind == TR_CK_KIND_I32) pl->width[idx] = v.u.i32;
            break;
        case PSCAL_HEIGHT:
            if (decode_value(&sb, &v, depth + 1, -1, NULL) != TR_CK_OK) return 0;
            if (v.kind == TR_CK_KIND_I32) pl->height[idx] = v.u.i32;
            break;
        case PSCAL_DIRECTION:
            if (decode_value(&sb, &v, depth + 1, -1, NULL) != TR_CK_OK) return 0;
            if (v.kind == TR_CK_KIND_I32) pl->direction[idx] = v.u.i32;
            break;
        case PSCAL_LIFE:
            if (decode_value(&sb, &v, depth + 1, -1, NULL) != TR_CK_OK) return 0;
            if (v.kind == TR_CK_KIND_I32) pl->stat_life[idx] = v.u.i32;
            break;
        case PSCAL_LIFEMAX:
            if (decode_value(&sb, &v, depth + 1, -1, NULL) != TR_CK_OK) return 0;
            if (v.kind == TR_CK_KIND_I32) pl->stat_life_max[idx] = v.u.i32;
            break;
        case PSCAL_MANA:
            if (decode_value(&sb, &v, depth + 1, -1, NULL) != TR_CK_OK) return 0;
            if (v.kind == TR_CK_KIND_I32) pl->stat_mana[idx] = v.u.i32;
            break;
        case PSCAL_SELECTED:
            if (decode_value(&sb, &v, depth + 1, -1, NULL) != TR_CK_OK) return 0;
            if (v.kind == TR_CK_KIND_I32) pl->selected_item[idx] = v.u.i32;
            break;
        default:
            if (skip_value(&sb, depth + 1) != TR_CK_OK) return 0;
            break;
        }
        if (c.err_code) return 0;
    }
    if (sb.o != end_off) {
        fail(&c, TR_CK_ERR_SCHEMA, "lazy player slot trailing bytes");
        return 0;
    }
    if (building) g_pslot_memo.payload = p;
    return sb.o;
}

/* Offset of the top-level "whoAmI" i32 payload within a slot's raw range,
 * or (size_t)-1 when the field is missing or not a plain I32. The field
 * walk mirrors tr_tick_player_pool_patch_bool. */
static size_t player_whoami_off(const tr_tick_player_pool_t *p, int32_t slot)
{
    ck_ctx c;
    bin_t sb;
    const char *clr;
    int32_t clen, nfields, i;
    size_t base = slot > 0 ? p->lazy_end[slot - 1] : p->lazy_start0;

    memset(&c, 0, sizeof(c));
    c.arena = p->lazy_arena;
    memset(&sb, 0, sizeof(sb));
    sb.p = p->lazy_p;
    sb.n = p->lazy_n;
    sb.o = base;
    sb.ctx = &c;
    if (rd_u8(&sb) != TR_CK_KIND_OBJECT) return (size_t)-1;
    if (rd_str_intern(&sb, NULL, &clr, &clen) != TR_CK_OK) return (size_t)-1;
    nfields = rd_i32(&sb);
    if (c.err_code) return (size_t)-1;
    for (i = 0; i < nfields; i++) {
        const char *fname;
        int32_t nlen;
        size_t vo;
        uint8_t kind;
        if (rd_str_intern(&sb, NULL, &fname, &nlen) != TR_CK_OK) return (size_t)-1;
        if (!fname) return (size_t)-1;
        vo = sb.o;
        kind = rd_u8(&sb);
        if (c.err_code) return (size_t)-1;
        if (strcmp(fname, "whoAmI") == 0)
            return kind == TR_CK_KIND_I32 ? vo + 1 - base : (size_t)-1;
        sb.o = vo;
        if (skip_value(&sb, p->lazy_depth + 1) != TR_CK_OK) return (size_t)-1;
    }
    return (size_t)-1;
}

/* Arena span of the prototype's decoded tree [lo, hi), offsets into
 * lazy_arena; valid only while no other allocation interleaved. */
static size_t s_proto_lo, s_proto_hi;
static int s_proto_ok;

static int extract_players(ck_ctx *ctx, tr_tick_checkpoint_t *ck)
{
    tr_tick_player_pool_t *p = &ck->players;
    int32_t i;
    if (extract_entity_array(ctx, &ck->bin_section[3], "Main.player", &p->objects, &p->count) != TR_CK_OK)
        return ctx->err_code;
    if (p->count <= 0) return TR_CK_OK;
    {
        size_t n = (size_t)p->count;
        p->active = (uint8_t *)zalloc(ctx, n, 1);
        p->type = (int32_t *)zalloc(ctx, n * sizeof(int32_t), 4);
        p->who_am_i = (int32_t *)zalloc(ctx, n * sizeof(int32_t), 4);
        p->width = (int32_t *)zalloc(ctx, n * sizeof(int32_t), 4);
        p->height = (int32_t *)zalloc(ctx, n * sizeof(int32_t), 4);
        p->direction = (int32_t *)zalloc(ctx, n * sizeof(int32_t), 4);
        p->stat_life = (int32_t *)zalloc(ctx, n * sizeof(int32_t), 4);
        p->stat_life_max = (int32_t *)zalloc(ctx, n * sizeof(int32_t), 4);
        p->stat_mana = (int32_t *)zalloc(ctx, n * sizeof(int32_t), 4);
        p->selected_item = (int32_t *)zalloc(ctx, n * sizeof(int32_t), 4);
        p->position_x = (float *)zalloc(ctx, n * sizeof(float), 4);
        p->position_y = (float *)zalloc(ctx, n * sizeof(float), 4);
        p->velocity_x = (float *)zalloc(ctx, n * sizeof(float), 4);
        p->velocity_y = (float *)zalloc(ctx, n * sizeof(float), 4);
        if (ctx->err_code != TR_CK_OK) return ctx->err_code;
    }
    if (g_player_lazy.valid && g_player_lazy.nslots == p->count) {
        /* Slots stay raw: read the load scalars from the bytes and decode
         * each slot's tree on first bind or splice. */
        p->lazy_pending = zalloc(ctx, (size_t)p->count, 1);
        memset(p->lazy_pending, 1, (size_t)p->count);
        p->lazy_end = g_player_lazy.end;
        p->lazy_p = g_player_lazy.payload;
        p->lazy_n = g_player_lazy.payload_n;
        p->lazy_start0 = g_player_lazy.start0;
        p->lazy_depth = g_player_lazy.depth;
        p->lazy_elem_kind = g_player_lazy.elem_kind;
        p->lazy_elem = g_player_lazy.elem;
        p->lazy_arena = g_player_lazy.arena;
        g_player_lazy.valid = 0;
        if (!p->lazy_pending) return ctx->err_code;
        g_pslot_memo.payload = NULL; /* the record is per load */
        p->lazy_proto = -1;
        s_proto_ok = 0;
        p->lazy_who_off = zalloc(ctx, (size_t)p->count * sizeof(int32_t), 4);
        if (!p->lazy_who_off) return ctx->err_code;
        p->shared = zalloc(ctx, (size_t)p->count, 1);
        if (!p->shared) return ctx->err_code;
        for (i = 0; i < p->count; i++) {
            /* The memo keys on each slot's raw range minus its whoAmI
             * payload: whoAmI is the one field that always differs per
             * slot (it is the slot index), everything else equal means
             * the decoded trees are equal but for that one i32. */
            size_t st = i > 0 ? p->lazy_end[i - 1] : p->lazy_start0;
            size_t ln = p->lazy_end[i] - st;
            size_t wo = player_whoami_off(p, i);
            p->lazy_who_off[i] = (wo != (size_t)-1 && wo + 4 <= ln)
                                     ? (int32_t)wo : -1;
        }
        for (i = 0; i < p->count; i++) {
            size_t idx = tr_tick_entity_index(i, p->count);
            size_t o = i > 0 ? p->lazy_end[i - 1] : p->lazy_start0;
            if (!players_slot_scalars_raw(ctx, p->lazy_p, p->lazy_n, o, p, idx,
                                          p->lazy_depth, p->lazy_end[i]))
                return ctx->err_code ? ctx->err_code : TR_CK_ERR_SCHEMA;
        }
        return TR_CK_OK;
    }
    g_player_lazy.valid = 0;
    for (i = 0; i < p->count; i++) {
        const tr_ck_value_t *obj = &p->objects[i];
        size_t idx = tr_tick_entity_index(i, p->count);
        uint8_t active = 0;
        if (obj->kind != TR_CK_KIND_OBJECT) continue;
        if (obj_bool(obj, "active", &active)) p->active[idx] = active;
        obj_i32(obj, "whoAmI", &p->who_am_i[idx]);
        obj_i32(obj, "width", &p->width[idx]);
        obj_i32(obj, "height", &p->height[idx]);
        obj_i32(obj, "direction", &p->direction[idx]);
        obj_i32(obj, "statLife", &p->stat_life[idx]);
        obj_i32(obj, "statLifeMax", &p->stat_life_max[idx]);
        obj_i32(obj, "statMana", &p->stat_mana[idx]);
        obj_i32(obj, "selectedItem", &p->selected_item[idx]);
        obj_vec2(obj, "position", &p->position_x[idx], &p->position_y[idx]);
        obj_vec2(obj, "velocity", &p->velocity_x[idx], &p->velocity_y[idx]);
    }
    return TR_CK_OK;
}

/* Deep-copy a decoded value tree into the same arena the decode would have
 * allocated from. Interned strings and enum CLR names are shared (they are
 * immutable); every owned array (sequence items/lengths, dict keys/vals,
 * object names/fields, nullable inner) is copied so bind/store writes into
 * one slot's tree never reach another slot's. */
static int clone_value(ck_ctx *ctx, tr_ck_value_t *dst, const tr_ck_value_t *src)
{
    *dst = *src;
    switch (src->kind) {
    case TR_CK_KIND_ARRAY:
    case TR_CK_KIND_LIST:
    case TR_CK_KIND_QUEUE:
    case TR_CK_KIND_HASHSET: {
        int32_t i;
        dst->u.seq.lengths = (int32_t *)arena_alloc(
            ctx, (size_t)src->u.seq.rank * sizeof(int32_t), 4);
        if (!dst->u.seq.lengths) return ctx->err_code;
        memcpy(dst->u.seq.lengths, src->u.seq.lengths,
               (size_t)src->u.seq.rank * sizeof(int32_t));
        if (!src->u.seq.items) return TR_CK_OK;
        dst->u.seq.items = (tr_ck_value_t *)arena_alloc(
            ctx, (size_t)src->n * sizeof(tr_ck_value_t), 8);
        if (!dst->u.seq.items) return ctx->err_code;
        for (i = 0; i < src->n; i++)
            if (clone_value(ctx, &dst->u.seq.items[i], &src->u.seq.items[i]) != TR_CK_OK)
                return ctx->err_code;
        return TR_CK_OK;
    }
    case TR_CK_KIND_DICT: {
        int32_t i;
        if (src->n <= 0 || !src->u.dict.vals) return TR_CK_OK;
        dst->u.dict.keys = (tr_ck_value_t *)arena_alloc(
            ctx, (size_t)src->n * sizeof(tr_ck_value_t), 8);
        if (!dst->u.dict.keys) return ctx->err_code;
        dst->u.dict.vals = (tr_ck_value_t *)arena_alloc(
            ctx, (size_t)src->n * sizeof(tr_ck_value_t), 8);
        if (!dst->u.dict.vals) return ctx->err_code;
        for (i = 0; i < src->n; i++) {
            if (clone_value(ctx, &dst->u.dict.keys[i], &src->u.dict.keys[i]) != TR_CK_OK)
                return ctx->err_code;
            if (clone_value(ctx, &dst->u.dict.vals[i], &src->u.dict.vals[i]) != TR_CK_OK)
                return ctx->err_code;
        }
        return TR_CK_OK;
    }
    case TR_CK_KIND_OBJECT: {
        int32_t i;
        if (src->n <= 0 || !src->u.object.fields) return TR_CK_OK;
        dst->u.object.names = (const char **)arena_alloc(
            ctx, (size_t)src->n * sizeof(const char *), 8);
        if (!dst->u.object.names) return ctx->err_code;
        memcpy(dst->u.object.names, src->u.object.names,
               (size_t)src->n * sizeof(const char *));
        dst->u.object.fields = (tr_ck_value_t *)arena_alloc(
            ctx, (size_t)src->n * sizeof(tr_ck_value_t), 8);
        if (!dst->u.object.fields) return ctx->err_code;
        for (i = 0; i < src->n; i++)
            if (clone_value(ctx, &dst->u.object.fields[i], &src->u.object.fields[i])
                != TR_CK_OK)
                return ctx->err_code;
        return TR_CK_OK;
    }
    case TR_CK_KIND_NULLABLE:
        if (!src->u.inner) return TR_CK_OK;
        dst->u.inner = (tr_ck_value_t *)arena_alloc(ctx, sizeof(tr_ck_value_t), 8);
        if (!dst->u.inner) return ctx->err_code;
        return clone_value(ctx, dst->u.inner, src->u.inner);
    default:
        return TR_CK_OK;
    }
}

/* Fast clone of the prototype's tree: the decode allocated every node of
 * that tree into one contiguous arena span, so a clone is a memcpy of the
 * span plus a walk that rebases the container pointers into the copy,
 * instead of an arena_alloc per node. Same sharing semantics as
 * clone_value: str/type_name point outside the span (interned, immutable)
 * or into the span itself (also immutable), so neither is rebased. */
static void player_rebase_value(tr_ck_value_t *v, ptrdiff_t delta)
{
    int32_t i;
    switch (v->kind) {
    case TR_CK_KIND_ARRAY:
    case TR_CK_KIND_LIST:
    case TR_CK_KIND_QUEUE:
    case TR_CK_KIND_HASHSET:
        if (v->u.seq.lengths) v->u.seq.lengths = (int32_t *)((uint8_t *)v->u.seq.lengths + delta);
        if (v->u.seq.items) {
            v->u.seq.items = (tr_ck_value_t *)((uint8_t *)v->u.seq.items + delta);
            for (i = 0; i < v->n; i++)
                player_rebase_value(&v->u.seq.items[i], delta);
        }
        break;
    case TR_CK_KIND_DICT:
        if (v->n <= 0 || !v->u.dict.vals) break;
        v->u.dict.keys = (tr_ck_value_t *)((uint8_t *)v->u.dict.keys + delta);
        v->u.dict.vals = (tr_ck_value_t *)((uint8_t *)v->u.dict.vals + delta);
        for (i = 0; i < v->n; i++) {
            player_rebase_value(&v->u.dict.keys[i], delta);
            player_rebase_value(&v->u.dict.vals[i], delta);
        }
        break;
    case TR_CK_KIND_OBJECT:
        if (v->n <= 0 || !v->u.object.fields) break;
        v->u.object.names = (const char **)((uint8_t *)v->u.object.names + delta);
        v->u.object.fields = (tr_ck_value_t *)((uint8_t *)v->u.object.fields + delta);
        for (i = 0; i < v->n; i++)
            player_rebase_value(&v->u.object.fields[i], delta);
        break;
    case TR_CK_KIND_NULLABLE:
        if (v->u.inner) {
            v->u.inner = (tr_ck_value_t *)((uint8_t *)v->u.inner + delta);
            player_rebase_value(v->u.inner, delta);
        }
        break;
    default:
        break;
    }
}

/* Clone the prototype's tree by memcpy + rebase (see player_rebase_value).
 * Returns 1 on success, 0 when the span is not usable and the caller must
 * fall back to clone_value. */
static int player_clone_fast(tr_tick_player_pool_t *p, int32_t proto, int32_t slot)
{
    size_t len = s_proto_hi - s_proto_lo;
    uint8_t *raw;
    uint8_t *dst;
    uintptr_t oreg_a, a;
    ptrdiff_t delta;
    ck_ctx c;
    if (!s_proto_ok || s_proto_hi <= s_proto_lo || s_proto_hi > p->lazy_arena->used)
        return 0;
    memset(&c, 0, sizeof(c));
    c.arena = p->lazy_arena;
    raw = (uint8_t *)arena_alloc(&c, len + 8u, 1);
    if (!raw) return 0;
    oreg_a = (uintptr_t)p->lazy_arena->base + s_proto_lo;
    /* Match the source span's alignment mod 8 so every 8-aligned pointer
     * inside the tree stays 8-aligned after the rebase. */
    a = (uintptr_t)raw + ((oreg_a - (uintptr_t)raw) & 7u);
    if (a + len > (uintptr_t)raw + len + 8u) return 0;
    memcpy((void *)a, (const void *)oreg_a, len);
    dst = (uint8_t *)a;
    delta = dst - (uint8_t *)oreg_a;
    p->objects[slot] = p->objects[proto];
    player_rebase_value(&p->objects[slot], delta);
    return 1;
}

/* Width in raw bytes of a fixed-width scalar kind's payload, 0 for the
 * variable-width kinds. The pack stores every one of these little-endian
 * at that fixed width (decode_value). */
static size_t player_scalar_width(uint8_t kind)
{
    switch (kind) {
    case TR_CK_KIND_BOOL:
    case TR_CK_KIND_I8:
    case TR_CK_KIND_U8:
        return 1;
    case TR_CK_KIND_I16:
    case TR_CK_KIND_U16:
        return 2;
    case TR_CK_KIND_I32:
    case TR_CK_KIND_U32:
    case TR_CK_KIND_F32:
        return 4;
    case TR_CK_KIND_I64:
    case TR_CK_KIND_U64:
    case TR_CK_KIND_F64:
        return 8;
    default:
        return 0;
    }
}

/* Top-level field of the slot at slot_start whose payload contains the
 * byte range [s, e) (slot-relative), provided the field is a fixed-width
 * scalar covering the range exactly. Returns the payload offset and sets
 * *out_fi (tree field index) and *out_kind, or (size_t)-1. The walk
 * mirrors player_whoami_off. */
static size_t player_span_field(const tr_tick_player_pool_t *p, size_t slot_start,
                                size_t s, size_t e, int32_t *out_fi, uint8_t *out_kind)
{
    ck_ctx c;
    bin_t sb;
    const char *clr;
    int32_t clen, nfields, i;

    memset(&c, 0, sizeof(c));
    c.arena = p->lazy_arena;
    memset(&sb, 0, sizeof(sb));
    sb.p = p->lazy_p;
    sb.n = p->lazy_n;
    sb.o = slot_start;
    sb.ctx = &c;
    if (rd_u8(&sb) != TR_CK_KIND_OBJECT) return (size_t)-1;
    if (rd_str_intern(&sb, NULL, &clr, &clen) != TR_CK_OK) return (size_t)-1;
    nfields = rd_i32(&sb);
    if (c.err_code) return (size_t)-1;
    for (i = 0; i < nfields; i++) {
        const char *fname;
        int32_t nlen;
        size_t vo, ve;
        uint8_t kind;
        if (rd_str_intern(&sb, NULL, &fname, &nlen) != TR_CK_OK) return (size_t)-1;
        if (!fname) return (size_t)-1;
        vo = sb.o;
        kind = rd_u8(&sb);
        if (c.err_code) return (size_t)-1;
        sb.o = vo; /* skip_value re-reads the kind tag */
        if (skip_value(&sb, p->lazy_depth + 1) != TR_CK_OK) return (size_t)-1;
        ve = sb.o;
        if (s >= vo + 1 && e <= ve) {
            /* The payload is the kind tag's following bytes only. */
            size_t w = player_scalar_width(kind);
            if (w == 0 || ve - vo - 1 != w) return (size_t)-1;
            *out_fi = i;
            *out_kind = kind;
            return vo;
        }
    }
    return (size_t)-1;
}

/* Overwrite a fixed-width scalar tree value from the slot's own raw
 * payload bytes (LE, decode_value's encoding). */
static void player_patch_scalar(tr_ck_value_t *v, uint8_t kind, const uint8_t *q)
{
    switch (kind) {
    case TR_CK_KIND_BOOL:
        v->b = q[0];
        break;
    case TR_CK_KIND_I8:
        v->i8v = (int8_t)q[0];
        break;
    case TR_CK_KIND_U8:
        v->u8v = q[0];
        break;
    case TR_CK_KIND_I16:
        v->u.i16 = (int16_t)((uint16_t)q[0] | ((uint16_t)q[1] << 8));
        break;
    case TR_CK_KIND_U16:
        v->u.u16 = (uint16_t)((uint16_t)q[0] | ((uint16_t)q[1] << 8));
        break;
    case TR_CK_KIND_I32:
    case TR_CK_KIND_F32:
    case TR_CK_KIND_U32:
    case TR_CK_KIND_I64:
    case TR_CK_KIND_U64:
    case TR_CK_KIND_F64: {
        uint64_t w = 0;
        size_t k, n = player_scalar_width(kind);
        for (k = 0; k < n; k++) w |= (uint64_t)q[k] << (8 * k);
        if (kind == TR_CK_KIND_I32) v->u.i32 = (int32_t)(uint32_t)w;
        else if (kind == TR_CK_KIND_U32) v->u.u32 = (uint32_t)w;
        else if (kind == TR_CK_KIND_F32) v->u.f32 = bits_f32((uint32_t)w);
        else if (kind == TR_CK_KIND_I64) v->u.i64 = (int64_t)w;
        else if (kind == TR_CK_KIND_U64) v->u.u64 = w;
        else v->u.f64 = bits_f64(w);
        break;
    }
    default:
        break;
    }
}

int tr_tick_player_pool_decode(tr_tick_checkpoint_t *ck, int32_t slot)
{
    tr_tick_player_pool_t *p = &ck->players;
    ck_ctx c;
    bin_t sb;
    if (!p->lazy_pending) return TR_CK_OK;
    if (slot < 0 || slot >= p->count) return TR_CK_ERR_SCHEMA;
    if (!p->lazy_pending[slot]) return TR_CK_OK;
    slotdiff_save(p, slot);
    {
        /* Decode memo: the prototype's already-decoded tree is cloned
         * instead of decoding this slot's raw bytes. The prototype's raw
         * range must equal this slot's but for the whoAmI i32 (always the
         * slot index) and a few fixed-width scalar spans, which are
         * patched from this slot's own bytes after the clone. Main.player
         * is largely identical inactive slots, and the clone allocates
         * strictly less than the decode it replaces, so load-arena sizing
         * is unchanged. The memcmp against current bytes keeps a stale
         * match (raw patches to the prototype after its decode) from ever
         * applying. */
        size_t st = slot > 0 ? p->lazy_end[slot - 1] : p->lazy_start0;
        size_t ln = p->lazy_end[slot] - st;
        int32_t wo = p->lazy_who_off ? p->lazy_who_off[slot] : -1;
        int32_t j = p->lazy_proto;
        size_t st2 = 0;
        if (j < 0 || j >= p->count || j == slot || p->lazy_pending[j]) j = -1;
        if (j >= 0) {
            st2 = j > 0 ? p->lazy_end[j - 1] : p->lazy_start0;
            if (p->lazy_end[j] - st2 != ln || p->lazy_who_off[j] != wo) j = -1;
        }
        if (j >= 0) {
            const uint8_t *a = p->lazy_p + st, *b = p->lazy_p + st2;
            /* Diff spans against the prototype, whoAmI excluded (equal
             * length implies the same layout, so the offsets coincide).
             * Equal 4 KiB chunks are skipped with memcmp (SIMD): the
             * shared-alias case proves whole ~1 MB slots equal and the
             * byte-at-a-time walk over all 256 slots was most of the
             * sim-load cost. Chunks overlapping the whoAmI window byte-
             * walk with the exclusion, so the span bookkeeping (max 64
             * diffs, max 8 spans) sees the same order as before. */
            enum { SPAN_CHUNK = 4096 };
            size_t sp_s[8], sp_e[8], sp_vo[8];
            uint8_t sp_kind[8];
            int32_t sp_fi[8];
            int nsp = 0, spans_ok = 1;
            size_t k, nd = 0;
            k = 0;
            while (k < ln && spans_ok) {
                size_t e = k + SPAN_CHUNK <= ln ? k + SPAN_CHUNK : ln;
                if (wo >= 0 && (size_t)wo < e && k < (size_t)wo + 4) {
                    for (; k < e && spans_ok; k++) {
                        if (wo >= 0 && k >= (size_t)wo && k < (size_t)wo + 4) continue;
                        if (a[k] == b[k]) continue;
                        if (++nd > 64) { spans_ok = 0; break; }
                        if (nsp && sp_e[nsp - 1] == k)
                            sp_e[nsp - 1] = k + 1;
                        else if (nsp < 8) {
                            sp_s[nsp] = k;
                            sp_e[nsp] = k + 1;
                            nsp++;
                        } else {
                            spans_ok = 0;
                        }
                    }
                    continue;
                }
                if (memcmp(a + k, b + k, e - k) == 0) {
                    k = e;
                    continue;
                }
                for (; k < e && spans_ok; k++) {
                    if (a[k] == b[k]) continue;
                    if (++nd > 64) { spans_ok = 0; break; }
                    if (nsp && sp_e[nsp - 1] == k)
                        sp_e[nsp - 1] = k + 1;
                    else if (nsp < 8) {
                        sp_s[nsp] = k;
                        sp_e[nsp] = k + 1;
                        nsp++;
                    } else {
                        spans_ok = 0;
                    }
                }
            }
            if (spans_ok) {
                int s;
                for (s = 0; s < nsp && spans_ok; s++) {
                    size_t vo = player_span_field(p, st, st + sp_s[s], st + sp_e[s],
                                                  &sp_fi[s], &sp_kind[s]);
                    if (vo == (size_t)-1) {
                        spans_ok = 0;
                        break;
                    }
                    sp_vo[s] = vo;
                    if (sp_kind[s] == TR_CK_KIND_BOOL) {
                        uint8_t x = a[sp_s[s]];
                        if (x > 1) spans_ok = 0;
                    }
                }
            }
            if (spans_ok && getenv("TICK_SHARED_TRACE"))
                fprintf(stderr, "SHARED_TRACE slot=%d proto=%d nsp=%d\n", slot, j,
                        nsp);
            if (spans_ok && nsp == 0) {
                /* Shared-tree decode: the raw diff is exactly the whoAmI
                 * i32, so the prototype's tree IS this slot's tree but for
                 * that one field, which the bind fixes up from the slot's
                 * own raw bytes. No per-slot clone at all; the alias is
                 * broken by tr_tick_player_pool_materialize on the first
                 * write (store-back, tree edit, memo refusal). */
                p->objects[slot] = p->objects[j];
                p->shared[slot] = 1;
                p->lazy_pending[slot] = 0;
                return TR_CK_OK;
            }
            if (spans_ok) {
                memset(&c, 0, sizeof(c));
                c.arena = p->lazy_arena;
                if (!player_clone_fast(p, j, slot)
                    && clone_value(&c, &p->objects[slot], &p->objects[j]) != TR_CK_OK)
                    return c.err_code ? c.err_code : TR_CK_ERR_ARENA;
                {
                    tr_ck_value_t *obj = &p->objects[slot];
                    int s, done = 1;
                    if (wo >= 0) {
                        /* Fix up whoAmI from this slot's own 4 raw bytes
                         * (LE i32). */
                        const uint8_t *q = p->lazy_p + st + (size_t)wo;
                        int32_t v = (int32_t)((uint32_t)q[0] | ((uint32_t)q[1] << 8)
                                              | ((uint32_t)q[2] << 16)
                                              | ((uint32_t)q[3] << 24));
                        int32_t f, own = -1;
                        for (f = 0; f < obj->n; f++) {
                            if (obj->u.object.names[f]
                                && strcmp(obj->u.object.names[f], "whoAmI") == 0) {
                                own = f;
                                break;
                            }
                        }
                        if (own < 0
                            || obj->u.object.fields[own].kind != TR_CK_KIND_I32)
                            done = 0; /* cannot happen: the walk found it */
                        else
                            obj->u.object.fields[own].u.i32 = v;
                    }
                    if (done) {
                        for (s = 0; s < nsp; s++)
                            player_patch_scalar(&obj->u.object.fields[sp_fi[s]],
                                                sp_kind[s], p->lazy_p + sp_vo[s]);
                        p->lazy_pending[slot] = 0;
                        return TR_CK_OK;
                    }
                }
            }
        }
    }
    memset(&c, 0, sizeof(c));
    c.arena = p->lazy_arena;
    memset(&sb, 0, sizeof(sb));
    sb.p = p->lazy_p;
    sb.n = p->lazy_n;
    sb.o = slot > 0 ? p->lazy_end[slot - 1] : p->lazy_start0;
    sb.ctx = &c;
    {
        size_t lo = p->lazy_arena->used;
        if (getenv("TICK_SHARED_TRACE"))
            fprintf(stderr, "SHARED_TRACE slot=%d proto=%d nsp=-1\n", slot, -1);
        if (decode_value(&sb, &p->objects[slot], p->lazy_depth, p->lazy_elem_kind,
                         p->lazy_elem) != TR_CK_OK)
            return c.err_code ? c.err_code : TR_CK_ERR_SCHEMA;
        if (sb.o != p->lazy_end[slot]) return TR_CK_ERR_SCHEMA;
        p->lazy_pending[slot] = 0;
        p->lazy_proto = slot;
        /* The tree just decoded occupies one contiguous arena span; the
         * fast clone memcpy's it (player_clone_fast). */
        s_proto_lo = lo;
        s_proto_hi = p->lazy_arena->used;
        s_proto_ok = 1;
        return TR_CK_OK;
    }
}

int32_t tr_tick_player_pool_who_raw(const tr_tick_checkpoint_t *ck, int32_t slot)
{
    const tr_tick_player_pool_t *p;
    size_t st;
    const uint8_t *q;
    int32_t wo;
    if (!ck || slot < 0 || slot >= ck->players.count || !ck->players.lazy_p)
        return -1;
    p = &ck->players;
    wo = p->lazy_who_off ? p->lazy_who_off[slot] : -1;
    if (wo < 0) return -1;
    st = slot > 0 ? p->lazy_end[slot - 1] : p->lazy_start0;
    q = p->lazy_p + st + (size_t)wo;
    return (int32_t)((uint32_t)q[0] | ((uint32_t)q[1] << 8)
                     | ((uint32_t)q[2] << 16) | ((uint32_t)q[3] << 24));
}

int tr_tick_player_pool_materialize(tr_tick_checkpoint_t *ck, int32_t slot)
{
    tr_tick_player_pool_t *p;
    ck_ctx c;
    tr_ck_value_t own_tree;
    tr_ck_value_t *tree;
    int32_t wo, own, f;
    if (!ck || slot < 0 || slot >= ck->players.count || !ck->players.shared)
        return TR_CK_OK;
    p = &ck->players;
    if (!p->shared[slot]) return TR_CK_OK;
    if (p->lazy_pending[slot] || p->lazy_proto < 0 || p->lazy_pending[p->lazy_proto])
        return TR_CK_ERR_SCHEMA;
    memset(&c, 0, sizeof(c));
    c.arena = p->lazy_arena;
    if (!player_clone_fast(p, p->lazy_proto, slot)) {
        /* Rare path (unusable span): deep-copy the prototype's tree. */
        memset(&own_tree, 0, sizeof(own_tree));
        if (clone_value(&c, &own_tree, &p->objects[p->lazy_proto]) != TR_CK_OK)
            return c.err_code ? c.err_code : TR_CK_ERR_ARENA;
        p->objects[slot] = own_tree;
    }
    tree = &p->objects[slot];
    wo = p->lazy_who_off ? p->lazy_who_off[slot] : -1;
    own = -1;
    if (wo >= 0) {
        for (f = 0; f < tree->n; f++) {
            if (tree->u.object.names[f]
                && strcmp(tree->u.object.names[f], "whoAmI") == 0) {
                own = f;
                break;
            }
        }
        if (own < 0 || tree->u.object.fields[own].kind != TR_CK_KIND_I32)
            return TR_CK_ERR_SCHEMA;
        tree->u.object.fields[own].u.i32 = tr_tick_player_pool_who_raw(ck, slot);
    }
    p->shared[slot] = 0;
    return TR_CK_OK;
}

/* Patch a top-level BOOL field of a still-pending slot in place: the kind
 * tag plus one value byte is the same length, and the payload is the
 * retained pack itself, so the patch is live for the next splice. `probe`
 * (either name may be NULL) reports through *probe_is_null whether that
 * field is already serialized as TR_CK_KIND_NULL. Returns 1 when the slot
 * was patched raw, 0 when the slot already has a tree (the caller patches
 * the tree instead), negative on a malformed range. */
int tr_tick_player_pool_patch_bool(tr_tick_checkpoint_t *ck, int32_t slot,
                                   const char *name, uint8_t val,
                                   const char *probe, int *probe_is_null)
{
    tr_tick_player_pool_t *p = &ck->players;
    ck_ctx c;
    bin_t sb;
    size_t slot_start;
    int32_t nfields, i;
    /* Both targets resolved: stop walking. The rest of the pack is
     * skip_value work only, and the tail length check below is the only
     * thing it feeds - a pin edit does not need it. */
    int need_name = name != NULL;
    int need_probe = probe != NULL && probe_is_null != NULL;

    if (probe_is_null) *probe_is_null = 0;
    if (!p->lazy_pending) return 0;
    if (slot < 0 || slot >= p->count) return TR_CK_ERR_SCHEMA;
    if (!p->lazy_pending[slot]) return 0;
    slot_start = slot > 0 ? p->lazy_end[slot - 1] : p->lazy_start0;
    memset(&c, 0, sizeof(c));
    c.arena = p->lazy_arena;
    memset(&sb, 0, sizeof(sb));
    sb.p = p->lazy_p;
    sb.n = p->lazy_n;
    sb.o = slot_start;
    sb.ctx = &c;
    if (rd_u8(&sb) != TR_CK_KIND_OBJECT) return TR_CK_ERR_SCHEMA;
    {
        const char *clr;
        int32_t clen;
        if (rd_str_intern(&sb, NULL, &clr, &clen) != TR_CK_OK) return TR_CK_ERR_SCHEMA;
    }
    nfields = rd_i32(&sb);
    if (c.err_code) return c.err_code;
    for (i = 0; i < nfields; i++) {
        const char *fname;
        int32_t nlen;
        size_t val_off;
        uint8_t kind;
        if (rd_str_intern(&sb, NULL, &fname, &nlen) != TR_CK_OK) return TR_CK_ERR_SCHEMA;
        if (!fname) return TR_CK_ERR_SCHEMA;
        val_off = sb.o;
        kind = rd_u8(&sb);
        if (c.err_code) return c.err_code;
        if (probe && strcmp(fname, probe) == 0) {
            if (kind == TR_CK_KIND_NULL) {
                if (probe_is_null) *probe_is_null = 1;
            } else {
                sb.o = val_off; /* rewind: skip_value reads its own tag */
                if (skip_value(&sb, p->lazy_depth + 1) != TR_CK_OK) return TR_CK_ERR_SCHEMA;
            }
            need_probe = 0;
            if (!need_name && !need_probe) return 1;
            continue;
        }
        if (name && strcmp(fname, name) == 0 && kind == TR_CK_KIND_BOOL) {
            uint8_t x = rd_u8(&sb);
            if (c.err_code) return c.err_code;
            if (x > 1) return TR_CK_ERR_SCHEMA;
            if (x != val) {
                int32_t f;
                size_t voff = val_off + 1; /* val_off is the kind tag; the
                                            * BOOL value byte follows it */
                /* lazy_p is the retained pack (or a copy of it): the bytes
                 * are mutable state, the const only marks the read path. */
                ((uint8_t *)p->lazy_p)[voff] = val; /* see const note above */
                {
                    /* The payload lives in the arena copy of the section,
                     * but retain_init adopts the decompressed read buffer
                     * instead: patch that one too, or the edit is lost
                     * when the adopt happens after the pin. */
                    const tr_ck_section_t *sec = &ck->bin_section[3];
                    size_t pay = (size_t)(p->lazy_p - sec->bytes);
                    if (g_col_adopt && g_col_adopt_n == sec->size && pay < sec->size)
                        g_col_adopt[pay + voff] = val;
                }
                /* Mirror into the retained pack when the lazy payload is a
                 * different buffer (non-adopt fallback copy). */
                for (f = 0; f < ck->col_nfields; f++) {
                    size_t pack_off;
                    if (ck->col_pool[f] != PACK_POOL_PLAYER) continue;
                    if (slot >= ck->col_nslots[f]) continue;
                    pack_off = ck->col_slot_off[f][slot] + (voff - slot_start);
                    if (ck->pack_retain && p->lazy_p + voff != ck->pack_retain + pack_off)
                        ck->pack_retain[pack_off] = val;
                    break;
                }
            }
            need_name = 0;
            if (!need_name && !need_probe) return 1;
            continue;
        }
        sb.o = val_off;
        if (skip_value(&sb, p->lazy_depth + 1) != TR_CK_OK) return TR_CK_ERR_SCHEMA;
    }
    if (sb.o != p->lazy_end[slot]) return TR_CK_ERR_SCHEMA;
    return 1;
}

static int extract_projectiles(ck_ctx *ctx, tr_tick_checkpoint_t *ck)
{
    tr_tick_projectile_pool_t *p = &ck->projectiles;
    int32_t i;
    if (extract_entity_array(ctx, &ck->bin_section[3], "Main.projectile", &p->objects, &p->count) != TR_CK_OK)
        return ctx->err_code;
    if (p->count <= 0) return TR_CK_OK;
    {
        size_t n = (size_t)p->count;
        p->active = (uint8_t *)zalloc(ctx, n, 1);
        p->type = (int32_t *)zalloc(ctx, n * sizeof(int32_t), 4);
        p->ai_style = (int32_t *)zalloc(ctx, n * sizeof(int32_t), 4);
        p->who_am_i = (int32_t *)zalloc(ctx, n * sizeof(int32_t), 4);
        p->owner = (int32_t *)zalloc(ctx, n * sizeof(int32_t), 4);
        p->identity = (int32_t *)zalloc(ctx, n * sizeof(int32_t), 4);
        p->width = (int32_t *)zalloc(ctx, n * sizeof(int32_t), 4);
        p->height = (int32_t *)zalloc(ctx, n * sizeof(int32_t), 4);
        p->position_x = (float *)zalloc(ctx, n * sizeof(float), 4);
        p->position_y = (float *)zalloc(ctx, n * sizeof(float), 4);
        p->velocity_x = (float *)zalloc(ctx, n * sizeof(float), 4);
        p->velocity_y = (float *)zalloc(ctx, n * sizeof(float), 4);
        p->flags = (uint64_t *)zalloc(ctx, n * sizeof(uint64_t), 8);
        if (ctx->err_code != TR_CK_OK) return ctx->err_code;
    }
    for (i = 0; i < p->count; i++) {
        const tr_ck_value_t *obj = &p->objects[i];
        size_t idx = tr_tick_entity_index(i, p->count);
        uint8_t active = 0;
        if (obj->kind != TR_CK_KIND_OBJECT) continue;
        if (obj_bool(obj, "active", &active)) p->active[idx] = active;
        obj_i32(obj, "type", &p->type[idx]);
        obj_i32(obj, "aiStyle", &p->ai_style[idx]);
        obj_i32(obj, "whoAmI", &p->who_am_i[idx]);
        obj_i32(obj, "owner", &p->owner[idx]);
        obj_i32(obj, "identity", &p->identity[idx]);
        obj_i32(obj, "width", &p->width[idx]);
        obj_i32(obj, "height", &p->height[idx]);
        obj_vec2(obj, "position", &p->position_x[idx], &p->position_y[idx]);
        obj_vec2(obj, "velocity", &p->velocity_x[idx], &p->velocity_y[idx]);
        if (p->active[idx]) p->flags[idx] |= TR_ENTITY_ACTIVE;
    }
    return TR_CK_OK;
}

static int extract_items(ck_ctx *ctx, tr_tick_checkpoint_t *ck)
{
    tr_tick_item_pool_t *p = &ck->items;
    int32_t i;
    if (extract_entity_array(ctx, &ck->bin_section[3], "Main.item", &p->objects, &p->count) != TR_CK_OK)
        return ctx->err_code;
    if (p->count <= 0) return TR_CK_OK;
    {
        size_t n = (size_t)p->count;
        p->active = (uint8_t *)zalloc(ctx, n, 1);
        p->type = (int32_t *)zalloc(ctx, n * sizeof(int32_t), 4);
        p->net_id = (int32_t *)zalloc(ctx, n * sizeof(int32_t), 4);
        p->stack = (int32_t *)zalloc(ctx, n * sizeof(int32_t), 4);
        p->prefix = (int32_t *)zalloc(ctx, n * sizeof(int32_t), 4);
        p->who_am_i = (int32_t *)zalloc(ctx, n * sizeof(int32_t), 4);
        p->width = (int32_t *)zalloc(ctx, n * sizeof(int32_t), 4);
        p->height = (int32_t *)zalloc(ctx, n * sizeof(int32_t), 4);
        p->position_x = (float *)zalloc(ctx, n * sizeof(float), 4);
        p->position_y = (float *)zalloc(ctx, n * sizeof(float), 4);
        p->velocity_x = (float *)zalloc(ctx, n * sizeof(float), 4);
        p->velocity_y = (float *)zalloc(ctx, n * sizeof(float), 4);
        p->flags = (uint64_t *)zalloc(ctx, n * sizeof(uint64_t), 8);
        if (ctx->err_code != TR_CK_OK) return ctx->err_code;
    }
    for (i = 0; i < p->count; i++) {
        const tr_ck_value_t *obj = &p->objects[i];
        size_t idx = tr_tick_entity_index(i, p->count);
        uint8_t active = 0;
        if (obj->kind != TR_CK_KIND_OBJECT) continue;
        if (obj_bool(obj, "active", &active)) p->active[idx] = active;
        obj_i32(obj, "type", &p->type[idx]);
        obj_i32(obj, "netID", &p->net_id[idx]);
        obj_i32(obj, "stack", &p->stack[idx]);
        obj_i32(obj, "prefix", &p->prefix[idx]);
        obj_i32(obj, "whoAmI", &p->who_am_i[idx]);
        obj_i32(obj, "width", &p->width[idx]);
        obj_i32(obj, "height", &p->height[idx]);
        obj_vec2(obj, "position", &p->position_x[idx], &p->position_y[idx]);
        obj_vec2(obj, "velocity", &p->velocity_x[idx], &p->velocity_y[idx]);
        if (p->active[idx]) p->flags[idx] |= TR_ENTITY_ACTIVE;
    }
    return TR_CK_OK;
}

static void js_skip(json_in *in)
{
    while (in->o < in->n) {
        uint8_t c = in->p[in->o];
        if (c != ' ' && c != '\t' && c != '\n' && c != '\r') break;
        in->o++;
    }
}

static int js_peek(json_in *in)
{
    js_skip(in);
    if (in->o >= in->n) return -1;
    return (int)in->p[in->o];
}

static int js_get(json_in *in)
{
    if (in->o >= in->n) {
        fail(in->ctx, TR_CK_ERR_JSON, "json truncated");
        return -1;
    }
    return (int)in->p[in->o++];
}

static int js_expect(json_in *in, int c)
{
    int g = js_peek(in);
    if (g != c)
        return fail(in->ctx, TR_CK_ERR_JSON, "json expected '%c' got %d at %zu", c, g, in->o);
    in->o++;
    return TR_CK_OK;
}

static int hexv(int c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    return -1;
}

static int parse_i64_raw(const uint8_t *s, size_t n, int64_t *out)
{
    size_t i = 0;
    int neg = 0;
    uint64_t v = 0;
    if (n == 0) return -1;
    if (s[0] == '-') {
        neg = 1;
        i = 1;
        if (i >= n) return -1;
    }
    for (; i < n; i++) {
        int d;
        if (s[i] < '0' || s[i] > '9') return -1;
        d = s[i] - '0';
        if (v > (uint64_t)INT64_MAX / 10u) return -1;
        v = v * 10u + (uint64_t)d;
    }
    if (neg) {
        if (v > (uint64_t)INT64_MAX + 1u) return -1;
        *out = v == (uint64_t)INT64_MAX + 1u ? INT64_MIN : -(int64_t)v;
    } else {
        if (v > (uint64_t)INT64_MAX) return -1;
        *out = (int64_t)v;
    }
    return 0;
}

static int js_value(json_in *in, tr_ck_json_t *v);

static int js_string(json_in *in, const char **out, int32_t *out_len)
{
    size_t cap = 64;
    size_t n = 0;
    char *buf;
    if (js_expect(in, '"') != TR_CK_OK) return in->ctx->err_code;
    buf = (char *)arena_alloc(in->ctx, cap, 1);
    if (!buf) return in->ctx->err_code;
    for (;;) {
        int c = js_get(in);
        if (in->ctx->err_code != TR_CK_OK) return in->ctx->err_code;
        if (c == '"') break;
        if (c == '\\') {
            int e = js_get(in);
            if (in->ctx->err_code != TR_CK_OK) return in->ctx->err_code;
            switch (e) {
            case '"': case '\\': case '/': c = e; break;
            case 'b': c = '\b'; break;
            case 'f': c = '\f'; break;
            case 'n': c = '\n'; break;
            case 'r': c = '\r'; break;
            case 't': c = '\t'; break;
            case 'u': {
                int i;
                unsigned cp = 0;
                for (i = 0; i < 4; i++) {
                    int h = hexv(js_get(in));
                    if (h < 0) return fail(in->ctx, TR_CK_ERR_JSON, "bad unicode escape");
                    cp = (cp << 4) | (unsigned)h;
                }
                if (cp < 0x80u) c = (int)cp;
                else if (cp < 0x800u) {
                    if (n + 2 >= cap) {
                        char *nb;
                        cap *= 2;
                        nb = (char *)arena_alloc(in->ctx, cap, 1);
                        if (!nb) return in->ctx->err_code;
                        memcpy(nb, buf, n);
                        buf = nb;
                    }
                    buf[n++] = (char)(0xc0u | (cp >> 6));
                    buf[n++] = (char)(0x80u | (cp & 0x3fu));
                    continue;
                } else {
                    if (n + 3 >= cap) {
                        char *nb;
                        cap *= 2;
                        nb = (char *)arena_alloc(in->ctx, cap, 1);
                        if (!nb) return in->ctx->err_code;
                        memcpy(nb, buf, n);
                        buf = nb;
                    }
                    buf[n++] = (char)(0xe0u | (cp >> 12));
                    buf[n++] = (char)(0x80u | ((cp >> 6) & 0x3fu));
                    buf[n++] = (char)(0x80u | (cp & 0x3fu));
                    continue;
                }
                break;
            }
            default:
                return fail(in->ctx, TR_CK_ERR_JSON, "bad escape");
            }
        }
        if (n + 1 >= cap) {
            char *nb;
            cap *= 2;
            nb = (char *)arena_alloc(in->ctx, cap, 1);
            if (!nb) return in->ctx->err_code;
            memcpy(nb, buf, n);
            buf = nb;
        }
        buf[n++] = (char)c;
    }
    buf[n] = 0;
    *out = buf;
    *out_len = (int32_t)n;
    return TR_CK_OK;
}

static int js_value(json_in *in, tr_ck_json_t *v)
{
    int c;
    if (in->depth > TR_TICK_MAX_DEPTH)
        return fail(in->ctx, TR_CK_ERR_JSON, "json nesting too deep");
    memset(v, 0, sizeof(*v));
    in->depth++;
    c = js_peek(in);
    if (c == '"') {
        v->kind = TR_CK_JSON_STRING;
        if (js_string(in, &v->str, &v->str_len) != TR_CK_OK) return in->ctx->err_code;
        in->depth--;
        return TR_CK_OK;
    }
    if (c == '{') {
        size_t cap = 8;
        in->o++;
        v->kind = TR_CK_JSON_OBJECT;
        v->keys = (const char **)arena_alloc(in->ctx, cap * sizeof(char *), 8);
        v->items = (tr_ck_json_t *)arena_alloc(in->ctx, cap * sizeof(tr_ck_json_t), 8);
        if (!v->keys || !v->items) return in->ctx->err_code;
        if (js_peek(in) == '}') {
            in->o++;
            in->depth--;
            return TR_CK_OK;
        }
        for (;;) {
            int32_t nlen = 0;
            int32_t i;
            if ((size_t)v->count >= cap) {
                const char **nk;
                tr_ck_json_t *ni;
                cap *= 2;
                nk = (const char **)arena_alloc(in->ctx, cap * sizeof(char *), 8);
                ni = (tr_ck_json_t *)arena_alloc(in->ctx, cap * sizeof(tr_ck_json_t), 8);
                if (!nk || !ni) return in->ctx->err_code;
                memcpy(nk, v->keys, (size_t)v->count * sizeof(char *));
                memcpy(ni, v->items, (size_t)v->count * sizeof(tr_ck_json_t));
                v->keys = nk;
                v->items = ni;
            }
            if (js_string(in, &v->keys[v->count], &nlen) != TR_CK_OK) return in->ctx->err_code;
            for (i = 0; i < v->count; i++) {
                if (strcmp(v->keys[i], v->keys[v->count]) == 0)
                    return fail(in->ctx, TR_CK_ERR_JSON, "duplicate json key");
            }
            if (js_expect(in, ':') != TR_CK_OK) return in->ctx->err_code;
            if (js_value(in, &v->items[v->count]) != TR_CK_OK) return in->ctx->err_code;
            v->count++;
            c = js_peek(in);
            if (c == ',') {
                in->o++;
                continue;
            }
            if (c == '}') {
                in->o++;
                break;
            }
            return fail(in->ctx, TR_CK_ERR_JSON, "bad object");
        }
        in->depth--;
        return TR_CK_OK;
    }
    if (c == '[') {
        size_t cap = 8;
        in->o++;
        v->kind = TR_CK_JSON_ARRAY;
        v->items = (tr_ck_json_t *)arena_alloc(in->ctx, cap * sizeof(tr_ck_json_t), 8);
        if (!v->items) return in->ctx->err_code;
        if (js_peek(in) == ']') {
            in->o++;
            in->depth--;
            return TR_CK_OK;
        }
        for (;;) {
            if ((size_t)v->count >= cap) {
                tr_ck_json_t *ni;
                cap *= 2;
                ni = (tr_ck_json_t *)arena_alloc(in->ctx, cap * sizeof(tr_ck_json_t), 8);
                if (!ni) return in->ctx->err_code;
                memcpy(ni, v->items, (size_t)v->count * sizeof(tr_ck_json_t));
                v->items = ni;
            }
            if (js_value(in, &v->items[v->count]) != TR_CK_OK) return in->ctx->err_code;
            v->count++;
            c = js_peek(in);
            if (c == ',') {
                in->o++;
                continue;
            }
            if (c == ']') {
                in->o++;
                break;
            }
            return fail(in->ctx, TR_CK_ERR_JSON, "bad array");
        }
        in->depth--;
        return TR_CK_OK;
    }
    if (c == 't') {
        if (in->o + 4 > in->n || memcmp(in->p + in->o, "true", 4) != 0)
            return fail(in->ctx, TR_CK_ERR_JSON, "bad true");
        in->o += 4;
        v->kind = TR_CK_JSON_BOOL;
        v->bool_v = 1;
        in->depth--;
        return TR_CK_OK;
    }
    if (c == 'f') {
        if (in->o + 5 > in->n || memcmp(in->p + in->o, "false", 5) != 0)
            return fail(in->ctx, TR_CK_ERR_JSON, "bad false");
        in->o += 5;
        v->kind = TR_CK_JSON_BOOL;
        v->bool_v = 0;
        in->depth--;
        return TR_CK_OK;
    }
    if (c == 'n') {
        if (in->o + 4 > in->n || memcmp(in->p + in->o, "null", 4) != 0)
            return fail(in->ctx, TR_CK_ERR_JSON, "bad null");
        in->o += 4;
        v->kind = TR_CK_JSON_NULL;
        in->depth--;
        return TR_CK_OK;
    }
    if (c == '-' || (c >= '0' && c <= '9')) {
        size_t start = in->o;
        int is_float = 0;
        if (c == '-') in->o++;
        if (in->o >= in->n || in->p[in->o] < '0' || in->p[in->o] > '9')
            return fail(in->ctx, TR_CK_ERR_JSON, "bad number");
        if (in->p[in->o] == '0') in->o++;
        else while (in->o < in->n && in->p[in->o] >= '0' && in->p[in->o] <= '9') in->o++;
        if (in->o < in->n && in->p[in->o] == '.') {
            is_float = 1;
            in->o++;
            if (in->o >= in->n || in->p[in->o] < '0' || in->p[in->o] > '9')
                return fail(in->ctx, TR_CK_ERR_JSON, "bad fraction");
            while (in->o < in->n && in->p[in->o] >= '0' && in->p[in->o] <= '9') in->o++;
        }
        if (in->o < in->n && (in->p[in->o] == 'e' || in->p[in->o] == 'E')) {
            is_float = 1;
            in->o++;
            if (in->o < in->n && (in->p[in->o] == '+' || in->p[in->o] == '-')) in->o++;
            if (in->o >= in->n || in->p[in->o] < '0' || in->p[in->o] > '9')
                return fail(in->ctx, TR_CK_ERR_JSON, "bad exponent");
            while (in->o < in->n && in->p[in->o] >= '0' && in->p[in->o] <= '9') in->o++;
        }
        if (!is_float) {
            if (parse_i64_raw(in->p + start, in->o - start, &v->i64) != 0)
                return fail(in->ctx, TR_CK_ERR_JSON, "integer out of range");
            v->kind = TR_CK_JSON_I64;
        } else {
            char tmp[128];
            size_t ln = in->o - start;
            char *end = NULL;
            if (ln >= sizeof(tmp))
                return fail(in->ctx, TR_CK_ERR_JSON, "number too long");
            memcpy(tmp, in->p + start, ln);
            tmp[ln] = 0;
            v->f64 = strtod(tmp, &end);
            if (!end || end != tmp + ln)
                return fail(in->ctx, TR_CK_ERR_JSON, "bad float");
            v->kind = TR_CK_JSON_F64;
        }
        in->depth--;
        return TR_CK_OK;
    }
    return fail(in->ctx, TR_CK_ERR_JSON, "unexpected json at %zu", in->o);
}

static const tr_ck_json_t *json_get(const tr_ck_json_t *o, const char *key)
{
    int32_t i;
    if (!o || o->kind != TR_CK_JSON_OBJECT) return NULL;
    for (i = 0; i < o->count; i++) {
        if (strcmp(o->keys[i], key) == 0) return &o->items[i];
    }
    return NULL;
}

static int json_require_keys(ck_ctx *ctx, const tr_ck_json_t *o,
                             const char *const *keys, int nkeys, const char *where)
{
    int i;
    int32_t k;
    if (!o || o->kind != TR_CK_JSON_OBJECT)
        return fail(ctx, TR_CK_ERR_JSON, "%s is not an object", where);
    for (k = 0; k < o->count; k++) {
        int found = 0;
        for (i = 0; i < nkeys; i++) {
            if (strcmp(o->keys[k], keys[i]) == 0) {
                found = 1;
                break;
            }
        }
        if (!found)
            return fail(ctx, TR_CK_ERR_UNKNOWN, "unknown field '%s' in %s", o->keys[k], where);
    }
    for (i = 0; i < nkeys; i++) {
        if (!json_get(o, keys[i]))
            return fail(ctx, TR_CK_ERR_SCHEMA, "missing field '%s' in %s", keys[i], where);
    }
    return TR_CK_OK;
}

static int json_i32(ck_ctx *ctx, const tr_ck_json_t *v, const char *name, int32_t *out)
{
    if (!v || v->kind != TR_CK_JSON_I64)
        return fail(ctx, TR_CK_ERR_SCHEMA, "%s must be an integer", name);
    if (v->i64 < INT32_MIN || v->i64 > INT32_MAX)
        return fail(ctx, TR_CK_ERR_SCHEMA, "%s out of i32 range", name);
    *out = (int32_t)v->i64;
    return TR_CK_OK;
}

static int json_str(ck_ctx *ctx, const tr_ck_json_t *v, const char *name, const char **out)
{
    if (!v || v->kind != TR_CK_JSON_STRING)
        return fail(ctx, TR_CK_ERR_SCHEMA, "%s must be a string", name);
    *out = v->str;
    return TR_CK_OK;
}

static int json_hex(ck_ctx *ctx, const tr_ck_json_t *v, const char *name, uint8_t out[32], char hex[65])
{
    const char *s;
    if (json_str(ctx, v, name, &s) != TR_CK_OK) return ctx->err_code;
    if (tr_ck_parse_hex32(s, strlen(s), out) != 0)
        return fail(ctx, TR_CK_ERR_SCHEMA, "%s is not lowercase sha256 hex", name);
    memcpy(hex, s, 64);
    hex[64] = 0;
    return TR_CK_OK;
}

static int validate_identity_json(ck_ctx *ctx, const tr_ck_json_t *id)
{
    int32_t fmt = 0;
    const char *schema_sha;
    const tr_ck_json_t *ded;
    if (json_require_keys(ctx, id, k_identity_keys,
                          (int)(sizeof(k_identity_keys) / sizeof(k_identity_keys[0])),
                          "identity") != TR_CK_OK)
        return ctx->err_code;
    if (json_i32(ctx, json_get(id, "format_version"), "identity.format_version", &fmt) != TR_CK_OK)
        return ctx->err_code;
    if (fmt != TR_TICK_FORMAT_VERSION)
        return fail(ctx, TR_CK_ERR_SCHEMA, "identity format_version %d", (int)fmt);
    if (json_str(ctx, json_get(id, "schema_sha256"), "identity.schema_sha256", &schema_sha) != TR_CK_OK)
        return ctx->err_code;
    if (strcmp(schema_sha, tr_tick_schema_sha256_hex()) != 0)
        return fail(ctx, TR_CK_ERR_HASH, "identity schema_sha256 mismatch");
    /* A scenario checkpoint is captured with Main.dedServ true; a full-mode
     * tape's tick-N checkpoint (checkpoint_every, strip 0083 client frame)
     * with it false. Either one is a valid tape input: the tape's
     * player_update picks the mode, not the identity. */
    ded = json_get(id, "dedicated_server");
    if (!ded || ded->kind != TR_CK_JSON_BOOL)
        return fail(ctx, TR_CK_ERR_SCHEMA, "identity.dedicated_server must be a bool");
    return TR_CK_OK;
}

static int parse_chunks(ck_ctx *ctx, const tr_ck_json_t *arr, tr_tick_checkpoint_t *ck)
{
    int32_t expect;
    int32_t cx, cy, idx = 0;
    if (!arr || arr->kind != TR_CK_JSON_ARRAY)
        return fail(ctx, TR_CK_ERR_SCHEMA, "tiles.chunks must be an array");
    expect = ck->chunk_count_x * ck->chunk_count_y;
    if (arr->count != expect)
        return fail(ctx, TR_CK_ERR_CHUNK, "chunk count %d want %d", (int)arr->count, (int)expect);
    ck->chunk_count = arr->count;
    ck->chunks = (tr_ck_chunk_t *)arena_alloc(ctx, (size_t)arr->count * sizeof(tr_ck_chunk_t), 8);
    if (!ck->chunks) return ctx->err_code;
    memset(ck->chunks, 0, (size_t)arr->count * sizeof(tr_ck_chunk_t));
    for (cx = 0; cx < ck->chunk_count_x; cx++) {
        for (cy = 0; cy < ck->chunk_count_y; cy++) {
            const tr_ck_json_t *o = &arr->items[idx];
            tr_ck_chunk_t *ch = &ck->chunks[idx];
            int32_t ox = cx * TR_CK_CHUNK_SIZE;
            int32_t oy = cy * TR_CK_CHUNK_SIZE;
            int32_t cw = tr_ck_chunk_extent(ox, ck->width);
            int32_t chh = tr_ck_chunk_extent(oy, ck->height);
            if (json_require_keys(ctx, o, k_chunk_keys, 5, "chunk") != TR_CK_OK)
                return ctx->err_code;
            if (json_i32(ctx, json_get(o, "x"), "chunk.x", &ch->x) != TR_CK_OK) return ctx->err_code;
            if (json_i32(ctx, json_get(o, "y"), "chunk.y", &ch->y) != TR_CK_OK) return ctx->err_code;
            if (json_i32(ctx, json_get(o, "width"), "chunk.width", &ch->width) != TR_CK_OK)
                return ctx->err_code;
            if (json_i32(ctx, json_get(o, "height"), "chunk.height", &ch->height) != TR_CK_OK)
                return ctx->err_code;
            if (json_hex(ctx, json_get(o, "sha256"), "chunk.sha256", ch->digest, ch->digest_hex) != TR_CK_OK)
                return ctx->err_code;
            if (ch->x != ox || ch->y != oy || ch->width != cw || ch->height != chh)
                return fail(ctx, TR_CK_ERR_CHUNK,
                            "bad chunk extent at %d: got %d,%d %dx%d want %d,%d %dx%d",
                            (int)idx, (int)ch->x, (int)ch->y, (int)ch->width, (int)ch->height,
                            (int)ox, (int)oy, (int)cw, (int)chh);
            if (ch->width <= 0 || ch->height <= 0)
                return fail(ctx, TR_CK_ERR_CHUNK, "non-positive chunk size");
            idx++;
        }
    }
    return TR_CK_OK;
}

static struct {
    int on;
    int valid;
    uint8_t digest[TR_CK_DIGEST_LEN];
    int32_t chunk_count;
    tr_world_t world;
    uint8_t *cat;
} s_tile_cache;

void tr_tick_checkpoint_set_tile_cache(int on)
{
    s_tile_cache.on = on ? 1 : 0;
}

static void tile_cache_copy(tr_world_t *dst, const tr_world_t *src)
{
    size_t n = (size_t)src->width * (size_t)src->height;
    memcpy(dst->tile_type, src->tile_type, n * sizeof(*src->tile_type));
    memcpy(dst->wall_type, src->wall_type, n * sizeof(*src->wall_type));
    memcpy(dst->liquid, src->liquid, n * sizeof(*src->liquid));
    memcpy(dst->visibility, src->visibility, n * sizeof(*src->visibility));
    memcpy(dst->state, src->state, n * sizeof(*src->state));
}

static int load_tiles_tail(ck_ctx *ctx, tr_tick_checkpoint_t *ck, uint8_t *cat);

typedef struct {
    uint8_t digest[TR_CK_DIGEST_LEN];
    uint8_t *data;
    size_t len;
} chunk_cache_ent;

static struct {
    int use;
    int recording;
    size_t cap;
    size_t n;
    chunk_cache_ent *ents;
} s_chunk_cache;

void tr_tick_checkpoint_chunk_cache(int use, int recording)
{
    s_chunk_cache.use = use ? 1 : 0;
    s_chunk_cache.recording = recording ? 1 : 0;
}

static size_t cc_slot(const uint8_t *d, size_t cap)
{
    uint64_t h;
    memcpy(&h, d, sizeof(h));
    return (size_t)h & (cap - 1);
}

static chunk_cache_ent *cc_find(const uint8_t *d)
{
    size_t i;
    if (!s_chunk_cache.ents)
        return NULL;
    for (i = cc_slot(d, s_chunk_cache.cap);; i = (i + 1) & (s_chunk_cache.cap - 1)) {
        chunk_cache_ent *e = &s_chunk_cache.ents[i];
        if (!e->data)
            return NULL;
        if (memcmp(e->digest, d, TR_CK_DIGEST_LEN) == 0)
            return e;
    }
}

static void cc_put(const uint8_t *d, const uint8_t *data, size_t len)
{
    size_t i;
    if (cc_find(d))
        return;
    if ((s_chunk_cache.n + 1) * 2 > s_chunk_cache.cap) {
        size_t ncap = s_chunk_cache.cap ? s_chunk_cache.cap * 2 : 4096;
        chunk_cache_ent *ne = (chunk_cache_ent *)calloc(ncap, sizeof(*ne));
        size_t k;
        if (!ne)
            return;
        for (k = 0; k < s_chunk_cache.cap; k++) {
            chunk_cache_ent *e = &s_chunk_cache.ents[k];
            if (!e->data)
                continue;
            for (i = cc_slot(e->digest, ncap); ne[i].data; i = (i + 1) & (ncap - 1))
                ;
            ne[i] = *e;
        }
        free(s_chunk_cache.ents);
        s_chunk_cache.ents = ne;
        s_chunk_cache.cap = ncap;
    }
    for (i = cc_slot(d, s_chunk_cache.cap); s_chunk_cache.ents[i].data; i = (i + 1) & (s_chunk_cache.cap - 1))
        ;
    s_chunk_cache.ents[i].data = (uint8_t *)malloc(len);
    if (!s_chunk_cache.ents[i].data)
        return;
    memcpy(s_chunk_cache.ents[i].data, data, len);
    memcpy(s_chunk_cache.ents[i].digest, d, TR_CK_DIGEST_LEN);
    s_chunk_cache.ents[i].len = len;
    s_chunk_cache.n++;
}

static int load_tiles(ck_ctx *ctx, tr_tick_checkpoint_t *ck)
{
    int32_t i;
    uint8_t *cat;
    uint8_t got[32];
    char path[4096];
    if (tr_world_alloc(&ck->world, ck->width, ck->height) != 0)
        return fail(ctx, TR_CK_ERR_WORLD, "tile array alloc failed");
    ck->world_owned = 1;
    cat = (uint8_t *)arena_alloc(ctx, (size_t)ck->chunk_count * (size_t)TR_CK_DIGEST_LEN, 1);
    if (!cat) return ctx->err_code;
    if (s_tile_cache.on && s_tile_cache.valid && s_tile_cache.chunk_count == ck->chunk_count
        && s_tile_cache.world.width == ck->width && s_tile_cache.world.height == ck->height
        && digest_eq(s_tile_cache.digest, ck->section_digest[1])) {
        /* Same tiles section (digest over the chunk digests): the decoded
         * arrays and chunk digests are the cached ones. */
        tile_cache_copy(&ck->world, &s_tile_cache.world);
        memcpy(cat, s_tile_cache.cat, (size_t)ck->chunk_count * (size_t)TR_CK_DIGEST_LEN);
        return load_tiles_tail(ctx, ck, cat);
    }
    for (i = 0; i < ck->chunk_count; i++) {
        tr_ck_chunk_t *ch = &ck->chunks[i];
        const uint8_t *data;
        size_t n;
        uint8_t dh[32];
        size_t want;
        int verified;
        int32_t x, y;
        size_t o = 0;
        want = (size_t)ch->width * (size_t)ch->height * (size_t)TR_CK_TILE_BYTES;
        if (s_chunk_cache.use) {
            chunk_cache_ent *e = cc_find(ch->digest);
            if (e && e->len == want) {
                /* Verified when cached: decode only. */
                memcpy(cat + (size_t)i * (size_t)TR_CK_DIGEST_LEN, ch->digest, TR_CK_DIGEST_LEN);
                for (x = 0; x < ch->width; x++) {
                    for (y = 0; y < ch->height; y++) {
                        tr_tile_decode(&ck->world, tr_tile_id(&ck->world, ch->x + x, ch->y + y), e->data + o);
                        o += (size_t)TR_TILE_RECORD_BYTES;
                    }
                }
                continue;
            }
        }
        if (join_path(path, sizeof(path), ck->chunk_store, ch->digest_hex) != 0)
            return fail(ctx, TR_CK_ERR_IO, "chunk path too long");
        if (read_file(ctx, path, &data, &n, 0) != TR_CK_OK) return ctx->err_code;
        if (n != want)
            return fail(ctx, TR_CK_ERR_CHUNK, "chunk %s size %zu want %zu", ch->digest_hex, n, want);
        /* A stamp from this binary (see chunk_stamp_ok) covers both the
         * content hash and the per-tile encode round-trip below; a warm
         * replay of an already-verified chunk only decodes. */
        verified = chunk_stamp_ok(path, ch->digest);
        if (verified) {
            memcpy(dh, ch->digest, TR_CK_DIGEST_LEN);
        } else {
            tr_ck_sha256(data, n, dh);
            if (!digest_eq(dh, ch->digest))
                return fail(ctx, TR_CK_ERR_HASH, "chunk content hash mismatch %s", ch->digest_hex);
            chunk_stamp_write(path, dh);
        }
        memcpy(cat + (size_t)i * (size_t)TR_CK_DIGEST_LEN, dh, TR_CK_DIGEST_LEN);
        for (x = 0; x < ch->width; x++) {
            for (y = 0; y < ch->height; y++) {
                size_t id = tr_tile_id(&ck->world, ch->x + x, ch->y + y);
                tr_tile_decode(&ck->world, id, data + o);
                if (!verified) {
                    uint8_t rec[TR_TILE_RECORD_BYTES];
                    tr_tile_encode(&ck->world, id, rec);
                    if (memcmp(rec, data + o, (size_t)TR_TILE_RECORD_BYTES) != 0)
                        return fail(ctx, TR_CK_ERR_CHUNK, "tile encode mismatch at %d,%d",
                                    (int)(ch->x + x), (int)(ch->y + y));
                }
                o += (size_t)TR_TILE_RECORD_BYTES;
            }
        }
        if (s_chunk_cache.recording)
            cc_put(dh, data, n);
    }
    tr_ck_sha256(cat, (size_t)ck->chunk_count * (size_t)TR_CK_DIGEST_LEN, got);
    if (!digest_eq(got, ck->section_digest[1]))
        return fail(ctx, TR_CK_ERR_HASH, "tiles section digest mismatch");
    if (s_tile_cache.on) {
        size_t cn = (size_t)ck->chunk_count * (size_t)TR_CK_DIGEST_LEN;
        s_tile_cache.valid = 0;
        if (s_tile_cache.world.width != ck->width || s_tile_cache.world.height != ck->height) {
            tr_world_free(&s_tile_cache.world);
            if (tr_world_alloc(&s_tile_cache.world, ck->width, ck->height) != 0)
                memset(&s_tile_cache.world, 0, sizeof(s_tile_cache.world));
        }
        free(s_tile_cache.cat);
        s_tile_cache.cat = (uint8_t *)malloc(cn);
        if (s_tile_cache.world.tile_type && s_tile_cache.cat) {
            tile_cache_copy(&s_tile_cache.world, &ck->world);
            memcpy(s_tile_cache.cat, cat, cn);
            memcpy(s_tile_cache.digest, ck->section_digest[1], TR_CK_DIGEST_LEN);
            s_tile_cache.chunk_count = ck->chunk_count;
            s_tile_cache.valid = 1;
        }
    }
    return load_tiles_tail(ctx, ck, cat);
}

static int load_tiles_tail(ck_ctx *ctx, tr_tick_checkpoint_t *ck, uint8_t *cat)
{
    ck->chunk_digest_cat = cat;
    ck->chunk_dirty = (uint8_t *)arena_alloc(ctx, (size_t)ck->chunk_count, 1);
    if (!ck->chunk_dirty)
        return ctx->err_code;
    memset(ck->chunk_dirty, 0, (size_t)ck->chunk_count);
    ck->chunk_dirty_any = 0;
    ck->chunk_gen = (uint64_t *)arena_alloc(ctx,
                                            (size_t)ck->chunk_count * sizeof(uint64_t),
                                            sizeof(uint64_t));
    if (!ck->chunk_gen)
        return ctx->err_code;
    memset(ck->chunk_gen, 0, (size_t)ck->chunk_count * sizeof(uint64_t));
    ck->chunk_gen_clock = 0;
    ck->chunk_gen_epoch = ++s_chunk_gen_epoch;
    return TR_CK_OK;
}

/* Wall clock for the TICK_TAPE_TIMING per-stage load breakdown below. */
static double ck_wall_now(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec / 1e9;
}

static int collections_retain_init(ck_ctx *ctx, tr_tick_checkpoint_t *ck,
                                   const tr_ck_section_t *sec);

int tr_tick_checkpoint_load_sections(const char *path, tr_ck_arena_t *arena,
                                     tr_tick_checkpoint_t *out, uint32_t section_mask,
                                     const uint8_t *skip_digest,
                                     char *err, size_t err_cap)
{
    ck_ctx ctx;
    g_player_lazy.valid = 0;
    g_col_bounds.valid = 0;
    free(g_col_adopt);
    g_col_adopt = NULL;
    if (g_col_mmap) {
        munmap(g_col_mmap, g_col_mmap_n);
        g_col_mmap = NULL;
        g_col_mmap_n = 0;
    }
    char manifest_path[4096];
    char dir[4096];
    char secpath[4096];
    const uint8_t *man_bytes = NULL;
    size_t man_len = 0;
    json_in jin;
    tr_ck_json_t root;
    const tr_ck_json_t *dig;
    const tr_ck_json_t *tiles;
    const tr_ck_json_t *ident_json;
    const char *s;
    struct stat st;
    int i;
    uint8_t root_cat[TR_CK_SECTION_COUNT * TR_CK_DIGEST_LEN];
    uint8_t root_got[32];
    size_t value_count = 0;
    int32_t schema = 0;
    int32_t fmt = 0;
    int32_t cx = 0, cy = 0;
    int want_tiles;
    int want_collections;
    int want_random;

    if (!path || !arena || !out)
        return TR_CK_ERR_ARG;
    tr_tick_checkpoint_init(out);
    memset(&ctx, 0, sizeof(ctx));
    ctx.arena = arena;
    ctx.err = err;
    ctx.err_cap = err_cap;
    ctx.value_count = &value_count;
    if (err && err_cap) err[0] = 0;
    double tp0, tp1, tp2, tp3, tp4, tp5, tp6;
    int tpon = getenv("TICK_TAPE_TIMING") != NULL;
    tp0 = ck_wall_now();

    if (stat(path, &st) != 0)
        return fail(&ctx, TR_CK_ERR_IO, "checkpoint path missing: %s", path);
    if (S_ISDIR(st.st_mode)) {
        if (join_path(manifest_path, sizeof(manifest_path), path, "manifest.json") != 0)
            return fail(&ctx, TR_CK_ERR_IO, "manifest path too long");
    } else {
        if (strlen(path) >= sizeof(manifest_path))
            return fail(&ctx, TR_CK_ERR_IO, "path too long");
        memcpy(manifest_path, path, strlen(path) + 1);
    }
    if (parent_dir(manifest_path, dir, sizeof(dir)) != 0)
        return fail(&ctx, TR_CK_ERR_IO, "cannot take parent of %s", manifest_path);
    if (strlen(dir) >= sizeof(out->source_dir))
        return fail(&ctx, TR_CK_ERR_IO, "source dir too long");
    memcpy(out->source_dir, dir, strlen(dir) + 1);
    if (read_file(&ctx, manifest_path, &man_bytes, &man_len, 0) != TR_CK_OK)
        return ctx.err_code;
    tp1 = ck_wall_now();

    memset(&root, 0, sizeof(root));
    jin.p = man_bytes;
    jin.n = man_len;
    jin.o = 0;
    jin.ctx = &ctx;
    jin.depth = 0;
    if (js_value(&jin, &root) != TR_CK_OK) return ctx.err_code;
    js_skip(&jin);
    if (jin.o != jin.n)
        return fail(&ctx, TR_CK_ERR_JSON, "trailing json bytes");
    if (json_require_keys(&ctx, &root, k_manifest_keys, 8, "manifest") != TR_CK_OK)
        return ctx.err_code;
    if (json_i32(&ctx, json_get(&root, "schema_version"), "schema_version", &schema) != TR_CK_OK)
        return ctx.err_code;
    if (schema != 1)
        return fail(&ctx, TR_CK_ERR_SCHEMA, "unsupported schema_version %d", (int)schema);
    out->schema_version = schema;
    if (json_i32(&ctx, json_get(&root, "format_version"), "format_version", &fmt) != TR_CK_OK)
        return ctx.err_code;
    if (fmt != TR_TICK_FORMAT_VERSION)
        return fail(&ctx, TR_CK_ERR_SCHEMA, "unsupported format_version %d", (int)fmt);
    out->format_version = fmt;
    {
        uint8_t schema_bytes[TR_CK_DIGEST_LEN];
        if (json_hex(&ctx, json_get(&root, "schema_sha256"), "schema_sha256",
                     schema_bytes, out->schema_sha256) != TR_CK_OK)
            return ctx.err_code;
        if (strcmp(out->schema_sha256, tr_tick_schema_sha256_hex()) != 0)
            return fail(&ctx, TR_CK_ERR_HASH, "schema_sha256 mismatch: got %s want %s",
                        out->schema_sha256, tr_tick_schema_sha256_hex());
    }
    if (json_str(&ctx, json_get(&root, "operation"), "operation", &s) != TR_CK_OK)
        return ctx.err_code;
    if (strlen(s) >= sizeof(out->operation))
        return fail(&ctx, TR_CK_ERR_SCHEMA, "operation too long");
    memcpy(out->operation, s, strlen(s) + 1);
    if (json_str(&ctx, json_get(&root, "chunk_store"), "chunk_store", &s) != TR_CK_OK)
        return ctx.err_code;
    if (!is_abs(s))
        return fail(&ctx, TR_CK_ERR_SCHEMA, "chunk_store must be an absolute path");
    if (strlen(s) >= sizeof(out->chunk_store))
        return fail(&ctx, TR_CK_ERR_SCHEMA, "chunk_store too long");
    memcpy(out->chunk_store, s, strlen(s) + 1);

    dig = json_get(&root, "digests");
    if (json_require_keys(&ctx, dig, k_digest_keys, 9, "digests") != TR_CK_OK)
        return ctx.err_code;
    if (json_hex(&ctx, json_get(dig, "root"), "digests.root", out->root, out->root_hex) != TR_CK_OK)
        return ctx.err_code;
    for (i = 0; i < TR_CK_SECTION_COUNT; i++) {
        char name[40];
        snprintf(name, sizeof(name), "digests.%s", k_section_names[i]);
        if (json_hex(&ctx, json_get(dig, k_section_names[i]), name,
                     out->section_digest[i], out->section_hex[i]) != TR_CK_OK)
            return ctx.err_code;
    }

    tiles = json_get(&root, "tiles");
    if (json_require_keys(&ctx, tiles, k_tiles_keys, 6, "tiles") != TR_CK_OK)
        return ctx.err_code;
    if (json_i32(&ctx, json_get(tiles, "width"), "tiles.width", &out->width) != TR_CK_OK)
        return ctx.err_code;
    if (json_i32(&ctx, json_get(tiles, "height"), "tiles.height", &out->height) != TR_CK_OK)
        return ctx.err_code;
    if (json_i32(&ctx, json_get(tiles, "chunk_size"), "tiles.chunk_size", &out->chunk_size) != TR_CK_OK)
        return ctx.err_code;
    if (json_i32(&ctx, json_get(tiles, "chunk_count_x"), "tiles.chunk_count_x", &cx) != TR_CK_OK)
        return ctx.err_code;
    if (json_i32(&ctx, json_get(tiles, "chunk_count_y"), "tiles.chunk_count_y", &cy) != TR_CK_OK)
        return ctx.err_code;
    if (out->width <= 0 || out->height <= 0)
        return fail(&ctx, TR_CK_ERR_DIMS, "non-positive world size");
    if (out->chunk_size != TR_CK_CHUNK_SIZE)
        return fail(&ctx, TR_CK_ERR_CHUNK, "chunk_size must be 64");
    out->chunk_count_x = tr_ck_chunk_count(out->width);
    out->chunk_count_y = tr_ck_chunk_count(out->height);
    if (cx != out->chunk_count_x || cy != out->chunk_count_y)
        return fail(&ctx, TR_CK_ERR_CHUNK, "chunk_count mismatch");
    if (parse_chunks(&ctx, json_get(tiles, "chunks"), out) != TR_CK_OK)
        return ctx.err_code;

    ident_json = json_get(&root, "identity");
    if (join_path(secpath, sizeof(secpath), dir, "sections/identity.json") != 0)
        return fail(&ctx, TR_CK_ERR_IO, "identity path too long");
    if (read_file(&ctx, secpath, &out->identity.bytes, &out->identity.size, 0) != TR_CK_OK)
        return ctx.err_code;
    {
        const char *needle = "\"identity\":";
        size_t nlen = strlen(needle);
        size_t o;
        int found = 0;
        for (o = 0; o + nlen <= man_len; o++) {
            if (memcmp(man_bytes + o, needle, nlen) == 0) {
                found = 1;
                o += nlen;
                break;
            }
        }
        if (!found)
            return fail(&ctx, TR_CK_ERR_JSON, "manifest identity value missing");
        if (o + out->identity.size > man_len
            || memcmp(man_bytes + o, out->identity.bytes, out->identity.size) != 0)
            return fail(&ctx, TR_CK_ERR_HASH, "manifest identity bytes != identity.json");
    }
    tr_ck_sha256(out->identity.bytes, out->identity.size, out->identity.digest);
    tr_ck_hex32(out->identity.digest, out->identity.digest_hex);
    if (!digest_eq(out->identity.digest, out->section_digest[0]))
        return fail(&ctx, TR_CK_ERR_HASH, "identity.json digest mismatch");
    {
        json_in ijin;
        tr_ck_json_t parsed;
        memset(&parsed, 0, sizeof(parsed));
        ijin.p = out->identity.bytes;
        ijin.n = out->identity.size;
        ijin.o = 0;
        ijin.ctx = &ctx;
        ijin.depth = 0;
        if (js_value(&ijin, &parsed) != TR_CK_OK) return ctx.err_code;
        js_skip(&ijin);
        if (ijin.o != ijin.n)
            return fail(&ctx, TR_CK_ERR_JSON, "trailing identity json");
        if (validate_identity_json(&ctx, &parsed) != TR_CK_OK) return ctx.err_code;
        if (validate_identity_json(&ctx, ident_json) != TR_CK_OK) return ctx.err_code;
        out->identity.json = (tr_ck_json_t *)arena_alloc(&ctx, sizeof(tr_ck_json_t), 8);
        if (!out->identity.json) return ctx.err_code;
        *out->identity.json = parsed;
    }
    out->loaded_mask |= TR_TICK_MASK_BIT(TR_TICK_SEC_IDENTITY);

    want_tiles = section_wanted(section_mask, skip_digest, TR_TICK_SEC_TILES,
                                out->section_digest[TR_TICK_SEC_TILES]);
    want_collections = section_wanted(section_mask, skip_digest, TR_TICK_SEC_COLLECTIONS,
                                      out->section_digest[TR_TICK_SEC_COLLECTIONS]);
    want_random = section_wanted(section_mask, skip_digest, TR_TICK_SEC_RANDOM,
                                 out->section_digest[TR_TICK_SEC_RANDOM]);

    out->field_count = 0;
    for (i = 0; i < TR_TICK_BIN_SECTION_COUNT; i++) {
        const uint8_t *bytes;
        size_t n;
        tr_ck_section_t *sec = &out->bin_section[i];
        int sec_id = i + 2;
        if (!section_wanted(section_mask, skip_digest, sec_id, out->section_digest[sec_id]))
            continue;
        {
            int pn = snprintf(secpath, sizeof(secpath), "%s/sections/%s", dir, k_bin_files[i]);
            if (pn < 0 || (size_t)pn >= sizeof(secpath))
                return fail(&ctx, TR_CK_ERR_IO, "section path too long");
        }
        {
            double s0 = tpon ? ck_wall_now() : 0.0;
            double s1, s2;
            uint8_t got[TR_CK_DIGEST_LEN];
            struct stat pst, zst;
            char zbuf[sizeof(secpath) + 4];
            const char *src = secpath;
            /* Recordings pack the sections as <name>.bin.zst and read_file
             * falls back to the .zst form. Stamp the file that really
             * exists: a stamp keyed by the plain path never hits (its stat
             * fails) and the digest is recomputed on every replay. */
            if (stat(secpath, &pst) != 0
                && snprintf(zbuf, sizeof(zbuf), "%s.zst", secpath) >= 0
                && stat(zbuf, &zst) == 0)
                src = zbuf;
            {
                /* Port snaps store the collections section uncompressed, so
                 * the 264 MB read dominates a resumed load. Serve it from
                 * the content-addressed cache keyed by the manifest's
                 * section digest: on a hit the payload is copied into the
                 * arena exactly as read_file would leave it and the hash
                 * step is skipped (the stamp proved the digest); a miss
                 * reads, hashes and, when this section was loaded before,
                 * stores the payload for the next load. */
                uint8_t *cmap = NULL;
                size_t cmap_n = 0;
                if (sec_id == TR_TICK_SEC_COLLECTIONS)
                    cmap = colcache_map_digest(out->section_digest[sec_id], &cmap_n);
                if (cmap) {
                    /* Keep the mapping as the section bytes instead of
                     * copying 264 MB into the arena: the cache file ends
                     * in a zero sentinel byte, so the payload read here
                     * still satisfies the bytes[n] == 0 contract, and
                     * sec->bytes / the lazy player payload stay valid for
                     * the checkpoint's lifetime. Munmapped at the start of
                     * the next load (g_col_mmap), not here. */
                    if (g_col_mmap) {
                        munmap(g_col_mmap, g_col_mmap_n);
                        g_col_mmap = NULL;
                        g_col_mmap_n = 0;
                    }
                    g_col_mmap = cmap;
                    g_col_mmap_n = cmap_n + 1u;
                    bytes = cmap;
                    n = cmap_n;
                    s1 = tpon ? ck_wall_now() : 0.0;
                    memcpy(got, out->section_digest[sec_id], TR_CK_DIGEST_LEN);
                } else {
                    /* any_stamp_exists must be read BEFORE the verify branch
                     * below: verify_stamp_write would make a first-ever load
                     * look re-loaded and pay the 264 MB store for a snapshot
                     * nothing resumes from twice. */
                    int had_stamp = sec_id == TR_TICK_SEC_COLLECTIONS
                                        ? any_stamp_exists(src) : 0;
                    if (read_file(&ctx, secpath, &bytes, &n,
                                  sec_id == TR_TICK_SEC_COLLECTIONS) != TR_CK_OK)
                        return ctx.err_code;
                    s1 = tpon ? ck_wall_now() : 0.0;
                    if (verify_stamp_ok(src, out->section_digest[sec_id])) {
                        memcpy(got, out->section_digest[sec_id], TR_CK_DIGEST_LEN);
                    } else {
                        tr_ck_sha256(bytes, n, got);
                        if (!digest_eq(got, out->section_digest[sec_id]))
                            return fail(&ctx, TR_CK_ERR_HASH, "%s digest mismatch",
                                        k_bin_names[i]);
                        verify_stamp_write(src, got);
                    }
                    if (sec_id == TR_TICK_SEC_COLLECTIONS && had_stamp)
                        colcache_store_digest(out->section_digest[sec_id], bytes, n);
                }
            }
            s2 = tpon ? ck_wall_now() : 0.0;
            /* Init the retained pack before the unpack: the col index it
             * builds hands the parallel decode the slot boundaries, so the
             * payload is walked once, not twice. A failure keeps the load
             * alive: prepare_digest retries with a plain copy and falls
             * back to tree hashing, the same path a failed splice takes. */
            if (sec_id == TR_TICK_SEC_COLLECTIONS) {
                tr_ck_section_t pre;
                tprof_begin(TPROF_RETAIN_INIT);
                memset(&pre, 0, sizeof(pre));
                pre.bytes = bytes;
                pre.size = n;
                memcpy(pre.digest, got, TR_CK_DIGEST_LEN);
                if (collections_retain_init(&ctx, out, &pre) != TR_CK_OK) {
                    out->pack_retain_ready = 0;
                    out->col_idx_ready = 0;
                    ctx.err_code = TR_CK_OK;
                    if (ctx.err && ctx.err_cap)
                        ctx.err[0] = 0;
                }
                tprof_end(TPROF_RETAIN_INIT);
            }
            if (unpack_section(&ctx, bytes, n, sec, i, got) != TR_CK_OK) return ctx.err_code;
            if (tpon)
                fprintf(stderr, "TIMING ckpt sec: %s read %.3f hash %.3f unpack %.3f (%zu bytes)\n",
                        k_bin_names[i], s1 - s0, s2 - s1, ck_wall_now() - s2, n);
        }
        sec->name = k_bin_names[i];
        out->field_count += sec->field_count;
        out->loaded_mask |= TR_TICK_MASK_BIT(sec_id);
    }
    tp2 = ck_wall_now();

    if (want_random) {
        const tr_ck_field_t *mr = find_field(&out->bin_section[5], "Main._rand");
        const tr_ck_field_t *gr = find_field(&out->bin_section[5], "WorldGen._genRand");
        const tr_ck_field_t *gs = find_field(&out->bin_section[5], "WorldGen._genRandSeed");
        const tr_ck_field_t *ls = find_field(&out->bin_section[5], "WorldGen._lastSeed");
        if (!mr || !gr || !gs || !ls)
            return fail(&ctx, TR_CK_ERR_SCHEMA, "random fields missing after name check");
        if (extract_urand(&ctx, &mr->value, &out->main_rand, "Main._rand") != TR_CK_OK)
            return ctx.err_code;
        if (extract_urand(&ctx, &gr->value, &out->gen_rand, "WorldGen._genRand") != TR_CK_OK)
            return ctx.err_code;
        if (gs->value.kind != TR_CK_KIND_I32 || ls->value.kind != TR_CK_KIND_I32)
            return fail(&ctx, TR_CK_ERR_SCHEMA, "random seeds are not i32");
        out->gen_rand_seed = gs->value.u.i32;
        out->last_seed = ls->value.u.i32;
        out->has_rng = 1;
    }

    if (want_collections) {
        if (extract_npcs(&ctx, out) != TR_CK_OK) return ctx.err_code;
        if (extract_players(&ctx, out) != TR_CK_OK) return ctx.err_code;
        if (extract_projectiles(&ctx, out) != TR_CK_OK) return ctx.err_code;
        if (extract_items(&ctx, out) != TR_CK_OK) return ctx.err_code;
        /* The retained pack was already initialized before the collections
         * unpack (its col index feeds the parallel decode's boundary
         * scan). */
    }
    tp3 = ck_wall_now();

    if (want_tiles) {
        if (load_tiles(&ctx, out) != TR_CK_OK) {
            tr_tick_checkpoint_release(out);
            return ctx.err_code;
        }
        out->loaded_mask |= TR_TICK_MASK_BIT(TR_TICK_SEC_TILES);
    }
    tp4 = ck_wall_now();

    for (i = 0; i < TR_CK_SECTION_COUNT; i++)
        memcpy(root_cat + (size_t)i * (size_t)TR_CK_DIGEST_LEN, out->section_digest[i], TR_CK_DIGEST_LEN);
    tr_ck_sha256(root_cat, sizeof(root_cat), root_got);
    if (!digest_eq(root_got, out->root)) {
        tr_tick_checkpoint_release(out);
        return fail(&ctx, TR_CK_ERR_HASH, "semantic root mismatch");
    }
    out->value_count = value_count;
    tp5 = ck_wall_now();
    tp6 = ck_wall_now();
    if (tpon)
        fprintf(stderr, "TIMING ckpt: manifest %.3f unpack %.3f extract %.3f tiles %.3f root+end %.3f total %.3f\n",
                tp1 - tp0, tp2 - tp1, tp3 - tp2, tp4 - tp3, tp5 - tp4, tp6 - tp0);
    return TR_CK_OK;
}

int tr_tick_checkpoint_load(const char *path, tr_ck_arena_t *arena, tr_tick_checkpoint_t *out,
                            char *err, size_t err_cap)
{
    return tr_tick_checkpoint_load_sections(path, arena, out, TR_TICK_MASK_ALL, NULL, err, err_cap);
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

static int js_put_raw(bout_t *b, const char *s)
{
    return wr_raw(b, s, strlen(s));
}

static int js_put_str(bout_t *b, const char *s)
{
    const unsigned char *p = (const unsigned char *)s;
    if (wr_u8(b, (uint8_t)'"') != TR_CK_OK) return b->ctx->err_code;
    while (*p) {
        unsigned char c = *p++;
        if (c == '"' || c == '\\') {
            if (wr_u8(b, (uint8_t)'\\') != TR_CK_OK) return b->ctx->err_code;
            if (wr_u8(b, c) != TR_CK_OK) return b->ctx->err_code;
        } else if (c < 0x20) {
            char tmp[8];
            int n = snprintf(tmp, sizeof(tmp), "\\u%04x", (unsigned)c);
            if (n < 0) return fail(b->ctx, TR_CK_ERR_JSON, "escape failed");
            if (wr_raw(b, tmp, (size_t)n) != TR_CK_OK) return b->ctx->err_code;
        } else {
            if (wr_u8(b, c) != TR_CK_OK) return b->ctx->err_code;
        }
    }
    return wr_u8(b, (uint8_t)'"');
}

static int js_put_i32(bout_t *b, int32_t v)
{
    char tmp[32];
    int n = snprintf(tmp, sizeof(tmp), "%d", (int)v);
    if (n < 0) return fail(b->ctx, TR_CK_ERR_JSON, "i32 format failed");
    return wr_raw(b, tmp, (size_t)n);
}

static int write_manifest(ck_ctx *ctx, const tr_tick_checkpoint_t *ck, const char *path)
{
    bout_t b;
    int32_t i;
    b.p = (uint8_t *)arena_alloc(ctx, 1024u * 1024u, 1);
    if (!b.p) return ctx->err_code;
    b.n = 1024u * 1024u;
    b.o = 0;
    b.ctx = ctx;
    if (js_put_raw(&b, "{\"schema_version\":") != TR_CK_OK) return ctx->err_code;
    if (js_put_i32(&b, ck->schema_version) != TR_CK_OK) return ctx->err_code;
    if (js_put_raw(&b, ",\"format_version\":") != TR_CK_OK) return ctx->err_code;
    if (js_put_i32(&b, ck->format_version) != TR_CK_OK) return ctx->err_code;
    if (js_put_raw(&b, ",\"operation\":") != TR_CK_OK) return ctx->err_code;
    if (js_put_str(&b, ck->operation) != TR_CK_OK) return ctx->err_code;
    if (js_put_raw(&b, ",\"schema_sha256\":") != TR_CK_OK) return ctx->err_code;
    if (js_put_str(&b, ck->schema_sha256) != TR_CK_OK) return ctx->err_code;
    if (js_put_raw(&b, ",\"chunk_store\":") != TR_CK_OK) return ctx->err_code;
    if (js_put_str(&b, ck->chunk_store) != TR_CK_OK) return ctx->err_code;
    if (js_put_raw(&b, ",\"identity\":") != TR_CK_OK) return ctx->err_code;
    if (wr_raw(&b, ck->identity.bytes, ck->identity.size) != TR_CK_OK) return ctx->err_code;
    if (js_put_raw(&b, ",\"digests\":{\"root\":") != TR_CK_OK) return ctx->err_code;
    if (js_put_str(&b, ck->root_hex) != TR_CK_OK) return ctx->err_code;
    for (i = 0; i < TR_CK_SECTION_COUNT; i++) {
        if (js_put_raw(&b, ",\"") != TR_CK_OK) return ctx->err_code;
        if (js_put_raw(&b, k_section_names[i]) != TR_CK_OK) return ctx->err_code;
        if (js_put_raw(&b, "\":") != TR_CK_OK) return ctx->err_code;
        if (js_put_str(&b, ck->section_hex[i]) != TR_CK_OK) return ctx->err_code;
    }
    if (js_put_raw(&b, "},\"tiles\":{\"width\":") != TR_CK_OK) return ctx->err_code;
    if (js_put_i32(&b, ck->width) != TR_CK_OK) return ctx->err_code;
    if (js_put_raw(&b, ",\"height\":") != TR_CK_OK) return ctx->err_code;
    if (js_put_i32(&b, ck->height) != TR_CK_OK) return ctx->err_code;
    if (js_put_raw(&b, ",\"chunk_size\":") != TR_CK_OK) return ctx->err_code;
    if (js_put_i32(&b, ck->chunk_size) != TR_CK_OK) return ctx->err_code;
    if (js_put_raw(&b, ",\"chunk_count_x\":") != TR_CK_OK) return ctx->err_code;
    if (js_put_i32(&b, ck->chunk_count_x) != TR_CK_OK) return ctx->err_code;
    if (js_put_raw(&b, ",\"chunk_count_y\":") != TR_CK_OK) return ctx->err_code;
    if (js_put_i32(&b, ck->chunk_count_y) != TR_CK_OK) return ctx->err_code;
    if (js_put_raw(&b, ",\"chunks\":[") != TR_CK_OK) return ctx->err_code;
    for (i = 0; i < ck->chunk_count; i++) {
        const tr_ck_chunk_t *ch = &ck->chunks[i];
        if (i) {
            if (js_put_raw(&b, ",") != TR_CK_OK) return ctx->err_code;
        }
        if (js_put_raw(&b, "{\"x\":") != TR_CK_OK) return ctx->err_code;
        if (js_put_i32(&b, ch->x) != TR_CK_OK) return ctx->err_code;
        if (js_put_raw(&b, ",\"y\":") != TR_CK_OK) return ctx->err_code;
        if (js_put_i32(&b, ch->y) != TR_CK_OK) return ctx->err_code;
        if (js_put_raw(&b, ",\"width\":") != TR_CK_OK) return ctx->err_code;
        if (js_put_i32(&b, ch->width) != TR_CK_OK) return ctx->err_code;
        if (js_put_raw(&b, ",\"height\":") != TR_CK_OK) return ctx->err_code;
        if (js_put_i32(&b, ch->height) != TR_CK_OK) return ctx->err_code;
        if (js_put_raw(&b, ",\"sha256\":") != TR_CK_OK) return ctx->err_code;
        if (js_put_str(&b, ch->digest_hex) != TR_CK_OK) return ctx->err_code;
        if (js_put_raw(&b, "}") != TR_CK_OK) return ctx->err_code;
    }
    if (js_put_raw(&b, "]}}") != TR_CK_OK) return ctx->err_code;
    if (write_all(path, b.p, b.o) != 0)
        return fail(ctx, TR_CK_ERR_IO, "cannot write %s", path);
    return TR_CK_OK;
}

int tr_tick_checkpoint_rewrite(const tr_tick_checkpoint_t *ck, const char *dest,
                               tr_ck_arena_t *arena, char *err, size_t err_cap)
{
    ck_ctx ctx;
    char secdir[4096];
    char path[4096];
    bout_t out;
    int i;
    uint8_t got[TR_CK_DIGEST_LEN];

    if (!ck || !dest || !arena)
        return TR_CK_ERR_ARG;
    /* The collections section packs from the value trees, so pending lazy
     * player slots must be decoded first (the splice path does not need
     * this: it keeps their raw bytes). */
    if (ck->players.lazy_pending) {
        int32_t s;
        for (s = 0; s < ck->players.count; s++)
            if (tr_tick_player_pool_decode((tr_tick_checkpoint_t *)ck, s) != TR_CK_OK)
                return TR_CK_ERR_SCHEMA;
    }
    if (ck->players.shared) {
        /* The pack below walks the value trees, so a slot still aliasing
         * the prototype's tree (whoAmI is the prototype's) needs its own
         * tree or its bytes carry the wrong index. */
        int32_t s;
        for (s = 0; s < ck->players.count; s++)
            if (tr_tick_player_pool_materialize((tr_tick_checkpoint_t *)ck, s) != TR_CK_OK)
                return TR_CK_ERR_SCHEMA;
    }
    memset(&ctx, 0, sizeof(ctx));
    ctx.arena = arena;
    ctx.err = err;
    ctx.err_cap = err_cap;
    if (err && err_cap) err[0] = 0;
    if (mkdir_p(dest) != 0)
        return fail(&ctx, TR_CK_ERR_IO, "cannot create %s", dest);
    if (join_path(secdir, sizeof(secdir), dest, "sections") != 0)
        return fail(&ctx, TR_CK_ERR_IO, "sections path too long");
    if (mkdir_p(secdir) != 0)
        return fail(&ctx, TR_CK_ERR_IO, "cannot create %s", secdir);
    if (join_path(path, sizeof(path), secdir, "identity.json") != 0)
        return fail(&ctx, TR_CK_ERR_IO, "identity path too long");
    if (write_all(path, ck->identity.bytes, ck->identity.size) != 0)
        return fail(&ctx, TR_CK_ERR_IO, "cannot write identity.json");

    out.p = (uint8_t *)arena_alloc(&ctx, (size_t)384 * 1024u * 1024u, 8);
    if (!out.p) return ctx.err_code;
    out.n = (size_t)384 * 1024u * 1024u;
    out.ctx = &ctx;
    for (i = 0; i < TR_TICK_BIN_SECTION_COUNT; i++) {
        if (pack_section(&ctx, &ck->bin_section[i], &out) != TR_CK_OK) return ctx.err_code;
        tr_ck_sha256(out.p, out.o, got);
        if (!digest_eq(got, ck->section_digest[i + 2]))
            return fail(&ctx, TR_CK_ERR_HASH, "rewrite digest mismatch for %s", k_bin_names[i]);
        if (join_path(path, sizeof(path), secdir, k_bin_files[i]) != 0)
            return fail(&ctx, TR_CK_ERR_IO, "section path too long");
        if (write_all(path, out.p, out.o) != 0)
            return fail(&ctx, TR_CK_ERR_IO, "cannot write %s", k_bin_files[i]);
    }
    if (join_path(path, sizeof(path), dest, "manifest.json") != 0)
        return fail(&ctx, TR_CK_ERR_IO, "manifest path too long");
    if (write_manifest(&ctx, ck, path) != TR_CK_OK) return ctx.err_code;
    return TR_CK_OK;
}

static int copy_or_link(const char *src, const char *dst)
{
    uint8_t buf[1 << 16];
    FILE *in;
    FILE *out;
    size_t n;
    if (link(src, dst) == 0) return 0;
    if (errno == EEXIST) {
        if (unlink(dst) != 0) return -1;
        if (link(src, dst) == 0) return 0;
    }
    in = fopen(src, "rb");
    if (!in) return -1;
    out = fopen(dst, "wb");
    if (!out) {
        fclose(in);
        return -1;
    }
    while ((n = fread(buf, 1, sizeof(buf), in)) > 0) {
        if (fwrite(buf, 1, n, out) != n) {
            fclose(in);
            fclose(out);
            return -1;
        }
    }
    if (ferror(in)) {
        fclose(in);
        fclose(out);
        return -1;
    }
    fclose(in);
    fclose(out);
    return 0;
}

static int recompute_loaded_digests(ck_ctx *ctx, tr_tick_checkpoint_t *ck)
{
    bout_t out;
    int i;
    uint8_t got[TR_CK_DIGEST_LEN];
    uint8_t root_cat[TR_CK_SECTION_COUNT * TR_CK_DIGEST_LEN];
    size_t pack_cap = (size_t)384 * 1024u * 1024u;

    if ((ck->loaded_mask & TR_TICK_MASK_BIT(TR_TICK_SEC_COLLECTIONS)) == 0)
        pack_cap = (size_t)64 * 1024u * 1024u;
    out.p = (uint8_t *)arena_alloc(ctx, pack_cap, 8);
    if (!out.p) return ctx->err_code;
    out.n = pack_cap;
    out.ctx = ctx;
    for (i = 0; i < TR_TICK_BIN_SECTION_COUNT; i++) {
        int sec_id = i + 2;
        tr_ck_section_t *sec = &ck->bin_section[i];
        uint8_t *stable;
        if ((ck->loaded_mask & TR_TICK_MASK_BIT(sec_id)) == 0) continue;
        if (sec->field_count <= 0 && sec->bytes && sec->size) {
            tr_ck_sha256(sec->bytes, sec->size, got);
            memcpy(ck->section_digest[sec_id], got, TR_CK_DIGEST_LEN);
            tr_ck_hex32(got, ck->section_hex[sec_id]);
            memcpy(sec->digest, got, TR_CK_DIGEST_LEN);
            tr_ck_hex32(got, sec->digest_hex);
            continue;
        }
        if (pack_section(ctx, sec, &out) != TR_CK_OK) return ctx->err_code;
        tr_ck_sha256(out.p, out.o, got);
        stable = (uint8_t *)arena_alloc(ctx, out.o, 1);
        if (!stable) return ctx->err_code;
        memcpy(stable, out.p, out.o);
        sec->bytes = stable;
        sec->size = out.o;
        memcpy(sec->digest, got, TR_CK_DIGEST_LEN);
        tr_ck_hex32(got, sec->digest_hex);
        memcpy(ck->section_digest[sec_id], got, TR_CK_DIGEST_LEN);
        tr_ck_hex32(got, ck->section_hex[sec_id]);
    }
    for (i = 0; i < TR_CK_SECTION_COUNT; i++)
        memcpy(root_cat + (size_t)i * (size_t)TR_CK_DIGEST_LEN, ck->section_digest[i], TR_CK_DIGEST_LEN);
    tr_ck_sha256(root_cat, sizeof(root_cat), ck->root);
    tr_ck_hex32(ck->root, ck->root_hex);
    return TR_CK_OK;
}

int tr_tick_checkpoint_write_mutated(tr_tick_checkpoint_t *ck, const char *dest,
                                     tr_ck_arena_t *arena, char *err, size_t err_cap)
{
    ck_ctx ctx;
    char secdir[4096];
    char path[4096];
    char src[4096];
    int i;

    if (!ck || !dest || !arena)
        return TR_CK_ERR_ARG;
    memset(&ctx, 0, sizeof(ctx));
    ctx.arena = arena;
    ctx.err = err;
    ctx.err_cap = err_cap;
    if (err && err_cap) err[0] = 0;
    if (ck->source_dir[0] == 0)
        return fail(&ctx, TR_CK_ERR_ARG, "write_mutated needs a loaded source_dir");
    if (recompute_loaded_digests(&ctx, ck) != TR_CK_OK) return ctx.err_code;
    if (mkdir_p(dest) != 0)
        return fail(&ctx, TR_CK_ERR_IO, "cannot create %s", dest);
    if (join_path(secdir, sizeof(secdir), dest, "sections") != 0)
        return fail(&ctx, TR_CK_ERR_IO, "sections path too long");
    if (mkdir_p(secdir) != 0)
        return fail(&ctx, TR_CK_ERR_IO, "cannot create %s", secdir);
    if (join_path(path, sizeof(path), secdir, "identity.json") != 0)
        return fail(&ctx, TR_CK_ERR_IO, "identity path too long");
    if (write_all(path, ck->identity.bytes, ck->identity.size) != 0)
        return fail(&ctx, TR_CK_ERR_IO, "cannot write identity.json");

    for (i = 0; i < TR_TICK_BIN_SECTION_COUNT; i++) {
        int sec_id = i + 2;
        const tr_ck_section_t *sec = &ck->bin_section[i];
        if (join_path(path, sizeof(path), secdir, k_bin_files[i]) != 0)
            return fail(&ctx, TR_CK_ERR_IO, "section path too long");
        if ((ck->loaded_mask & TR_TICK_MASK_BIT(sec_id)) != 0 && sec->bytes && sec->size) {
            if (write_all(path, sec->bytes, sec->size) != 0)
                return fail(&ctx, TR_CK_ERR_IO, "cannot write %s", k_bin_files[i]);
            continue;
        }
        if (join_path(src, sizeof(src), ck->source_dir, "sections") != 0)
            return fail(&ctx, TR_CK_ERR_IO, "source section path too long");
        {
            char src_file[4096];
            if (join_path(src_file, sizeof(src_file), src, k_bin_files[i]) != 0)
                return fail(&ctx, TR_CK_ERR_IO, "source file path too long");
            if (copy_or_link(src_file, path) != 0)
                return fail(&ctx, TR_CK_ERR_IO, "cannot copy %s from %s", k_bin_files[i], src_file);
        }
    }
    if (join_path(path, sizeof(path), dest, "manifest.json") != 0)
        return fail(&ctx, TR_CK_ERR_IO, "manifest path too long");
    if (write_manifest(&ctx, ck, path) != TR_CK_OK) return ctx.err_code;
    return TR_CK_OK;
}

static void poke_i32(uint8_t *p, int32_t v)
{
    uint32_t u = (uint32_t)v;
    p[0] = (uint8_t)(u & 0xffu);
    p[1] = (uint8_t)((u >> 8) & 0xffu);
    p[2] = (uint8_t)((u >> 16) & 0xffu);
    p[3] = (uint8_t)((u >> 24) & 0xffu);
}

static int skip_str_bytes(bin_t *b)
{
    int32_t n = rd_i32(b);
    if (b->ctx->err_code != TR_CK_OK) return b->ctx->err_code;
    if (n < -1)
        return fail(b->ctx, TR_CK_ERR_SCHEMA, "invalid string length %d", (int)n);
    if (n <= 0)
        return TR_CK_OK;
    if (!rd_raw(b, (size_t)n) && n > 0)
        return b->ctx->err_code;
    return TR_CK_OK;
}

static int skip_value(bin_t *b, int depth);

/* Byte width of a fixed-size kind's payload (skip_value's advance for it),
 * or -1 when the kind is variable-length and must skip per element. */
static int skip_stride(uint8_t kind)
{
    switch (kind) {
    case TR_CK_KIND_BOOL:
    case TR_CK_KIND_I8:
    case TR_CK_KIND_U8:
        return 1;
    case TR_CK_KIND_I16:
    case TR_CK_KIND_U16:
        return 2;
    case TR_CK_KIND_I32:
    case TR_CK_KIND_U32:
    case TR_CK_KIND_F32:
    case TR_CK_KIND_POINT16:
    case TR_CK_KIND_COLOR:
        return 4;
    case TR_CK_KIND_I64:
    case TR_CK_KIND_U64:
    case TR_CK_KIND_F64:
    case TR_CK_KIND_POINT:
    case TR_CK_KIND_VEC2:
        return 8;
    case TR_CK_KIND_VEC2D:
    case TR_CK_KIND_RECT:
        return 16;
    case TR_CK_KIND_DATETIME:
        return 12;
    case TR_CK_KIND_GUID:
        return 16;
    case TR_TICK_KIND_SLOT:
        return 5;
    default:
        return -1;
    }
}

static int skip_seq(bin_t *b, uint8_t kind, int depth)
{
    int32_t i;
    int32_t n;
    int32_t r;
    int32_t k;
    uint64_t total = 1;
    if (skip_str_bytes(b) != TR_CK_OK) return b->ctx->err_code;
    if (kind == TR_CK_KIND_ARRAY) {
        r = rd_i32(b);
        if (b->ctx->err_code != TR_CK_OK) return b->ctx->err_code;
        if (r < 1 || r > 8)
            return fail(b->ctx, TR_CK_ERR_SCHEMA, "bad array rank %d", (int)r);
        for (k = 0; k < r; k++) {
            int32_t L = rd_i32(b);
            if (b->ctx->err_code != TR_CK_OK) return b->ctx->err_code;
            if (L < 0)
                return fail(b->ctx, TR_CK_ERR_SCHEMA, "negative array length");
            if (L != 0 && total > (uint64_t)TR_TICK_MAX_ARRAY / (uint64_t)L)
                return fail(b->ctx, TR_CK_ERR_SCHEMA, "array size overflow");
            total *= (uint64_t)L;
        }
        if (total > (uint64_t)TR_TICK_MAX_ARRAY)
            return fail(b->ctx, TR_CK_ERR_SCHEMA, "array too large");
        n = (int32_t)total;
    } else {
        n = rd_i32(b);
        if (b->ctx->err_code != TR_CK_OK) return b->ctx->err_code;
        if (n < 0)
            return fail(b->ctx, TR_CK_ERR_SCHEMA, "negative sequence count");
        if (n > TR_TICK_MAX_ARRAY)
            return fail(b->ctx, TR_CK_ERR_SCHEMA, "sequence too large");
    }
    if (n > 0 && b->o < b->n) {
        /* Fast path: a uniform fixed-size element kind (every element the
         * same tag) is one bounds check and one advance, not a recursive
         * skip_value call per scalar. Anything else - a variable-length
         * first element, a differing tag, a short payload - falls through
         * to the per-element walk, which reports the same first error the
         * slow path always did. */
        int st = skip_stride(b->p[b->o]);
        if (st >= 0) {
            size_t step = (size_t)1 + (size_t)st;
            uint64_t need_n = (uint64_t)n * step;
            int32_t e;
            if (need_n <= (uint64_t)(b->n - b->o)) {
                for (e = 1; e < n; e++)
                    if (b->p[b->o + (size_t)e * step] != b->p[b->o])
                        break;
                if (e == n) {
                    b->o += (size_t)need_n;
                    return TR_CK_OK;
                }
            }
        }
    }
    for (i = 0; i < n; i++) {
        if (skip_value(b, depth + 1) != TR_CK_OK)
            return b->ctx->err_code;
    }
    return TR_CK_OK;
}

static int skip_value(bin_t *b, int depth)
{
    uint8_t kind;
    int32_t i;
    int32_t n;
    if (depth > TR_TICK_MAX_DEPTH)
        return fail(b->ctx, TR_CK_ERR_SCHEMA, "value nesting too deep");
    kind = rd_u8(b);
    if (b->ctx->err_code != TR_CK_OK) return b->ctx->err_code;
    switch (kind) {
    case TR_CK_KIND_NULL:
        return TR_CK_OK;
    case TR_CK_KIND_BOOL:
    case TR_CK_KIND_I8:
    case TR_CK_KIND_U8:
        (void)rd_u8(b);
        return b->ctx->err_code;
    case TR_CK_KIND_I16:
    case TR_CK_KIND_U16:
        (void)rd_u16(b);
        return b->ctx->err_code;
    case TR_CK_KIND_I32:
    case TR_CK_KIND_U32:
    case TR_CK_KIND_F32:
        (void)rd_u32(b);
        return b->ctx->err_code;
    case TR_CK_KIND_I64:
    case TR_CK_KIND_U64:
    case TR_CK_KIND_F64:
        (void)rd_u64(b);
        return b->ctx->err_code;
    case TR_CK_KIND_STRING:
        return skip_str_bytes(b);
    case TR_CK_KIND_ENUM:
        if (skip_str_bytes(b) != TR_CK_OK) return b->ctx->err_code;
        (void)rd_i32(b);
        return b->ctx->err_code;
    case TR_CK_KIND_GUID:
        if (!rd_raw(b, 16))
            return b->ctx->err_code;
        return TR_CK_OK;
    case TR_CK_KIND_DATETIME:
        (void)rd_i64(b);
        (void)rd_i32(b);
        return b->ctx->err_code;
    case TR_CK_KIND_POINT:
        (void)rd_i32(b);
        (void)rd_i32(b);
        return b->ctx->err_code;
    case TR_CK_KIND_POINT16:
        (void)rd_u16(b);
        (void)rd_u16(b);
        return b->ctx->err_code;
    case TR_CK_KIND_RECT:
        (void)rd_i32(b);
        (void)rd_i32(b);
        (void)rd_i32(b);
        (void)rd_i32(b);
        return b->ctx->err_code;
    case TR_CK_KIND_VEC2:
        (void)rd_u32(b);
        (void)rd_u32(b);
        return b->ctx->err_code;
    case TR_CK_KIND_VEC2D:
        (void)rd_u64(b);
        (void)rd_u64(b);
        return b->ctx->err_code;
    case TR_CK_KIND_COLOR:
        (void)rd_u8(b);
        (void)rd_u8(b);
        (void)rd_u8(b);
        (void)rd_u8(b);
        return b->ctx->err_code;
    case TR_CK_KIND_NULLABLE:
        return skip_value(b, depth + 1);
    case TR_CK_KIND_ARRAY:
    case TR_CK_KIND_LIST:
    case TR_CK_KIND_QUEUE:
    case TR_CK_KIND_HASHSET:
        return skip_seq(b, kind, depth);
    case TR_CK_KIND_DICT:
        if (skip_str_bytes(b) != TR_CK_OK) return b->ctx->err_code;
        n = rd_i32(b);
        if (b->ctx->err_code != TR_CK_OK) return b->ctx->err_code;
        if (n < 0)
            return fail(b->ctx, TR_CK_ERR_SCHEMA, "negative dict count");
        for (i = 0; i < n; i++) {
            if (skip_value(b, depth + 1) != TR_CK_OK) return b->ctx->err_code;
            if (skip_value(b, depth + 1) != TR_CK_OK) return b->ctx->err_code;
        }
        return TR_CK_OK;
    case TR_CK_KIND_TUPLE2:
        if (skip_str_bytes(b) != TR_CK_OK) return b->ctx->err_code;
        if (skip_value(b, depth + 1) != TR_CK_OK) return b->ctx->err_code;
        return skip_value(b, depth + 1);
    case TR_CK_KIND_OBJECT:
        if (skip_str_bytes(b) != TR_CK_OK) return b->ctx->err_code;
        n = rd_i32(b);
        if (b->ctx->err_code != TR_CK_OK) return b->ctx->err_code;
        if (n < 0)
            return fail(b->ctx, TR_CK_ERR_SCHEMA, "negative object field count");
        for (i = 0; i < n; i++) {
            if (skip_str_bytes(b) != TR_CK_OK) return b->ctx->err_code;
            if (skip_value(b, depth + 1) != TR_CK_OK) return b->ctx->err_code;
        }
        return TR_CK_OK;
    case TR_TICK_KIND_SLOT:
        (void)rd_u8(b);
        (void)rd_i32(b);
        return b->ctx->err_code;
    default:
        return fail(b->ctx, TR_CK_ERR_KIND, "cannot skip unknown kind %u", (unsigned)kind);
    }
}

static int8_t collections_pool_for_name(const char *name, int32_t nlen)
{
    if (nlen == 11 && memcmp(name, "Main.player", 11) == 0)
        return (int8_t)PACK_POOL_PLAYER;
    if (nlen == 8 && memcmp(name, "Main.npc", 8) == 0)
        return (int8_t)PACK_POOL_NPC;
    if (nlen == 15 && memcmp(name, "Main.projectile", 15) == 0)
        return (int8_t)PACK_POOL_PROJ;
    if (nlen == 9 && memcmp(name, "Main.item", 9) == 0)
        return (int8_t)PACK_POOL_ITEM;
    return (int8_t)PACK_POOL_NONE;
}

static void collections_index_reset(tr_tick_checkpoint_t *ck)
{
    int i;
    for (i = 0; i < 16; i++) {
        free(ck->col_slot_off[i]);
        free(ck->col_slot_len[i]);
        ck->col_slot_off[i] = NULL;
        ck->col_slot_len[i] = NULL;
        ck->col_nslots[i] = 0;
        ck->col_pool[i] = (int8_t)PACK_POOL_NONE;
        ck->col_plen_off[i] = 0;
        ck->col_payload_off[i] = 0;
        ck->col_payload_len[i] = 0;
    }
    ck->col_nfields = 0;
    ck->col_idx_ready = 0;
}

/* The slot scan in collections_index walks the whole collections payload
 * (tens of MB) on every replay of the same checkpoint. Under
 * TICK_VERIFY_CACHE the index persists as DIR/colidx-<section digest hex>;
 * the loader already verified those bytes against the manifest, so the
 * digest pins the index. Body, little endian after the 60-byte header: for
 * each pooled field in field order, i32 nslots then nslots x
 * (u64 off, u32 len). A corrupt or truncated file only costs the scan it
 * was built for. */
#define CK_COLIDX_HEADER 60u

static uint64_t colidx_fnv(const uint8_t *p, size_t n)
{
    uint64_t h = 1469598103934665603ull;
    size_t i;
    for (i = 0; i < n; i++) {
        h ^= p[i];
        h *= 1099511628211ull;
    }
    return h;
}

static int colidx_digest_set(const uint8_t digest[TR_CK_DIGEST_LEN])
{
    int i;
    for (i = 0; i < TR_CK_DIGEST_LEN; i++)
        if (digest[i]) return 1;
    return 0;
}

static uint32_t colidx_get_u32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8)
         | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint64_t colidx_get_u64(const uint8_t *p)
{
    return (uint64_t)colidx_get_u32(p) | ((uint64_t)colidx_get_u32(p + 4) << 32);
}

/* Body of DIR/colidx-<hex> when a valid index for DIGEST naming RETAIN_N
 * bytes and NFIELDS fields is there; NULL otherwise. */
static uint8_t *colidx_load(const uint8_t digest[TR_CK_DIGEST_LEN], size_t retain_n,
                            int32_t nfields, size_t *out_n)
{
    const char *dir = getenv("TICK_VERIFY_CACHE");
    char path[4200];
    char hex[2 * TR_CK_DIGEST_LEN + 1];
    uint8_t head[CK_COLIDX_HEADER];
    uint8_t *body;
    long fsz;
    size_t bn;
    FILE *f;
    int i;
    *out_n = 0;
    if (!dir || !dir[0] || !colidx_digest_set(digest))
        return NULL;
    for (i = 0; i < TR_CK_DIGEST_LEN; i++)
        snprintf(hex + 2 * i, 3, "%02x", digest[i]);
    if (snprintf(path, sizeof(path), "%s/colidx-%s", dir, hex) >= (int)sizeof(path))
        return NULL;
    f = fopen(path, "rb");
    if (!f)
        return NULL;
    body = NULL;
    if (fread(head, 1, sizeof(head), f) != sizeof(head))
        goto done;
    if (memcmp(head, "TRCI", 4) != 0 || head[4] != 1)
        goto done;
    if (memcmp(head + 8, digest, TR_CK_DIGEST_LEN) != 0)
        goto done;
    if (colidx_get_u64(head + 40) != (uint64_t)retain_n)
        goto done;
    if ((int32_t)colidx_get_u32(head + 48) != nfields)
        goto done;
    if (fseek(f, 0, SEEK_END) != 0 || (fsz = ftell(f)) < (long)sizeof(head))
        goto done;
    bn = (size_t)fsz - sizeof(head);
    if (fseek(f, (long)sizeof(head), SEEK_SET) != 0)
        goto done;
    body = (uint8_t *)malloc(bn ? bn : 1);
    if (!body)
        goto done;
    if (fread(body, 1, bn, f) != bn) {
        free(body);
        body = NULL;
        goto done;
    }
    if (colidx_get_u64(head + 52) != colidx_fnv(body, bn)) {
        free(body);
        body = NULL;
    }
    if (body)
        *out_n = bn;
done:
    fclose(f);
    return body;
}

/* Serialize the index just computed over PACK_RETAIN for DIGEST. */
static void colidx_store(const tr_tick_checkpoint_t *ck,
                         const uint8_t digest[TR_CK_DIGEST_LEN])
{
    const char *dir = getenv("TICK_VERIFY_CACHE");
    char path[4200];
    char hex[2 * TR_CK_DIGEST_LEN + 1];
    char tmp[4300];
    uint8_t head[CK_COLIDX_HEADER];
    uint8_t *body;
    size_t bn;
    int32_t i;
    FILE *f;
    if (!dir || !dir[0] || !colidx_digest_set(digest))
        return;
    bn = 0;
    for (i = 0; i < ck->col_nfields; i++) {
        if (ck->col_pool[i] == (int8_t)PACK_POOL_NONE) continue;
        bn += 4u + (size_t)ck->col_nslots[i] * 12u;
    }
    body = (uint8_t *)malloc(bn ? bn : 1);
    if (!body)
        return;
    {
        size_t o = 0;
        int32_t s;
        for (i = 0; i < ck->col_nfields; i++) {
            int32_t nslots;
            if (ck->col_pool[i] == (int8_t)PACK_POOL_NONE) continue;
            nslots = ck->col_nslots[i];
            body[o++] = (uint8_t)((uint32_t)nslots);
            body[o++] = (uint8_t)((uint32_t)nslots >> 8);
            body[o++] = (uint8_t)((uint32_t)nslots >> 16);
            body[o++] = (uint8_t)((uint32_t)nslots >> 24);
            for (s = 0; s < nslots; s++) {
                uint64_t off = (uint64_t)ck->col_slot_off[i][s];
                uint32_t len = (uint32_t)ck->col_slot_len[i][s];
                int k;
                for (k = 0; k < 8; k++)
                    body[o++] = (uint8_t)(off >> (8 * k));
                for (k = 0; k < 4; k++)
                    body[o++] = (uint8_t)(len >> (8 * k));
            }
        }
    }
    memset(head, 0, sizeof(head));
    memcpy(head, "TRCI", 4);
    head[4] = 1;
    memcpy(head + 8, digest, TR_CK_DIGEST_LEN);
    {
        int k;
        uint64_t v = (uint64_t)ck->pack_retain_n;
        for (k = 0; k < 8; k++)
            head[40 + k] = (uint8_t)(v >> (8 * k));
        v = (uint64_t)ck->col_nfields;
        for (k = 0; k < 4; k++)
            head[48 + k] = (uint8_t)(v >> (8 * k));
        v = colidx_fnv(body, bn);
        for (k = 0; k < 8; k++)
            head[52 + k] = (uint8_t)(v >> (8 * k));
    }
    for (i = 0; i < TR_CK_DIGEST_LEN; i++)
        snprintf(hex + 2 * i, 3, "%02x", digest[i]);
    if (snprintf(path, sizeof(path), "%s/colidx-%s", dir, hex) >= (int)sizeof(path)) {
        free(body);
        return;
    }
    snprintf(tmp, sizeof(tmp), "%s.%ld", path, (long)getpid());
    f = fopen(tmp, "wb");
    if (!f) {
        free(body);
        return;
    }
    if (fwrite(head, 1, sizeof(head), f) == sizeof(head)
        && (bn == 0 || fwrite(body, 1, bn, f) == bn))
        fclose(f);
    else {
        fclose(f);
        remove(tmp);
        free(body);
        return;
    }
    free(body);
    if (rename(tmp, path) != 0)
        remove(tmp);
}

static int collections_index(ck_ctx *ctx, tr_tick_checkpoint_t *ck,
                             const uint8_t digest[TR_CK_DIGEST_LEN])
{
    bin_t b;
    uint32_t magic;
    uint32_t ver;
    int32_t count;
    int32_t i;
    int rc = TR_CK_OK;
    uint8_t *cbuf = NULL;
    const uint8_t *cp = NULL;
    const uint8_t *ce = NULL;
    int cached = 0;
    collections_index_reset(ck);
    memset(&b, 0, sizeof(b));
    b.p = ck->pack_retain;
    b.n = ck->pack_retain_n;
    b.o = 0;
    b.ctx = ctx;
    magic = rd_u32(&b);
    ver = rd_u32(&b);
    count = rd_i32(&b);
    if (ctx->err_code != TR_CK_OK) return ctx->err_code;
    if (magic != TR_CK_SECTION_MAGIC || ver != 1 || count < 0 || count > 16)
        return fail(ctx, TR_CK_ERR_SCHEMA, "collections retain header");
    ck->col_nfields = count;
    {
        size_t cn = 0;
        cbuf = colidx_load(digest, ck->pack_retain_n, count, &cn);
        if (cbuf) {
            cp = cbuf;
            ce = cbuf + cn;
            cached = 1;
        }
    }
    for (i = 0; i < count; i++) {
        int32_t nlen;
        const uint8_t *np;
        int32_t plen;
        int8_t pool;
        nlen = rd_i32(&b);
        if (ctx->err_code != TR_CK_OK) goto done;
        if (nlen < 0) {
            rc = fail(ctx, TR_CK_ERR_SCHEMA, "collections field name");
            goto done;
        }
        np = rd_raw(&b, (size_t)nlen);
        if (nlen > 0 && !np) goto done;
        ck->col_plen_off[i] = b.o;
        plen = rd_i32(&b);
        if (ctx->err_code != TR_CK_OK) goto done;
        if (plen < 0) {
            rc = fail(ctx, TR_CK_ERR_SCHEMA, "collections payload");
            goto done;
        }
        ck->col_payload_off[i] = b.o;
        ck->col_payload_len[i] = (size_t)plen;
        pool = collections_pool_for_name((const char *)np, nlen);
        ck->col_pool[i] = pool;
        if (pool == PACK_POOL_NONE) {
            if (need(&b, (size_t)plen) != TR_CK_OK) goto done;
            b.o += (size_t)plen;
            continue;
        }
        {
            uint8_t akind;
            int32_t r;
            int32_t k;
            int32_t nslots;
            uint64_t total = 1;
            int32_t s;
            size_t payload_end = ck->col_payload_off[i] + (size_t)plen;
            akind = rd_u8(&b);
            if (ctx->err_code != TR_CK_OK) goto done;
            if (akind != TR_CK_KIND_ARRAY) {
                rc = fail(ctx, TR_CK_ERR_SCHEMA, "collections entity field is not array");
                goto done;
            }
            if (skip_str_bytes(&b) != TR_CK_OK) goto done;
            r = rd_i32(&b);
            if (ctx->err_code != TR_CK_OK) goto done;
            if (r < 1 || r > 8) {
                rc = fail(ctx, TR_CK_ERR_SCHEMA, "collections array rank");
                goto done;
            }
            for (k = 0; k < r; k++) {
                int32_t L = rd_i32(&b);
                if (ctx->err_code != TR_CK_OK) goto done;
                if (L < 0) {
                    rc = fail(ctx, TR_CK_ERR_SCHEMA, "collections array length");
                    goto done;
                }
                if (L != 0 && total > (uint64_t)TR_TICK_MAX_ARRAY / (uint64_t)L) {
                    rc = fail(ctx, TR_CK_ERR_SCHEMA, "collections array overflow");
                    goto done;
                }
                total *= (uint64_t)L;
            }
            if (total > (uint64_t)TR_TICK_MAX_ARRAY) {
                rc = fail(ctx, TR_CK_ERR_SCHEMA, "collections array too large");
                goto done;
            }
            nslots = (int32_t)total;
            ck->col_nslots[i] = nslots;
            if (nslots > 0) {
                ck->col_slot_off[i] = (size_t *)malloc((size_t)nslots * sizeof(size_t));
                ck->col_slot_len[i] = (size_t *)malloc((size_t)nslots * sizeof(size_t));
                if (!ck->col_slot_off[i] || !ck->col_slot_len[i]) {
                    rc = fail(ctx, TR_CK_ERR_ARENA, "collections slot index alloc");
                    goto done;
                }
            }
            if (cached) {
                /* The digest pinned these bytes, so the scan below would
                 * replay work the stored index already did. */
                if ((size_t)(ce - cp) >= 4u && colidx_get_u32(cp) == (uint32_t)nslots) {
                    cp += 4;
                    for (s = 0; s < nslots; s++) {
                        uint64_t off;
                        uint32_t len;
                        if ((size_t)(ce - cp) < 12u)
                            goto stale;
                        off = colidx_get_u64(cp);
                        len = colidx_get_u32(cp + 8);
                        cp += 12;
                        if (off < (uint64_t)ck->col_payload_off[i]
                            || off > (uint64_t)payload_end
                            || (uint64_t)len > (uint64_t)(payload_end - (size_t)off))
                            goto stale;
                        ck->col_slot_off[i][s] = (size_t)off;
                        ck->col_slot_len[i][s] = (size_t)len;
                    }
                    b.o = payload_end;
                    continue;
                }
stale:
                cached = 0; /* fall back to scanning the rest */
            }
            for (s = 0; s < nslots; s++) {
                size_t start = b.o;
                if (skip_value(&b, 0) != TR_CK_OK) goto done;
                ck->col_slot_off[i][s] = start;
                ck->col_slot_len[i][s] = b.o - start;
            }
            if (b.o != payload_end) {
                rc = fail(ctx, TR_CK_ERR_SCHEMA, "collections array payload mismatch");
                goto done;
            }
        }
    }
    if (b.o != ck->pack_retain_n) {
        rc = fail(ctx, TR_CK_ERR_SCHEMA, "collections retain trailing bytes");
        goto done;
    }
    ck->col_idx_ready = 1;
    if (!cached)
        colidx_store(ck, digest);
done:
    free(cbuf);
    return rc;
}

static int collections_retain_init(ck_ctx *ctx, tr_tick_checkpoint_t *ck,
                                   const tr_ck_section_t *sec)
{
    size_t cap;
    if (!sec || !sec->bytes || sec->size == 0)
        return fail(ctx, TR_CK_ERR_ARG, "collections packed bytes missing");
    cap = sec->size + (size_t)32 * 1024u * 1024u;
    free(ck->pack_retain);
    if (g_col_adopt && g_col_adopt_n == sec->size) {
        /* read_file_zst kept the decompressed payload for us: adopt it
         * instead of copying the section a second time. */
        ck->pack_retain = g_col_adopt;
        ck->pack_retain_cap = g_col_adopt_cap;
        g_col_adopt = NULL;
    } else {
        ck->pack_retain = (uint8_t *)malloc(cap);
        if (!ck->pack_retain)
            return fail(ctx, TR_CK_ERR_ARENA, "collections retain alloc");
        buf_huge(ck->pack_retain, cap);
        memcpy(ck->pack_retain, sec->bytes, sec->size);
    }
    ck->pack_retain_n = sec->size;
    ck->pack_retain_n = sec->size;
    ck->pack_retain_cap = cap;
    if (ck->pack_scratch_n < (size_t)4 * 1024u * 1024u) {
        free(ck->pack_scratch);
        ck->pack_scratch_n = (size_t)4 * 1024u * 1024u;
        ck->pack_scratch = (uint8_t *)malloc(ck->pack_scratch_n);
        if (!ck->pack_scratch)
            return fail(ctx, TR_CK_ERR_ARENA, "collections splice scratch alloc");
    }
    if (collections_index(ctx, ck, sec->digest) != TR_CK_OK) {
        ck->pack_retain_ready = 0;
        g_col_bounds.valid = 0;
        return ctx->err_code;
    }
    ck->pack_retain_ready = 1;
    /* The section bytes unpack_section walks are byte-identical to the
     * retain pack: hand the boundary index to the parallel decode. */
    g_col_bounds.valid = 1;
    g_col_bounds.base = sec->bytes;
    g_col_bounds.base_n = sec->size;
    g_col_bounds.ck = ck;
    return TR_CK_OK;
}

static int collections_grow(ck_ctx *ctx, tr_tick_checkpoint_t *ck, size_t need)
{
    uint8_t *p;
    size_t cap;
    if (need <= ck->pack_retain_cap)
        return TR_CK_OK;
    cap = ck->pack_retain_cap;
    if (cap < (size_t)64 * 1024u * 1024u)
        cap = (size_t)64 * 1024u * 1024u;
    while (cap < need) {
        if (cap > (SIZE_MAX / 2u))
            return fail(ctx, TR_CK_ERR_ARENA, "collections retain overflow");
        cap *= 2u;
    }
    p = (uint8_t *)realloc(ck->pack_retain, cap);
    if (!p)
        return fail(ctx, TR_CK_ERR_ARENA, "collections retain realloc");
    ck->pack_retain = p;
    ck->pack_retain_cap = cap;
    return TR_CK_OK;
}

static int collections_splice_slot(ck_ctx *ctx, tr_tick_checkpoint_t *ck,
                                   int32_t field, int32_t slot,
                                   const uint8_t *bytes, size_t n)
{
    size_t at;
    size_t old_n;
    size_t tail;
    int64_t delta;
    int32_t i;
    int32_t s;
    if (field < 0 || field >= ck->col_nfields)
        return fail(ctx, TR_CK_ERR_ARG, "splice field");
    if (slot < 0 || slot >= ck->col_nslots[field])
        return fail(ctx, TR_CK_ERR_ARG, "splice slot");
    at = ck->col_slot_off[field][slot];
    old_n = ck->col_slot_len[field][slot];
    delta = (int64_t)n - (int64_t)old_n;
    ck->col_splice_any = 1;
    ck->col_digest_valid = 0;
    if (at < ck->col_splice_min_off)
        ck->col_splice_min_off = at;
    if (delta > 0) {
        col_before_shift();
        if (collections_grow(ctx, ck, ck->pack_retain_n + (size_t)delta) != TR_CK_OK)
            return ctx->err_code;
    }
    if (delta != 0) {
        col_before_shift();
        ck->col_splice_shifted = 1;
        ck->col_sha_ready_n = 0;
        tail = ck->pack_retain_n - (at + old_n);
        memmove(ck->pack_retain + at + n, ck->pack_retain + at + old_n, tail);
        ck->pack_retain_n = (size_t)((int64_t)ck->pack_retain_n + delta);
        ck->col_payload_len[field] = (size_t)((int64_t)ck->col_payload_len[field] + delta);
        if (ck->col_payload_len[field] > (size_t)INT32_MAX)
            return fail(ctx, TR_CK_ERR_SCHEMA, "collections field too large");
        poke_i32(ck->pack_retain + ck->col_plen_off[field],
                 (int32_t)ck->col_payload_len[field]);
        ck->col_slot_len[field][slot] = n;
        for (s = slot + 1; s < ck->col_nslots[field]; s++)
            ck->col_slot_off[field][s] = (size_t)((int64_t)ck->col_slot_off[field][s] + delta);
        for (i = field + 1; i < ck->col_nfields; i++) {
            ck->col_plen_off[i] = (size_t)((int64_t)ck->col_plen_off[i] + delta);
            ck->col_payload_off[i] = (size_t)((int64_t)ck->col_payload_off[i] + delta);
            for (s = 0; s < ck->col_nslots[i]; s++)
                ck->col_slot_off[i][s] = (size_t)((int64_t)ck->col_slot_off[i][s] + delta);
        }
    } else {
        ck->col_slot_len[field][slot] = n;
    }
    if (n)
        memcpy(ck->pack_retain + at, bytes, n);
    if (ck->log_slot_touched[field])
        ck->log_slot_touched[field][slot] = 1;
    return TR_CK_OK;
}

static const uint8_t *pool_dirty(const tr_tick_checkpoint_t *ck, int8_t pool,
                                 int32_t *n_out)
{
    if (pool == PACK_POOL_PLAYER) {
        *n_out = (int32_t)sizeof(ck->player_slot_dirty);
        return ck->player_slot_dirty;
    }
    if (pool == PACK_POOL_NPC) {
        *n_out = (int32_t)sizeof(ck->npc_slot_dirty);
        return ck->npc_slot_dirty;
    }
    if (pool == PACK_POOL_PROJ) {
        *n_out = (int32_t)sizeof(ck->proj_slot_dirty);
        return ck->proj_slot_dirty;
    }
    if (pool == PACK_POOL_ITEM) {
        *n_out = (int32_t)sizeof(ck->item_slot_dirty);
        return ck->item_slot_dirty;
    }
    *n_out = 0;
    return NULL;
}

static tr_ck_value_t *pool_objects(tr_tick_checkpoint_t *ck, int8_t pool,
                                   int32_t *n_out)
{
    if (pool == PACK_POOL_PLAYER) {
        *n_out = ck->players.count;
        return ck->players.objects;
    }
    if (pool == PACK_POOL_NPC) {
        *n_out = ck->npcs.count;
        return ck->npcs.objects;
    }
    if (pool == PACK_POOL_PROJ) {
        *n_out = ck->projectiles.count;
        return ck->projectiles.objects;
    }
    if (pool == PACK_POOL_ITEM) {
        *n_out = ck->items.count;
        return ck->items.objects;
    }
    *n_out = 0;
    return NULL;
}

static int collections_replace_payload(ck_ctx *ctx, tr_tick_checkpoint_t *ck,
                                       int32_t field, const uint8_t *bytes, size_t n)
{
    size_t at;
    size_t old_n;
    size_t tail;
    int64_t delta;
    int32_t i;
    int32_t s;
    if (field < 0 || field >= ck->col_nfields)
        return fail(ctx, TR_CK_ERR_ARG, "replace field");
    at = ck->col_payload_off[field];
    old_n = ck->col_payload_len[field];
    delta = (int64_t)n - (int64_t)old_n;
    ck->col_splice_any = 1;
    ck->col_digest_valid = 0;
    if (at < ck->col_splice_min_off)
        ck->col_splice_min_off = at;
    if (delta > 0) {
        col_before_shift();
        if (collections_grow(ctx, ck, ck->pack_retain_n + (size_t)delta) != TR_CK_OK)
            return ctx->err_code;
    }
    if (delta != 0) {
        col_before_shift();
        ck->col_splice_shifted = 1;
        ck->col_sha_ready_n = 0;
        tail = ck->pack_retain_n - (at + old_n);
        memmove(ck->pack_retain + at + n, ck->pack_retain + at + old_n, tail);
        ck->pack_retain_n = (size_t)((int64_t)ck->pack_retain_n + delta);
        ck->col_payload_len[field] = n;
        if (n > (size_t)INT32_MAX)
            return fail(ctx, TR_CK_ERR_SCHEMA, "collections field too large");
        poke_i32(ck->pack_retain + ck->col_plen_off[field], (int32_t)n);
        for (s = 0; s < ck->col_nslots[field]; s++) {
            if (ck->col_slot_off[field][s] > at)
                ck->col_slot_off[field][s] =
                    (size_t)((int64_t)ck->col_slot_off[field][s] + delta);
        }
        for (i = field + 1; i < ck->col_nfields; i++) {
            ck->col_plen_off[i] = (size_t)((int64_t)ck->col_plen_off[i] + delta);
            ck->col_payload_off[i] = (size_t)((int64_t)ck->col_payload_off[i] + delta);
            for (s = 0; s < ck->col_nslots[i]; s++)
                ck->col_slot_off[i][s] =
                    (size_t)((int64_t)ck->col_slot_off[i][s] + delta);
        }
    } else {
        ck->col_payload_len[field] = n;
    }
    if (n)
        memcpy(ck->pack_retain + at, bytes, n);
    return TR_CK_OK;
}

static int collections_field_always_repack(int32_t f)
{
    const char *n = tr_tick_packed_name(3, f);
    if (!n)
        return 0;
    /* NewDust / NewDustPerfect / splash write Main.dust[6000] in the
     * checkpoint tree with no sim fingerprint. Gore.NewGore can do the
     * same on the dummy gore slot. */
    return strcmp(n, "Main.dust") == 0 || strcmp(n, "Main.gore") == 0;
}

static int collections_field_repack(const tr_tick_checkpoint_t *ck, int32_t f)
{
    if (collections_field_always_repack(f))
        return 1;
    return f >= 0 && f < 64 && ((ck->col_sticky_repack >> f) & 1u) != 0;
}

/* Mark collections field NAME for repack at every later store. The index is
 * the schema's (tr_tick_packed_name), not ck->col_nfields: that stays 0
 * until the first store builds the retained pack, and a touch before it
 * (a tombstone sign at tick 1109 of a tape whose first store is its final
 * digest) must not be lost. */
void tr_tick_collections_touch(tr_tick_checkpoint_t *ck, const char *name)
{
    int32_t f;
    if (!ck || !name)
        return;
    for (f = 0; f < 64; f++) {
        const char *n = tr_tick_packed_name(3, f);
        if (!n)
            return;
        if (n && strcmp(n, name) == 0) {
            ck->col_sticky_repack |= (uint64_t)1u << f;
            return;
        }
    }
}

/* pre(ud, f, slot, &n): bytes encode_value would write for collections
 * field f (slot -1: the whole field) or pool slot, already encoded by the
 * caller; NULL to encode here. */
typedef const uint8_t *(*col_pre_fn)(void *ud, int32_t f, int32_t slot, size_t *n);

/* The dirty slots [0, n) of pool field f, in slot order. Slots whose
 * size is unchanged are spliced in place one by one. When any size
 * changes, the bytes from the first dirty slot on are rebuilt in one pass
 * (one copy of the tail instead of one memmove of it per slot: the first
 * store after load can resize all 256 player slots of a 260 MB buffer). */
/* Encode memo for the splice: the first dirty slot's encoding plus its
 * whoAmI window offset. A dirty slot whose tree equals the reference tree
 * but for whoAmI (twineq_value) reuses the reference bytes with its own
 * index patched into the window, skipping a full re-encode (a final digest
 * re-encodes every player slot, and on many fixtures all 256 trees are
 * identical but for whoAmI). */
typedef struct {
    int on;                 /* armed: bytes/woff/ref valid */
    int32_t ref;            /* reference slot index */
    uint8_t *bytes;         /* reference encoding */
    size_t len;             /* its byte count */
    size_t woff;            /* whoAmI window offset in bytes */
} splice_memo_t;

static int twineq_value(const tr_ck_value_t *a, const tr_ck_value_t *b, int root);
static int twineq_whoami(const tr_ck_value_t *obj, int32_t *out);

/* Copy the reference encoding into dst with the slot's own index patched
 * into the whoAmI window (dst has room for m->len bytes). */
static void splice_memo_patch(const splice_memo_t *m, int32_t slot, uint8_t *dst)
{
    memcpy(dst, m->bytes, m->len);
    dst[m->woff] = (uint8_t)slot;
    dst[m->woff + 1] = (uint8_t)((uint32_t)slot >> 8);
    dst[m->woff + 2] = (uint8_t)((uint32_t)slot >> 16);
    dst[m->woff + 3] = (uint8_t)((uint32_t)slot >> 24);
}

/* Parallel slot encoding for collections_splice_pool: each thread encodes
 * its share of the dirty slots into its own buffer (encode_value reads the
 * tree only). A final digest after a run re-encodes every player slot (all
 * 256 change: releaseUseItem), about 240 MB. */
typedef struct {
    const tr_ck_value_t *objs;
    const int32_t *slots;
    int32_t a, b;
    uint8_t *buf;
    size_t cap, n;
    size_t *off, *len;
    const splice_memo_t *memo;
    int rc;
} par_enc_t;

static void *par_enc_thread(void *vp)
{
    par_enc_t *t = (par_enc_t *)vp;
    char err[256];
    ck_ctx c;
    int32_t i;
    memset(&c, 0, sizeof(c));
    c.err = err;
    c.err_cap = sizeof(err);
    t->rc = TR_CK_OK;
    for (i = t->a; i < t->b; i++) {
        /* Memo hit: the slot's tree equals the reference tree but for
         * whoAmI (which must read the slot's own index); reuse the
         * reference bytes with this slot's index patched in. */
        if (t->memo->on && t->slots[i] != t->memo->ref) {
            int32_t w = -1;
            if (twineq_whoami(&t->objs[t->slots[i]], &w) && w == t->slots[i]
                && twineq_value(&t->objs[t->slots[i]], &t->objs[t->memo->ref], 1)) {
                for (;;) {
                    if (t->buf && t->cap - t->n >= t->memo->len)
                        break;
                    {
                        size_t cap = t->cap ? t->cap * 2 : (size_t)8 << 20;
                        uint8_t *q = (uint8_t *)realloc(t->buf, cap);
                        if (!q) {
                            t->rc = TR_CK_ERR_ARENA;
                            return NULL;
                        }
                        t->buf = q;
                        t->cap = cap;
                    }
                }
                splice_memo_patch(t->memo, t->slots[i], t->buf + t->n);
                t->off[i] = t->n;
                t->len[i] = t->memo->len;
                t->n += t->memo->len;
                continue;
            }
        }
        for (;;) {
            bout_t enc;
            memset(&enc, 0, sizeof(enc));
            enc.p = t->buf ? t->buf + t->n : NULL;
            enc.n = t->buf ? t->cap - t->n : 0;
            enc.ctx = &c;
            c.err_code = TR_CK_OK;
            if (encode_value(&enc, &t->objs[t->slots[i]]) == TR_CK_OK) {
                t->off[i] = t->n;
                t->len[i] = enc.o;
                t->n += enc.o;
                break;
            }
            if (c.err_code != TR_CK_ERR_ARENA) {
                t->rc = c.err_code ? c.err_code : TR_CK_ERR_SCHEMA;
                return NULL;
            }
            {
                size_t cap = t->cap ? t->cap * 2 : (size_t)8 << 20;
                uint8_t *q = (uint8_t *)realloc(t->buf, cap);
                if (!q) {
                    t->rc = TR_CK_ERR_ARENA;
                    return NULL;
                }
                t->buf = q;
                t->cap = cap;
            }
        }
    }
    return NULL;
}

/* Encode V into *buf (grown as needed); *len gets the byte count. */
static int crosscheck_encode(ck_ctx *ctx, uint8_t **buf, size_t *cap,
                             const tr_ck_value_t *v, size_t *len);

/* Exact tree equality for the splice's encode memo: 1 when A and B are
 * guaranteed to encode to identical bytes (encode_value is a pure function
 * of the tree). WHEN_ROOT skips the root object's "whoAmI" field in both
 * trees; the caller patches each side's own value into the reused bytes.
 * Dict and hashset pairs are compared in insertion order: equal order
 * implies equal key-sorted bytes, a different order just misses the memo. */
static int twineq_str(const char *a, int32_t alen, const char *b, int32_t blen)
{
    if (alen != blen) return 0;
    if (alen <= 0) return 1;
    return !a || !b ? a == b : memcmp(a, b, (size_t)alen) == 0;
}

static int twineq_value(const tr_ck_value_t *a, const tr_ck_value_t *b, int root)
{
    int32_t i;
    if (a == b) return 1;
    if (!a || !b || a->kind != b->kind) return 0;
    switch (a->kind) {
    case TR_CK_KIND_NULL:
        return 1;
    case TR_CK_KIND_BOOL: return a->b == b->b;
    case TR_CK_KIND_I8: return a->i8v == b->i8v;
    case TR_CK_KIND_U8: return a->u8v == b->u8v;
    case TR_CK_KIND_I16: return a->u.i16 == b->u.i16;
    case TR_CK_KIND_U16: return a->u.u16 == b->u.u16;
    case TR_CK_KIND_I32: return a->u.i32 == b->u.i32;
    case TR_CK_KIND_U32: return a->u.u32 == b->u.u32;
    case TR_CK_KIND_I64: return a->u.i64 == b->u.i64;
    case TR_CK_KIND_U64: return a->u.u64 == b->u.u64;
    case TR_CK_KIND_F32: return bits_u32(a->u.f32) == bits_u32(b->u.f32);
    case TR_CK_KIND_F64: return bits_u64(a->u.f64) == bits_u64(b->u.f64);
    case TR_CK_KIND_STRING:
        return twineq_str(a->u.str.ptr, a->u.str.len, b->u.str.ptr, b->u.str.len);
    case TR_CK_KIND_ENUM:
        return a->u.enumv.raw == b->u.enumv.raw
            && twineq_str(a->u.enumv.type_name, a->u.enumv.type_len,
                          b->u.enumv.type_name, b->u.enumv.type_len);
    case TR_CK_KIND_GUID:
        return memcmp(a->u.guid, b->u.guid, 16) == 0;
    case TR_CK_KIND_DATETIME:
        return a->u.datetime.ticks == b->u.datetime.ticks
            && a->u.datetime.kind == b->u.datetime.kind;
    case TR_CK_KIND_POINT:
        return a->u.point.x == b->u.point.x && a->u.point.y == b->u.point.y;
    case TR_CK_KIND_POINT16:
        return a->u.point16.x == b->u.point16.x && a->u.point16.y == b->u.point16.y;
    case TR_CK_KIND_RECT:
        return a->u.rect.x == b->u.rect.x && a->u.rect.y == b->u.rect.y
            && a->u.rect.w == b->u.rect.w && a->u.rect.h == b->u.rect.h;
    case TR_CK_KIND_VEC2:
        return bits_u32(a->u.vec2.x) == bits_u32(b->u.vec2.x)
            && bits_u32(a->u.vec2.y) == bits_u32(b->u.vec2.y);
    case TR_CK_KIND_VEC2D:
        return bits_u64(a->u.vec2d.x) == bits_u64(b->u.vec2d.x)
            && bits_u64(a->u.vec2d.y) == bits_u64(b->u.vec2d.y);
    case TR_CK_KIND_COLOR:
        return memcmp(a->u.guid, b->u.guid, 4) == 0;
    case TR_CK_KIND_NULLABLE:
        if (!a->u.inner || !b->u.inner) return a->u.inner == b->u.inner;
        return twineq_value(a->u.inner, b->u.inner, 0);
    case TR_CK_KIND_ARRAY:
    case TR_CK_KIND_LIST:
    case TR_CK_KIND_QUEUE:
    case TR_CK_KIND_HASHSET:
        if (a->n != b->n) return 0;
        if (!twineq_str(a->u.seq.type_name, a->u.seq.type_len,
                        b->u.seq.type_name, b->u.seq.type_len))
            return 0;
        if (a->kind == TR_CK_KIND_ARRAY) {
            if (a->u.seq.rank != b->u.seq.rank) return 0;
            for (i = 0; i < a->u.seq.rank; i++)
                if (a->u.seq.lengths[i] != b->u.seq.lengths[i]) return 0;
        }
        for (i = 0; i < a->n; i++)
            if (!twineq_value(&a->u.seq.items[i], &b->u.seq.items[i], 0)) return 0;
        return 1;
    case TR_CK_KIND_DICT:
        if (a->n != b->n) return 0;
        if (!twineq_str(a->u.dict.type_name, a->u.dict.type_len,
                        b->u.dict.type_name, b->u.dict.type_len))
            return 0;
        for (i = 0; i < a->n; i++) {
            if (!twineq_value(&a->u.dict.keys[i], &b->u.dict.keys[i], 0)) return 0;
            if (!twineq_value(&a->u.dict.vals[i], &b->u.dict.vals[i], 0)) return 0;
        }
        return 1;
    case TR_CK_KIND_TUPLE2:
        if (!twineq_str(a->u.seq.type_name, a->u.seq.type_len,
                        b->u.seq.type_name, b->u.seq.type_len))
            return 0;
        for (i = 0; i < 2; i++)
            if (!twineq_value(&a->u.seq.items[i], &b->u.seq.items[i], 0)) return 0;
        return 1;
    case TR_CK_KIND_OBJECT: {
        int32_t skip = -1;
        if (a->n != b->n) return 0;
        if (!twineq_str(a->u.object.type_name, a->u.object.type_len,
                        b->u.object.type_name, b->u.object.type_len))
            return 0;
        if (root) {
            /* Same schema on both sides (the names are interned), so the
             * skip index is the same in both trees. */
            for (i = 0; i < a->n; i++)
                if (a->u.object.names[i]
                    && strcmp(a->u.object.names[i], "whoAmI") == 0) { skip = i; break; }
            if (skip < 0
                || skip >= b->n
                || !b->u.object.names[skip]
                || strcmp(b->u.object.names[skip], "whoAmI") != 0)
                return 0;
        }
        for (i = 0; i < a->n; i++) {
            if (i == skip) continue;
            if (a->u.object.names[i] != b->u.object.names[i]
                && !twineq_str(a->u.object.names[i],
                               a->u.object.names[i] ? (int32_t)strlen(a->u.object.names[i]) : 0,
                               b->u.object.names[i],
                               b->u.object.names[i] ? (int32_t)strlen(b->u.object.names[i]) : 0))
                return 0;
            if (!twineq_value(&a->u.object.fields[i], &b->u.object.fields[i], 0)) return 0;
        }
        return 1;
    }
    case TR_TICK_KIND_SLOT:
        return a->u8v == b->u8v && a->u.i32 == b->u.i32;
    default:
        return 0;
    }
}

/* The root's whoAmI i32 of OBJ, or 0 when the field is missing (the caller
 * then refuses the memo for that slot). */
static int twineq_whoami(const tr_ck_value_t *obj, int32_t *out)
{
    int32_t i;
    if (obj->kind != TR_CK_KIND_OBJECT) return 0;
    for (i = 0; i < obj->n; i++) {
        if (obj->u.object.names[i] && strcmp(obj->u.object.names[i], "whoAmI") == 0) {
            if (obj->u.object.fields[i].kind != TR_CK_KIND_I32) return 0;
            *out = obj->u.object.fields[i].u.i32;
            return 1;
        }
    }
    return 0;
}

/* Locate the whoAmI window in a player slot's encoding: re-encode the tree
 * with whoAmI XORed by a sentinel (every byte differs, so the diff is one
 * 4-byte span) and require that span to read as the slot's own index in the
 * original bytes and as the sentinel in the re-encoding. Returns the window
 * start, or -1 when the shape does not match (the memo then stays off). */
static int player_twin_calibrate(ck_ctx *ctx, const tr_ck_value_t *obj, int32_t slot,
                                 const uint8_t *enc, size_t enc_n,
                                 uint8_t **scratch, size_t *scratch_cap)
{
    tr_ck_value_t *v = (tr_ck_value_t *)obj;
    tr_ck_value_t *fw = NULL;
    size_t pn = 0, k, ds = (size_t)-1, de = 0;
    int32_t i, own = -1, sent;
    int spans = 0, rc;
    for (i = 0; i < v->n; i++) {
        if (v->u.object.names[i] && strcmp(v->u.object.names[i], "whoAmI") == 0) {
            own = i;
            break;
        }
    }
    if (own < 0 || v->u.object.fields[own].kind != TR_CK_KIND_I32)
        return -1;
    fw = &v->u.object.fields[own];
    if (fw->u.i32 != slot)
        return -1;
    sent = (int32_t)((uint32_t)slot ^ 0x3a3a3a3au);
    fw->u.i32 = sent;
    rc = crosscheck_encode(ctx, scratch, scratch_cap, v, &pn);
    fw->u.i32 = slot;
    if (rc != TR_CK_OK || pn != enc_n)
        return -1;
    for (k = 0; k < pn; k++) {
        if (enc[k] != (*scratch)[k]) {
            if (ds == (size_t)-1) { ds = k; spans = 1; }
            else if (k > de + 1) spans++;
            de = k;
        }
    }
    if (spans != 1 || de - ds != 3 || ds + 4 > pn)
        return -1;
    if ((int32_t)((uint32_t)enc[ds] | ((uint32_t)enc[ds + 1] << 8)
                  | ((uint32_t)enc[ds + 2] << 16) | ((uint32_t)enc[ds + 3] << 24)) != slot)
        return -1;
    if ((int32_t)((uint32_t)(*scratch)[ds] | ((uint32_t)(*scratch)[ds + 1] << 8)
                  | ((uint32_t)(*scratch)[ds + 2] << 16)
                  | ((uint32_t)(*scratch)[ds + 3] << 24)) != sent)
        return -1;
    return (int)ds;
}

static int collections_splice_pool(ck_ctx *ctx, tr_tick_checkpoint_t *ck, int32_t f,
                                   const uint8_t *dirty, int32_t n, const tr_ck_value_t *objs,
                                   col_pre_fn pre, void *ud)
{
    par_enc_t pt[16];
    int32_t npt = 0;
    int32_t *pslot = NULL;
    size_t *poff = NULL, *plen = NULL;
    int32_t *powner = NULL;
    int32_t *slots = NULL;
    const uint8_t **ptr = NULL;
    size_t *off = NULL;
    size_t *len = NULL;
    uint8_t *stage = NULL;
    size_t stage_n = 0;
    size_t stage_cap = 0;
    splice_memo_t memo = {0};
    uint8_t *tmp = NULL;
    int32_t nd = 0;
    int32_t i;
    int32_t s;
    int changed = 0;
    int rc = TR_CK_OK;
    int64_t total = 0;
    if (g_encmemo_on < 0)
        g_encmemo_on = getenv("TICK_ENC_MEMO") != NULL;
    /* Still-pending lazy player slots keep their raw bytes: their tree
     * never existed, so the retained bytes are the live state and no
     * re-encode is needed (the tape harness raw-patches them in place). */
    uint8_t *eff = NULL;
    const uint8_t *eff_dirty = dirty;
    if (objs == ck->players.objects && ck->players.lazy_pending) {
        eff = (uint8_t *)malloc((size_t)n);
        if (!eff)
            return fail(ctx, TR_CK_ERR_ARENA, "collections splice eff alloc");
        memcpy(eff, dirty, (size_t)n);
        for (s = 0; s < n; s++)
            if (eff[s] && ck->players.lazy_pending[s])
                eff[s] = 0;
        eff_dirty = eff;
    }
    dirty = eff_dirty;
    for (s = 0; s < n; s++)
        nd += dirty[s] ? 1 : 0;
    if (nd == 0) {
        free(eff);
        return TR_CK_OK;
    }
    if (objs == ck->players.objects && g_slotdiff_on && g_slotdiff_raw) {
        int32_t ndirty = 0;
        for (s = 0; s < n; s++)
            ndirty += dirty[s] ? 1 : 0;
        fprintf(stderr, "SLOTDIFF splice: %d of %d player slots dirty\n", (int)ndirty, (int)n);
        for (s = 0; s < n; s++)
            if (dirty[s]) slotdiff_check(ck, s);
    }
    memset(pt, 0, sizeof(pt));
    slots = (int32_t *)malloc((size_t)nd * sizeof(*slots));
    ptr = (const uint8_t **)malloc((size_t)nd * sizeof(*ptr));
    off = (size_t *)malloc((size_t)nd * sizeof(*off));
    len = (size_t *)malloc((size_t)nd * sizeof(*len));
    if (!slots || !ptr || !off || !len) {
        rc = fail(ctx, TR_CK_ERR_ARENA, "collections splice list alloc");
        goto done;
    }
    nd = 0;
    for (s = 0; s < n; s++)
        if (dirty[s])
            slots[nd++] = s;
    /* A dirty still-shared slot encodes from the aliased prototype tree,
     * whose whoAmI is the prototype's, so its rebuilt retained bytes would
     * carry the wrong index. Materialize every dirty still-shared slot
     * before any encode. */
    if (objs == ck->players.objects && ck->players.shared) {
        for (i = 0; i < nd; i++) {
            if (!ck->players.shared[slots[i]])
                continue;
            if (tr_tick_player_pool_materialize(ck, slots[i]) != TR_CK_OK) {
                rc = fail(ctx, TR_CK_ERR_ARENA, "collections splice leader materialize");
                goto done;
            }
        }
    }
    /* Arm the encode memo: encode the first dirty slot once and calibrate
     * its whoAmI window; slots whose tree is equal but for whoAmI reuse the
     * bytes with their own index patched in. Any failure leaves the memo
     * off (every slot encodes in full). */
    memo.ref = -1;
    if (objs == ck->players.objects && nd >= 4) {
        uint8_t *mbytes = NULL;
        size_t mcap = 0, mlen = 0;
        uint8_t *cal = NULL;
        size_t cal_cap = 0;
        int w = -1;
        if (crosscheck_encode(ctx, &mbytes, &mcap, &objs[slots[0]], &mlen) == TR_CK_OK)
            w = player_twin_calibrate(ctx, &objs[slots[0]], slots[0], mbytes, mlen,
                                      &cal, &cal_cap);
        free(cal);
        if (w >= 0 && mlen > (size_t)w + 4) {
            memo.on = 1;
            memo.ref = slots[0];
            memo.bytes = mbytes;
            memo.len = mlen;
            memo.woff = (size_t)w;
        } else {
            ctx->err_code = TR_CK_OK;
            if (ctx->err && ctx->err_cap)
                ctx->err[0] = 0;
            free(mbytes);
        }
    }
    if (!pre && nd >= 16 && !getenv("TICK_SPLICE_SERIAL")) {
        /* Encode the dirty slots on threads first; the loop below takes
         * them as precomputed bytes. */
        int32_t k = 0, t;
        pslot = (int32_t *)malloc((size_t)nd * sizeof(*pslot));
        poff = (size_t *)malloc((size_t)nd * sizeof(*poff));
        plen = (size_t *)malloc((size_t)nd * sizeof(*plen));
        powner = (int32_t *)malloc((size_t)nd * sizeof(*powner));
        if (pslot && poff && plen && powner) {
            pthread_t th[16];
            for (s = 0; s < n; s++)
                if (dirty[s])
                    pslot[k++] = s;
            npt = nd / 8 < 16 ? nd / 8 : 16;
            if (npt < 2)
                npt = 2;
            /* Under slot.sh or the tick_tape batch fork server the machine
             * is already full of replay jobs; the spliced bytes are the same
             * for any thread count (TICK_SPLICE_SERIAL proves the serial
             * path), so two threads each. */
            if (npt > 2 && (getenv("LUMINITE_SLOT") || getenv("LUMINITE_BATCH")))
                npt = 2;
            for (t = 0; t < npt; t++) {
                memset(&pt[t], 0, sizeof(pt[t]));
                pt[t].objs = objs;
                pt[t].slots = pslot;
                pt[t].a = (int32_t)((int64_t)nd * t / npt);
                pt[t].b = (int32_t)((int64_t)nd * (t + 1) / npt);
                pt[t].off = poff;
                pt[t].len = plen;
                pt[t].memo = &memo;
                for (k = pt[t].a; k < pt[t].b; k++)
                    powner[k] = t;
            }
            for (t = 1; t < npt; t++)
                if (pthread_create(&th[t], NULL, par_enc_thread, &pt[t]) != 0)
                    par_enc_thread(&pt[t]), th[t] = 0;
            par_enc_thread(&pt[0]);
            for (t = 1; t < npt; t++)
                if (th[t])
                    pthread_join(th[t], NULL);
            for (t = 0; t < npt; t++)
                if (pt[t].rc != TR_CK_OK) {
                    npt = -1; /* fall back to the serial encode */
                    break;
                }
        } else
            npt = 0;
    }
    nd = 0;
    for (s = 0; s < n; s++) {
        const uint8_t *pb;
        size_t pn = 0;
        if (!dirty[s])
            continue;
        slots[nd] = s;
        pb = pre ? pre(ud, f, s, &pn) : NULL;
        if (pb) {
            ptr[nd] = pb;
            len[nd] = pn;
        } else if (npt > 0) {
            ptr[nd] = pt[powner[nd]].buf + poff[nd];
            len[nd] = plen[nd];
        } else if (memo.on && s != memo.ref) {
            /* Memo hit (same test as par_enc_thread): reuse the reference
             * bytes with this slot's index patched into the whoAmI window. */
            int32_t w = -1;
            if (twineq_whoami(&objs[s], &w) && w == s
                && twineq_value(&objs[s], &objs[memo.ref], 1)) {
                for (;;) {
                    if (stage && stage_cap - stage_n >= memo.len)
                        break;
                    {
                        size_t cap = stage_cap ? stage_cap * 2 : (size_t)4 << 20;
                        uint8_t *q = (uint8_t *)realloc(stage, cap);
                        if (!q) {
                            rc = fail(ctx, TR_CK_ERR_ARENA, "collections splice stage alloc");
                            goto done;
                        }
                        stage = q;
                        stage_cap = cap;
                    }
                }
                splice_memo_patch(&memo, s, stage + stage_n);
                ptr[nd] = NULL;
                off[nd] = stage_n;
                len[nd] = memo.len;
                stage_n += memo.len;
            } else
                goto serial_encode;
        } else {
serial_encode:
            /* Encode at the end of the staging buffer, growing it. */
            for (;;) {
                bout_t enc;
                memset(&enc, 0, sizeof(enc));
                enc.p = stage ? stage + stage_n : NULL;
                enc.n = stage ? stage_cap - stage_n : 0;
                enc.ctx = ctx;
                if (encode_value(&enc, &objs[s]) == TR_CK_OK) {
                    ptr[nd] = NULL;
                    off[nd] = stage_n;
                    len[nd] = enc.o;
                    stage_n += enc.o;
                    break;
                }
                if (ctx->err_code != TR_CK_ERR_ARENA) {
                    rc = ctx->err_code;
                    goto done;
                }
                /* Out of staging room: grow and encode the slot again. */
                ctx->err_code = TR_CK_OK;
                if (ctx->err && ctx->err_cap)
                    ctx->err[0] = 0;
                {
                    size_t cap = stage_cap ? stage_cap * 2 : (size_t)4 << 20;
                    uint8_t *q = (uint8_t *)realloc(stage, cap);
                    if (!q) {
                        rc = fail(ctx, TR_CK_ERR_ARENA, "collections splice stage alloc");
                        goto done;
                    }
                    stage = q;
                    stage_cap = cap;
                }
            }
        }
        if (len[nd] != ck->col_slot_len[f][s])
            changed = 1;
        total += (int64_t)len[nd] - (int64_t)ck->col_slot_len[f][s];
        nd++;
    }
    if (g_encmemo_on && objs == ck->players.objects && nd > 1) {
        /* TEMP instrumentation: are all dirty players' encodings equal but
         * for the whoAmI i32 (a 1-4 byte diff inside one 4-byte window
         * whose LE i32 reads as each slot's own index)? */
        int32_t ai = -1;
        size_t alen = 0;
        const uint8_t *abytes = NULL;
        size_t woff = (size_t)-1;
        int32_t twins = 0, mism = 0, idn = 0;
        for (i = 0; i < nd; i++) {
            const uint8_t *b = ptr[i] ? ptr[i] : stage + off[i];
            if (ai < 0 || (ai == 0 && len[i] != alen && i + 1 < nd)) {
                ai = i;
                abytes = b;
                alen = len[i];
                continue;
            }
            if (len[i] != alen) { mism++; continue; }
            {
                size_t k, ds = (size_t)-1, de = 0;
                int spans = 0;
                for (k = 0; k < alen; k++) {
                    if (abytes[k] != b[k]) {
                        if (ds == (size_t)-1) { ds = k; spans = 1; }
                        else if (k > de) spans++;
                        de = k;
                    }
                }
                if (ds == (size_t)-1) { idn++; continue; }
                if (spans == 1) {
                    /* the differing span must sit inside one 4-byte window
                     * whose i32 is each slot's own index */
                    size_t wlo = de >= 3 ? de - 3 : 0;
                    size_t whi = ds;
                    size_t w;
                    int ok = 0;
                    for (w = wlo; w <= whi; w++) {
                        int32_t va = (int32_t)((uint32_t)abytes[w]
                            | ((uint32_t)abytes[w + 1] << 8)
                            | ((uint32_t)abytes[w + 2] << 16)
                            | ((uint32_t)abytes[w + 3] << 24));
                        int32_t vb = (int32_t)((uint32_t)b[w]
                            | ((uint32_t)b[w + 1] << 8)
                            | ((uint32_t)b[w + 2] << 16)
                            | ((uint32_t)b[w + 3] << 24));
                        if (va == slots[ai] && vb == slots[i]) {
                            if (woff == (size_t)-1) woff = w;
                            ok = woff == w && (int32_t)((uint32_t)b[woff]
                                  | ((uint32_t)b[woff + 1] << 8)
                                  | ((uint32_t)b[woff + 2] << 16)
                                  | ((uint32_t)b[woff + 3] << 24)) == slots[i];
                            break;
                        }
                    }
                    if (ok) { twins++; continue; }
                }
                mism++;
            }
        }
        fprintf(stderr, "ENCMEMO nd=%d twins=%d ident=%d mism=%d woff=%d\n",
                (int)nd, (int)twins, (int)idn, (int)mism,
                woff == (size_t)-1 ? -1 : (int)woff);
    }
    if (!changed) {
        for (i = 0; i < nd; i++) {
            if (collections_splice_slot(ctx, ck, f, slots[i], ptr[i] ? ptr[i] : stage + off[i],
                                        len[i]) != TR_CK_OK) {
                rc = ctx->err_code;
                goto done;
            }
            tprof_count(TPROF_SLOTS_SPLICED, 1);
        }
        goto done;
    }
    {
        size_t at0 = ck->col_slot_off[f][slots[0]];
        size_t end = ck->pack_retain_n;
        size_t tail_n = (size_t)((int64_t)(end - at0) + total);
        size_t pos = at0;
        size_t o = 0;
        int64_t cum = 0;
        int32_t di = 0;
        tmp = (uint8_t *)malloc(tail_n ? tail_n : 1);
        if (!tmp) {
            rc = fail(ctx, TR_CK_ERR_ARENA, "collections splice rebuild alloc");
            goto done;
        }
        for (i = 0; i < nd; i++) {
            size_t at = ck->col_slot_off[f][slots[i]];
            memcpy(tmp + o, ck->pack_retain + pos, at - pos);
            o += at - pos;
            if (len[i])
                memcpy(tmp + o, ptr[i] ? ptr[i] : stage + off[i], len[i]);
            o += len[i];
            pos = at + ck->col_slot_len[f][slots[i]];
        }
        memcpy(tmp + o, ck->pack_retain + pos, end - pos);
        o += end - pos;
        if (o != tail_n) {
            rc = fail(ctx, TR_CK_ERR_SCHEMA, "collections splice rebuild size");
            goto done;
        }
        ck->col_splice_any = 1;
        ck->col_digest_valid = 0;
        if (at0 < ck->col_splice_min_off)
            ck->col_splice_min_off = at0;
        col_before_shift();
        if (total > 0
            && collections_grow(ctx, ck, ck->pack_retain_n + (size_t)total) != TR_CK_OK) {
            rc = ctx->err_code;
            goto done;
        }
        ck->col_splice_shifted = 1;
        ck->col_sha_ready_n = 0;
        memcpy(ck->pack_retain + at0, tmp, tail_n);
        ck->pack_retain_n = at0 + tail_n;
        for (s = slots[0]; s < ck->col_nslots[f]; s++) {
            ck->col_slot_off[f][s] = (size_t)((int64_t)ck->col_slot_off[f][s] + cum);
            if (di < nd && slots[di] == s) {
                cum += (int64_t)len[di] - (int64_t)ck->col_slot_len[f][s];
                ck->col_slot_len[f][s] = len[di];
                if (ck->log_slot_touched[f])
                    ck->log_slot_touched[f][s] = 1;
                tprof_count(TPROF_SLOTS_SPLICED, 1);
                di++;
            }
        }
        ck->col_payload_len[f] = (size_t)((int64_t)ck->col_payload_len[f] + total);
        if (ck->col_payload_len[f] > (size_t)INT32_MAX) {
            rc = fail(ctx, TR_CK_ERR_SCHEMA, "collections field too large");
            goto done;
        }
        poke_i32(ck->pack_retain + ck->col_plen_off[f], (int32_t)ck->col_payload_len[f]);
        for (i = f + 1; i < ck->col_nfields; i++) {
            ck->col_plen_off[i] = (size_t)((int64_t)ck->col_plen_off[i] + total);
            ck->col_payload_off[i] = (size_t)((int64_t)ck->col_payload_off[i] + total);
            for (s = 0; s < ck->col_nslots[i]; s++)
                ck->col_slot_off[i][s] = (size_t)((int64_t)ck->col_slot_off[i][s] + total);
        }
    }
    /* The splice baked the trees into the pack bytes, so the in-place edit
     * flag has done its job (a failed splice leaves it set and retries). */
    if (rc == TR_CK_OK && nd > 0 && slots && objs == ck->players.objects)
        for (i = 0; i < nd; i++)
            ck->player_tree_edited[slots[i]] = 0;
done:
    {
        int32_t t;
        for (t = 0; t < 16; t++)
            free(pt[t].buf);
    }
    free(eff);
    free(memo.bytes);
    free(pslot);
    free(poff);
    free(plen);
    free(powner);
    free(tmp);
    free(stage);
    free(slots);
    free(ptr);
    free(off);
    free(len);
    return rc;
}

static int crosscheck_encode(ck_ctx *ctx, uint8_t **buf, size_t *cap,
                             const tr_ck_value_t *v, size_t *len)
{
    for (;;) {
        bout_t enc;
        memset(&enc, 0, sizeof(enc));
        enc.p = *buf;
        enc.n = *buf ? *cap : 0;
        enc.ctx = ctx;
        if (encode_value(&enc, v) == TR_CK_OK) {
            *len = enc.o;
            return TR_CK_OK;
        }
        if (ctx->err_code != TR_CK_ERR_ARENA)
            return ctx->err_code;
        ctx->err_code = TR_CK_OK;
        if (ctx->err && ctx->err_cap)
            ctx->err[0] = 0;
        {
            size_t ncap = *cap ? *cap * 2 : (size_t)4 << 20;
            uint8_t *q = (uint8_t *)realloc(*buf, ncap);
            if (!q)
                return fail(ctx, TR_CK_ERR_ARENA, "encode scratch alloc");
            *buf = q;
            *cap = ncap;
        }
    }
}

static int collections_splice_dirty(ck_ctx *ctx, tr_tick_checkpoint_t *ck, col_pre_fn pre,
                                    void *ud)
{
    int32_t f;
    tr_ck_section_t *sec;
    if (!ck->pack_retain_ready || !ck->col_idx_ready)
        return fail(ctx, TR_CK_ERR_ARG, "collections retain not ready");
    ck->col_splice_any = 0;
    ck->col_splice_shifted = 0;
    ck->col_splice_min_off = (size_t)-1;
    sec = &ck->bin_section[3];
    for (f = 0; f < ck->col_nfields; f++) {
        int8_t pool = ck->col_pool[f];
        const uint8_t *dirty;
        int32_t dirty_n = 0;
        tr_ck_value_t *objs;
        int32_t obj_n = 0;
        int32_t n;
        if (pool == PACK_POOL_NONE) {
            const uint8_t *pb;
            size_t pn = 0;
            if (!collections_field_repack(ck, f))
                continue;
            if (f >= sec->field_count)
                return fail(ctx, TR_CK_ERR_SCHEMA, "collections field missing");
            pb = pre ? pre(ud, f, -1, &pn) : NULL;
            if (pb) {
                if (collections_replace_payload(ctx, ck, f, pb, pn) != TR_CK_OK)
                    return ctx->err_code;
                tprof_count(TPROF_SLOTS_SPLICED, 1);
                continue;
            }
            /* The scratch grows to the field: a touched Main.chest (one
             * placed chest) encodes past the initial 4 MiB, and a failed
             * splice used to drop the whole retained pack. */
            if (crosscheck_encode(ctx, &ck->pack_scratch, &ck->pack_scratch_n,
                                  &sec->fields[f].value, &pn) != TR_CK_OK)
                return ctx->err_code;
            if (collections_replace_payload(ctx, ck, f, ck->pack_scratch, pn) != TR_CK_OK)
                return ctx->err_code;
            tprof_count(TPROF_SLOTS_SPLICED, 1);
            continue;
        }
        dirty = pool_dirty(ck, pool, &dirty_n);
        objs = pool_objects(ck, pool, &obj_n);
        if (!dirty || !objs)
            continue;
        n = ck->col_nslots[f];
        if (n > dirty_n) n = dirty_n;
        if (n > obj_n) n = obj_n;
        if (collections_splice_pool(ctx, ck, f, dirty, n, objs, pre, ud) != TR_CK_OK)
            return ctx->err_code;
    }
    memset(ck->player_slot_dirty, 0, sizeof(ck->player_slot_dirty));
    memset(ck->npc_slot_dirty, 0, sizeof(ck->npc_slot_dirty));
    memset(ck->proj_slot_dirty, 0, sizeof(ck->proj_slot_dirty));
    memset(ck->item_slot_dirty, 0, sizeof(ck->item_slot_dirty));
    return TR_CK_OK;
}

int tr_tick_checkpoint_collections_changed(const tr_tick_checkpoint_t *ck)
{
    return ck && ck->col_splice_any;
}

int tr_tick_checkpoint_hash_collections(tr_tick_checkpoint_t *ck,
                                        uint8_t digest[TR_CK_DIGEST_LEN])
{
    size_t n;

    if (!ck || !digest)
        return TR_CK_ERR_ARG;
    if (!ck->pack_retain_ready) {
        /* prepare_digest fell back to hashing the section from the tree. */
        memcpy(digest, ck->section_digest[TR_TICK_SEC_COLLECTIONS], TR_CK_DIGEST_LEN);
        return TR_CK_OK;
    }
    if (!ck->pack_retain)
        return TR_CK_ERR_ARG;
    n = ck->pack_retain_n;
    if (ck->col_digest_valid && !ck->col_splice_any) {
        memcpy(digest, ck->col_digest, TR_CK_DIGEST_LEN);
        return TR_CK_OK;
    }
    tprof_begin(TPROF_DIGEST_HASH);
    tr_ck_sha256(ck->pack_retain, n, digest);
    tprof_end(TPROF_DIGEST_HASH);
    memcpy(ck->col_digest, digest, TR_CK_DIGEST_LEN);
    ck->col_digest_valid = 1;
    return TR_CK_OK;
}

int tr_tick_checkpoint_finish_root(tr_tick_checkpoint_t *ck,
                                   const uint8_t col_digest[TR_CK_DIGEST_LEN])
{
    int i;
    uint8_t root_cat[TR_CK_SECTION_COUNT * TR_CK_DIGEST_LEN];
    tr_ck_section_t *sec;

    if (!ck || !col_digest)
        return TR_CK_ERR_ARG;
    memcpy(ck->section_digest[TR_TICK_SEC_COLLECTIONS], col_digest, TR_CK_DIGEST_LEN);
    tr_ck_hex32(col_digest, ck->section_hex[TR_TICK_SEC_COLLECTIONS]);
    sec = &ck->bin_section[TR_TICK_SEC_COLLECTIONS - 2];
    memcpy(sec->digest, col_digest, TR_CK_DIGEST_LEN);
    tr_ck_hex32(col_digest, sec->digest_hex);
    if (ck->pack_retain) {
        sec->bytes = ck->pack_retain;
        sec->size = ck->pack_retain_n;
    }
    for (i = 0; i < TR_CK_SECTION_COUNT; i++)
        memcpy(root_cat + (size_t)i * (size_t)TR_CK_DIGEST_LEN,
               ck->section_digest[i], TR_CK_DIGEST_LEN);
    tr_ck_sha256(root_cat, sizeof(root_cat), ck->root);
    tr_ck_hex32(ck->root, ck->root_hex);
    return TR_CK_OK;
}

static int prepare_digest(tr_tick_checkpoint_t *ck, tr_ck_arena_t *arena,
                          char *err, size_t err_cap, int hash_sections,
                          col_pre_fn pre, void *pre_ud)
{
    int i;
    uint8_t got[TR_CK_DIGEST_LEN];
    char local_err[256];
    uint8_t *cat = NULL;

    if (!ck || !arena)
        return TR_CK_ERR_ARG;
    if (!err) {
        err = local_err;
        err_cap = sizeof(local_err);
    }
    if (err_cap)
        err[0] = 0;

    if (ck->world_owned && ck->chunks && ck->chunk_count > 0
        && ck->world.tile_type) {
        size_t cat_n = (size_t)ck->chunk_count * (size_t)TR_CK_DIGEST_LEN;
        cat = ck->chunk_digest_cat;
        if (!cat) {
            cat = (uint8_t *)malloc(cat_n);
            if (!cat) {
                if (err_cap)
                    snprintf(err, err_cap, "tile digest scratch alloc failed");
                return TR_CK_ERR_ARENA;
            }
            memset(cat, 0, cat_n);
            ck->chunk_digest_cat = cat;
            if (ck->chunk_dirty && ck->chunk_count > 0) {
                memset(ck->chunk_dirty, 1, (size_t)ck->chunk_count);
                ck->chunk_dirty_any = 1;
            }
        }
        tprof_begin(TPROF_DIGEST_TILES);
        if (tr_tick_checkpoint_refresh_dirty_tiles(ck) != TR_CK_OK) {
            tprof_end(TPROF_DIGEST_TILES);
            if (err_cap)
                snprintf(err, err_cap, "tile chunk size mismatch");
            return TR_CK_ERR_CHUNK;
        }
        if (hash_sections) {
            tr_ck_sha256(cat, cat_n, got);
            memcpy(ck->section_digest[TR_TICK_SEC_TILES], got, TR_CK_DIGEST_LEN);
            tr_ck_hex32(got, ck->section_hex[TR_TICK_SEC_TILES]);
        }
        tprof_end(TPROF_DIGEST_TILES);
    }

    tprof_begin(TPROF_DIGEST_SECTIONS);
    for (i = 0; i < TR_TICK_BIN_SECTION_COUNT; i++) {
        int sec_id = i + 2;
        tr_ck_section_t *sec = &ck->bin_section[i];
        if ((ck->loaded_mask & TR_TICK_MASK_BIT(sec_id)) == 0)
            continue;
        if (sec_id == TR_TICK_SEC_COLLECTIONS && sec->bytes && sec->size) {
            ck_ctx pctx;
            int rc_pack;
            memset(&pctx, 0, sizeof(pctx));
            pctx.arena = arena;
            pctx.err = err;
            pctx.err_cap = err_cap;
            tprof_begin(TPROF_DIGEST_PACK);
            rc_pack = TR_CK_OK;
            if (!ck->pack_retain_ready) {
                tprof_begin(TPROF_RETAIN_INIT);
                rc_pack = collections_retain_init(&pctx, ck, sec);
                tprof_end(TPROF_RETAIN_INIT);
            }
            if (rc_pack == TR_CK_OK)
                rc_pack = collections_splice_dirty(&pctx, ck, pre, pre_ud);
            tprof_end(TPROF_DIGEST_PACK);
            if (rc_pack == TR_CK_OK) {
                sec->bytes = ck->pack_retain;
                sec->size = ck->pack_retain_n;
                continue;
            }
            /* Fall back to hashing the section from the tree. The retained
             * pack is now stale: hash_collections and the tick_tape hasher
             * must not use it (pack_retain_ready = 0), and digest_check
             * reports why the splice failed. */
            ck->pack_retain_ready = 0;
            ck->col_idx_ready = 0;
            snprintf(ck->col_fallback_err, sizeof(ck->col_fallback_err), "%.159s",
                     (err && err_cap && err[0]) ? err : "collections splice failed");
            if (err && err_cap)
                err[0] = 0;
        }
        if (!hash_sections)
            continue;
        if (tr_tick_section_sha256(sec, arena, got, err, err_cap) != TR_CK_OK) {
            tprof_end(TPROF_DIGEST_SECTIONS);
            return TR_CK_ERR_HASH;
        }
        memcpy(ck->section_digest[sec_id], got, TR_CK_DIGEST_LEN);
        tr_ck_hex32(got, ck->section_hex[sec_id]);
        memcpy(sec->digest, got, TR_CK_DIGEST_LEN);
        tr_ck_hex32(got, sec->digest_hex);
    }
    tprof_end(TPROF_DIGEST_SECTIONS);
    return TR_CK_OK;
}

int tr_tick_checkpoint_prepare_digest(tr_tick_checkpoint_t *ck,
                                      tr_ck_arena_t *arena,
                                      char *err,
                                      size_t err_cap)
{
    return prepare_digest(ck, arena, err, err_cap, 1, NULL, NULL);
}

int tr_tick_checkpoint_prepare_statelog(tr_tick_checkpoint_t *ck,
                                        tr_ck_arena_t *arena,
                                        char *err,
                                        size_t err_cap)
{
    return prepare_digest(ck, arena, err, err_cap, 0, NULL, NULL);
}


/* digest_check: after prepare_digest, compare the incremental digest
 * inputs with a full recompute from the live state, to catch a writer that
 * changes checkpoint state without marking it dirty (a collections field
 * never touched, a pool slot whose fingerprint missed the change, a tile
 * write without tr_tick_mark_tile_dirty). Collections: every non-pool field
 * and every pool slot is encoded from the tree and compared with the
 * retained pack. Tiles: every chunk is re-hashed and compared with the
 * cached chunk digest (the cache is left corrected). Returns TR_CK_OK or
 * TR_CK_ERR_HASH with the first stale field, slot or chunk in err. */
int tr_tick_checkpoint_digest_check(tr_tick_checkpoint_t *ck, char *err, size_t err_cap)
{
    ck_ctx ctx;
    uint8_t *buf = NULL;
    size_t cap = 0;
    size_t len = 0;
    int32_t f;
    int rc = TR_CK_OK;
    tr_ck_section_t *sec;

    if (!ck)
        return TR_CK_ERR_ARG;
    memset(&ctx, 0, sizeof(ctx));
    ctx.err = err;
    ctx.err_cap = err_cap;
    if (err && err_cap)
        err[0] = 0;
    if (ck->col_fallback_err[0]) {
        rc = fail(&ctx, TR_CK_ERR_HASH,
                  "collections retained pack dropped (full-section fallback): %s",
                  ck->col_fallback_err);
        ck->col_fallback_err[0] = 0;
        return rc;
    }
    if (ck->pack_retain_ready && ck->col_idx_ready) {
        sec = &ck->bin_section[3];
        for (f = 0; f < ck->col_nfields && rc == TR_CK_OK; f++) {
            const char *name = tr_tick_packed_name(3, f);
            int8_t pool = ck->col_pool[f];
            if (pool == PACK_POOL_NONE) {
                if (f >= sec->field_count)
                    break;
                rc = crosscheck_encode(&ctx, &buf, &cap, &sec->fields[f].value, &len);
                if (rc != TR_CK_OK)
                    break;
                if (len != ck->col_payload_len[f]
                    || memcmp(buf, ck->pack_retain + ck->col_payload_off[f], len) != 0) {
                    rc = fail(&ctx, TR_CK_ERR_HASH,
                              "collections %s: retained pack is stale (%zu bytes retained, %zu live); "
                              "a writer did not call tr_tick_collections_touch",
                              name ? name : "?", ck->col_payload_len[f], len);
                }
            } else {
                int32_t obj_n = 0;
                int32_t sl;
                tr_ck_value_t *objs = pool_objects(ck, pool, &obj_n);
                int32_t n = ck->col_nslots[f] < obj_n ? ck->col_nslots[f] : obj_n;
                /* Shared-tree crosscheck state: the prototype's encoding
                 * plus its whoAmI window offset, computed once. */
                uint8_t *cal = NULL;
                size_t cal_cap = 0;
                size_t woff = (size_t)-1;
                size_t proto_len = 0;
                int32_t proto = (pool == PACK_POOL_PLAYER) ? ck->players.lazy_proto : -1;
                int proto_enc = 0;
                for (sl = 0; objs && sl < n; sl++) {
                    /* A still-pending lazy player slot has no tree: its
                     * retained bytes ARE the live state (nothing bound or
                     * stored it), so the tree crosscheck does not apply. */
                    if (pool == PACK_POOL_PLAYER && ck->players.lazy_pending
                        && ck->players.lazy_pending[sl])
                        continue;
                    if (pool == PACK_POOL_PLAYER && ck->players.shared
                        && ck->players.shared[sl]) {
                        /* A still-shared slot aliases the prototype's tree
                         * (its whoAmI is the prototype's), so encoding the
                         * slot's tree directly would read the wrong index.
                         * Crosscheck against the prototype's encoding with
                         * only the whoAmI window replaced by the slot's own
                         * raw index, and never materialize here: the
                         * prototype's tree evolves with the sim, so a late
                         * clone would bake the wrong state into idle
                         * twins' trees. */
                        size_t sl_len = ck->col_slot_len[f][sl];
                        const uint8_t *sl_bytes =
                            ck->pack_retain + ck->col_slot_off[f][sl];
                        if (!proto_enc) {
                            if (proto < 0 || proto >= obj_n) {
                                rc = fail(&ctx, TR_CK_ERR_HASH,
                                          "collections %s[%d]: shared slot has no prototype",
                                          name ? name : "?", (int)sl);
                                break;
                            }
                            rc = crosscheck_encode(&ctx, &buf, &cap, &objs[proto],
                                                   &len);
                            if (rc != TR_CK_OK)
                                break;
                            woff = (size_t)player_twin_calibrate(&ctx, &objs[proto],
                                                                 proto, buf, len,
                                                                 &cal, &cal_cap);
                            if (woff == (size_t)-1) {
                                rc = fail(&ctx, TR_CK_ERR_HASH,
                                          "collections %s[%d]: shared slot whoAmI window not calibratable",
                                          name ? name : "?", (int)sl);
                                break;
                            }
                            proto_len = len;
                            proto_enc = 1;
                        }
                        if (sl_len != proto_len
                            || (size_t)woff + 4 > sl_len
                            || memcmp(buf, sl_bytes, woff) != 0
                            || memcmp(buf + woff + 4, sl_bytes + woff + 4,
                                      sl_len - woff - 4) != 0
                            || tr_tick_player_pool_who_raw(ck, sl)
                                   != (int32_t)((uint32_t)sl_bytes[woff]
                                                | ((uint32_t)sl_bytes[woff + 1] << 8)
                                                | ((uint32_t)sl_bytes[woff + 2] << 16)
                                                | ((uint32_t)sl_bytes[woff + 3] << 24))) {
                            rc = fail(&ctx, TR_CK_ERR_HASH,
                                      "collections %s[%d]: retained slot is stale; its change did not mark the slot dirty",
                                      name ? name : "?", (int)sl);
                            break;
                        }
                        continue;
                    }
                    rc = crosscheck_encode(&ctx, &buf, &cap, &objs[sl], &len);
                    if (rc != TR_CK_OK)
                        break;
                    if (len != ck->col_slot_len[f][sl]
                        || memcmp(buf, ck->pack_retain + ck->col_slot_off[f][sl], len) != 0) {
                        rc = fail(&ctx, TR_CK_ERR_HASH,
                                  "collections %s[%d]: retained slot is stale; its change did not mark the slot dirty",
                                  name ? name : "?", (int)sl);
                        break;
                    }
                }
                free(cal);
            }
        }
    }
    free(buf);
    if (rc != TR_CK_OK)
        return rc;
    if (ck->world_owned && ck->chunks && ck->chunk_count > 0 && ck->chunk_digest_cat
        && ck->chunk_dirty) {
        size_t cat_n = (size_t)ck->chunk_count * (size_t)TR_CK_DIGEST_LEN;
        uint8_t *old = (uint8_t *)malloc(cat_n);
        int32_t i;
        if (!old)
            return fail(&ctx, TR_CK_ERR_ARENA, "digest_check tile scratch alloc");
        memcpy(old, ck->chunk_digest_cat, cat_n);
        memset(ck->chunk_dirty, 1, (size_t)ck->chunk_count);
        ck->chunk_dirty_any = 1;
        if (tr_tick_checkpoint_refresh_dirty_tiles(ck) != TR_CK_OK) {
            free(old);
            return fail(&ctx, TR_CK_ERR_CHUNK, "digest_check tile refresh failed");
        }
        for (i = 0; i < ck->chunk_count; i++) {
            if (memcmp(old + (size_t)i * TR_CK_DIGEST_LEN,
                       ck->chunk_digest_cat + (size_t)i * TR_CK_DIGEST_LEN, TR_CK_DIGEST_LEN) != 0) {
                rc = fail(&ctx, TR_CK_ERR_HASH,
                          "tiles chunk %d at %d,%d: cached digest is stale; a tile write skipped tr_tick_mark_tile_dirty",
                          (int)i, (int)ck->chunks[i].x, (int)ck->chunks[i].y);
                break;
            }
        }
        free(old);
    }
    return rc;
}

int tr_tick_checkpoint_recompute_root(tr_tick_checkpoint_t *ck,
                                      tr_ck_arena_t *arena,
                                      char *err,
                                      size_t err_cap)
{
    uint8_t col[TR_CK_DIGEST_LEN];
    int rc = tr_tick_checkpoint_prepare_digest(ck, arena, err, err_cap);
    if (rc != TR_CK_OK)
        return rc;
    rc = tr_tick_checkpoint_hash_collections(ck, col);
    if (rc != TR_CK_OK) {
        if (err && err_cap)
            snprintf(err, err_cap, "collections sha256 failed");
        return rc;
    }
    return tr_tick_checkpoint_finish_root(ck, col);
}

/* ---- State log (LSL1) -------------------------------------------------
 * Same stream format as LuminiteStateLog.cs; see tick_checkpoint.h. Keys
 * are visited in a fixed order every capture; slot i of that order keeps
 * the previous bytes, so no key lookup is needed after the first capture. */

enum {
    SL_OP_TICK = 1,
    SL_OP_ENTRY = 2,
    SL_OP_CHUNK = 3,
    SL_OP_END = 4,
    SL_OP_TEXT = 5,
    SL_FLAG_FULL = 1,
    SL_MERGE_GAP = 8
};

/* A capture is a list of units, each a contiguous run of keys in visit
 * order (one schema field, a block of pool slots, one collections field,
 * a block of tile chunks). The first capture runs them in order and
 * records each unit's first key and key count; later captures run them on
 * a thread pool, each unit into its own buffer, and write the buffers in
 * unit order, so the stream is byte-identical to a sequential capture.
 * Large values (a field over SL_SPLIT_BYTES, the dust array, a player
 * object) are encoded as parts on the pool first: the header, then
 * child ranges, which concatenate to encode_value's bytes. */
enum {
    SL_U_FIELD = 0,
    SL_U_POOL = 1,
    SL_U_COL = 2,
    SL_U_TILES = 3,
    /* Slots [s0, s1) of a collections pool kept as packed bytes (dust,
     * gore, chest, sign), through the slot table log->col_off[f]. */
    SL_U_COLP = 4,
    SL_POOL_BLOCK = 2048,
    SL_TILE_BLOCK = 128,
    SL_SPLIT_BYTES = 64 * 1024,
    SL_SPLIT_PARTS = 16,
    SL_TIME_EVERY = 32
};

typedef struct {
    uint8_t *p;
    size_t n;
    size_t cap;
} sl_buf_t;

/* Children [a, b) of a sequence or object value, encoded. */
typedef struct {
    const tr_ck_value_t *v;
    int32_t a;
    int32_t b;
    int whole;
    int ok;
    sl_buf_t buf;
    /* End offset in buf of each child a..b-1. */
    uint32_t *ends;
    int32_t ends_cap;
} sl_part_t;

/* A pool slot's value as of its last encoding: an object node and its
 * field nodes, when every field is a pointer-free scalar. Equal nodes
 * encode to equal bytes, so the slot is unchanged without encoding. */
typedef struct {
    tr_ck_value_t node;
    tr_ck_value_t *fields;
    int32_t cap;
    int valid;
} sl_shadow_t;

typedef struct {
    uint8_t kind;
    uint8_t head;
    int8_t sec;
    int32_t f;
    int32_t s0;
    int32_t s1;
    int32_t pool_n;
    int32_t k0;
    int32_t nk;
    /* Split FIELD units: parts [part0, part0 + nparts) of log->parts. */
    int32_t part0;
    int32_t nparts;
    /* POOL units: one per slot s0..s1-1. */
    sl_shadow_t *shadow;
    sl_buf_t out;
    int32_t changed;
    int64_t entries;
    int64_t chunks;
    int64_t bytes_raw;
    int failed;
    double cost;
    char err[256];
} sl_unit_t;

/* One thread's scratch: encoder output, one chunk of tile records, the
 * byte ranges of one changed key. */
typedef struct {
    tr_tick_statelog_t *log;
    uint8_t *scratch;
    size_t scratch_cap;
    uint8_t *tiles;
    size_t *ranges;
    size_t ranges_cap;
} sl_worker_t;

typedef struct {
    tr_tick_statelog_t *log;
    tr_tick_checkpoint_t *ck;
    sl_unit_t *u;
    sl_worker_t *w;
    int32_t ki;
} sl_ctx;

/* A value prepare_statelog splices into the collections bytes: field f,
 * slot (-1 for a whole always-repacked field), its parts. */
typedef struct {
    int32_t f;
    int32_t slot;
    int32_t part0;
    int32_t nparts;
    sl_buf_t bytes;
    int ok;
    int used;
} sl_pre_t;

typedef void (*sl_task_fn)(tr_tick_statelog_t *log, sl_worker_t *w, int32_t i);

struct tr_tick_statelog {
    FILE *state;
    FILE *events;
    char dir[4096];
    int first;
    int32_t nkeys;
    uint8_t **prev;
    size_t *prev_n;
    int32_t nchunks;
    uint8_t (*chunk_digest)[TR_CK_DIGEST_LEN];
    uint8_t **chunk_prev;
    int32_t tick;
    int64_t entries;
    int64_t chunks;
    int64_t bytes_raw;
    double encode_s;
    int failed;
    /* Packed collections pools: slot table (head end, then each slot's
     * end) and the prepare value spliced as field f this tick, or -1. */
    size_t *col_off[16];
    int32_t col_off_cap[16];
    int32_t col_ns[16];
    int32_t col_pre[16];
    int pre_checked;
    sl_unit_t *units;
    int32_t nunits;
    int32_t units_cap;
    int32_t *order;
    int32_t tile0;
    /* Units in cost order split in two: early ones (fields without parts,
     * work pools) need only the stored values and run with prepare's
     * tasks; late ones (collections, tiles, split fields) need the splice,
     * the chunk digests or the parts. early_done: prepare ran them. */
    int32_t *early;
    int32_t nearly;
    int32_t *late;
    int32_t nlate;
    int early_done;
    int32_t prep_np;
    /* Captures so far; unit costs are timed (and the order redone) on
     * every SL_TIME_EVERY-th tick only. */
    int64_t ncap;
    int timing;
    /* Capture parts, then prepare's parts after them (pre_part0 on). */
    sl_part_t *parts;
    int32_t nparts;
    int32_t parts_cap;
    int32_t cap_nparts;
    sl_pre_t *pre;
    int32_t npre;
    int32_t pre_cap;
    int32_t pre_next;
    int32_t *dirty_chunks;
    int32_t ndirty_chunks;
    /* Tile records prepare encoded for dirty chunk dirty_chunks[i], and
     * chunk -> i + 1 for this tick (0: not encoded). */
    uint8_t **dirty_enc;
    int32_t dirty_enc_n;
    int32_t *chunk_fresh;
    tr_tick_checkpoint_t *cur_ck;
    /* Thread pool, started at the second capture. */
    int nthreads;
    int started;
    pthread_t *th;
    sl_worker_t *workers;
    pthread_mutex_t mu;
    pthread_cond_t go;
    pthread_cond_t done;
    uint64_t gen;
    atomic_int next;
    int32_t task_n;
    sl_task_fn task_fn;
    void (*ext_fn)(void *arg, int32_t i);
    void *ext_arg;
    int busy;
    int quit;
};

static const char *const k_log_prefix[TR_TICK_BIN_SECTION_COUNT] = {
    "wg", "gg", "st", "co", "wk", "rn"
};

static int sl_buf_reserve(sl_buf_t *b, size_t need)
{
    size_t cap;
    uint8_t *q;
    if (need <= b->cap)
        return 0;
    cap = b->cap ? b->cap : (size_t)64 * 1024u;
    while (cap < need)
        cap *= 2u;
    q = (uint8_t *)realloc(b->p, cap);
    if (!q)
        return -1;
    b->p = q;
    b->cap = cap;
    return 0;
}

static void sl_put(sl_ctx *c, const void *p, size_t n)
{
    sl_buf_t *b = &c->u->out;
    if (!n)
        return;
    if (sl_buf_reserve(b, b->n + n) != 0) {
        c->u->failed = 1;
        snprintf(c->u->err, sizeof(c->u->err), "statelog buffer alloc");
        return;
    }
    memcpy(b->p + b->n, p, n);
    b->n += n;
}

static void sl_u8(sl_ctx *c, uint8_t v) { sl_put(c, &v, 1); }

static void sl_le32(uint8_t b[4], int32_t v)
{
    uint32_t u = (uint32_t)v;
    b[0] = (uint8_t)u; b[1] = (uint8_t)(u >> 8); b[2] = (uint8_t)(u >> 16); b[3] = (uint8_t)(u >> 24);
}

static void sl_i32(sl_ctx *c, int32_t v)
{
    uint8_t b[4];
    sl_le32(b, v);
    sl_put(c, b, 4);
}

static void sl_str(sl_ctx *c, const char *s, size_t n)
{
    sl_i32(c, (int32_t)n);
    sl_put(c, s, n);
}

static void sl_fput(tr_tick_statelog_t *log, const void *p, size_t n)
{
    if (n && fwrite(p, 1, n, log->state) != n)
        log->failed = 1;
}

static void sl_fi32(tr_tick_statelog_t *log, int32_t v)
{
    uint8_t b[4];
    sl_le32(b, v);
    sl_fput(log, b, 4);
}

static void sl_fu64(tr_tick_statelog_t *log, uint64_t v)
{
    sl_fi32(log, (int32_t)(uint32_t)(v & 0xffffffffu));
    sl_fi32(log, (int32_t)(uint32_t)(v >> 32));
}

/* First i >= from with old[i] != now[i], or n. */
static size_t sl_skip_same(const uint8_t *old, const uint8_t *now, size_t from, size_t n)
{
    size_t i = from;
    while (i + 8 <= n) {
        uint64_t a;
        uint64_t b;
        memcpy(&a, old + i, 8);
        memcpy(&b, now + i, 8);
        if (a != b)
            break;
        i += 8;
    }
    while (i < n && old[i] == now[i])
        i++;
    return i;
}

/* Header, ranges or full body, as LuminiteStateLog.Emit: ranges of
 * differing bytes, merged across equal gaps of at most SL_MERGE_GAP. */
static void sl_body(sl_ctx *c, const uint8_t *old, size_t old_n,
                    const uint8_t *now, size_t n)
{
    sl_worker_t *w = c->w;
    size_t i = 0;
    size_t nr = 0;
    size_t r;
    if (!old || old_n != n) {
        sl_u8(c, SL_FLAG_FULL);
        sl_i32(c, (int32_t)n);
        sl_put(c, now, n);
        c->u->bytes_raw += (int64_t)n;
        return;
    }
    sl_u8(c, 0);
    sl_i32(c, (int32_t)n);
    for (;;) {
        size_t start;
        size_t last;
        size_t j;
        i = sl_skip_same(old, now, i, n);
        if (i >= n)
            break;
        start = i;
        last = i;
        j = i + 1;
        while (j < n) {
            size_t run = 0;
            while (j + run < n && old[j + run] == now[j + run])
                run++;
            if (j + run >= n || run > SL_MERGE_GAP)
                break;
            j += run;
            last = j;
            j++;
        }
        if (nr + 2 > w->ranges_cap) {
            size_t cap = w->ranges_cap ? w->ranges_cap * 2 : 256;
            size_t *q = (size_t *)realloc(w->ranges, cap * sizeof(*q));
            if (!q) {
                c->u->failed = 1;
                snprintf(c->u->err, sizeof(c->u->err), "statelog ranges alloc");
                return;
            }
            w->ranges = q;
            w->ranges_cap = cap;
        }
        w->ranges[nr++] = start;
        w->ranges[nr++] = last;
        i = last + 1;
    }
    sl_i32(c, (int32_t)(nr / 2));
    for (r = 0; r < nr; r += 2) {
        size_t start = w->ranges[r];
        size_t len = w->ranges[r + 1] - start + 1;
        sl_i32(c, (int32_t)start);
        sl_i32(c, (int32_t)len);
        sl_put(c, now + start, len);
        c->u->bytes_raw += (int64_t)(len + 8);
    }
}

static int sl_differs(const uint8_t *old, size_t old_n, const uint8_t *now, size_t n)
{
    return !old || old_n != n || memcmp(old, now, n) != 0;
}

static int sl_fail(sl_ctx *c, const char *fmt, ...)
{
    va_list ap;
    if (!c->u->failed) {
        va_start(ap, fmt);
        vsnprintf(c->u->err, sizeof(c->u->err), fmt, ap);
        va_end(ap);
    }
    c->u->failed = 1;
    return -1;
}

/* Visit key index c->ki. bytes == NULL: unchanged by construction. The
 * key name is (prefix, name, slot) and is only formatted when written.
 * Only the first capture (sequential) grows the key table. */
static int sl_visit(sl_ctx *c, const char *prefix, const char *name,
                    size_t name_len, int32_t slot, int header, const uint8_t *bytes, size_t n)
{
    tr_tick_statelog_t *log = c->log;
    int32_t k = c->ki++;
    char key[512];
    int kl;
    if (log->first) {
        if (k >= log->nkeys) {
            int32_t cap = log->nkeys ? log->nkeys * 2 : 4096;
            uint8_t **p = (uint8_t **)realloc(log->prev, (size_t)cap * sizeof(*p));
            size_t *pn;
            if (!p)
                return sl_fail(c, "statelog key table alloc");
            log->prev = p;
            pn = (size_t *)realloc(log->prev_n, (size_t)cap * sizeof(*pn));
            if (!pn)
                return sl_fail(c, "statelog key table alloc");
            log->prev_n = pn;
            memset(p + log->nkeys, 0, (size_t)(cap - log->nkeys) * sizeof(*p));
            memset(pn + log->nkeys, 0, (size_t)(cap - log->nkeys) * sizeof(*pn));
            log->nkeys = cap;
        }
    } else if (k >= c->u->k0 + c->u->nk) {
        return sl_fail(c, "statelog key count grew past %d", (int)log->nkeys);
    }
    if (!bytes)
        return 0;
    if (!sl_differs(log->prev[k], log->prev_n[k], bytes, n))
        return 0;
    if (slot >= 0)
        kl = snprintf(key, sizeof(key), "%s:%.*s[%d]", prefix, (int)name_len, name, (int)slot);
    else
        kl = snprintf(key, sizeof(key), "%s:%.*s%s", prefix, (int)name_len, name, header ? "#" : "");
    if (kl < 0 || (size_t)kl >= sizeof(key))
        return sl_fail(c, "statelog key too long: %.*s", (int)name_len, name);
    sl_u8(c, SL_OP_ENTRY);
    sl_str(c, key, (size_t)kl);
    sl_body(c, log->prev[k], log->prev_n[k], bytes, n);
    if (log->prev_n[k] != n) {
        uint8_t *p = (uint8_t *)realloc(log->prev[k], n ? n : 1);
        if (!p)
            return sl_fail(c, "statelog prev alloc");
        log->prev[k] = p;
        log->prev_n[k] = n;
    }
    memcpy(log->prev[k], bytes, n);
    c->u->changed++;
    c->u->entries++;
    return 0;
}

/* Encode v (part == NULL) or a part into *p, growing it as needed. */
static int sl_encode_into(uint8_t **p, size_t *cap, const tr_ck_value_t *v, sl_part_t *part,
                          size_t *out_n, char *e, size_t e_cap);

/* Encode one value into the worker scratch, growing it as needed. */
static int sl_encode(sl_ctx *c, const tr_ck_value_t *v, size_t *out_n)
{
    char e[256];
    if (sl_encode_into(&c->w->scratch, &c->w->scratch_cap, v, NULL, out_n, e, sizeof(e)) != 0)
        return sl_fail(c, "statelog encode: %s", e);
    if (c->log->first) {
        /* The fast encoder must write encode_value's bytes. */
        ck_ctx ctx;
        bout_t enc;
        uint8_t *ref = (uint8_t *)malloc(*out_n ? *out_n : 1);
        int same;
        if (!ref)
            return sl_fail(c, "statelog encode check alloc");
        memset(&ctx, 0, sizeof(ctx));
        ctx.err = e;
        ctx.err_cap = sizeof(e);
        memset(&enc, 0, sizeof(enc));
        enc.p = ref;
        enc.n = *out_n;
        enc.ctx = &ctx;
        same = encode_value(&enc, v) == TR_CK_OK && enc.o == *out_n
            && memcmp(ref, c->w->scratch, *out_n) == 0;
        free(ref);
        if (!same)
            return sl_fail(c, "statelog fast encoder differs from encode_value (kind %u)",
                           (unsigned)v->kind);
    }
    return 0;
}

static int sl_splittable(const tr_ck_value_t *v)
{
    return v->kind == TR_CK_KIND_ARRAY || v->kind == TR_CK_KIND_LIST
        || v->kind == TR_CK_KIND_QUEUE || v->kind == TR_CK_KIND_HASHSET
        || v->kind == TR_CK_KIND_OBJECT;
}

/* encode_value's bytes, written with one room check per value instead
 * of one per field (the state log encodes the whole state every tick).
 * err 1: out of room, grow and retry; 2: unknown kind. The first capture
 * checks every key against encode_value (sl_encode). */
typedef struct {
    uint8_t *p;
    size_t n;
    size_t o;
    int err;
} fx_t;

static int fx_room(fx_t *x, size_t k)
{
    if (x->err)
        return 0;
    if (k > x->n - x->o) {
        x->err = 1;
        return 0;
    }
    return 1;
}

static void fx_u8(fx_t *x, uint8_t v)
{
    x->p[x->o++] = v;
}

static void fx_u16(fx_t *x, uint16_t v)
{
    uint8_t *q = x->p + x->o;
    q[0] = (uint8_t)v;
    q[1] = (uint8_t)(v >> 8);
    x->o += 2;
}

static void fx_u32(fx_t *x, uint32_t v)
{
    uint8_t *q = x->p + x->o;
    q[0] = (uint8_t)v;
    q[1] = (uint8_t)(v >> 8);
    q[2] = (uint8_t)(v >> 16);
    q[3] = (uint8_t)(v >> 24);
    x->o += 4;
}

static void fx_u64(fx_t *x, uint64_t v)
{
    fx_u32(x, (uint32_t)(v & 0xffffffffu));
    fx_u32(x, (uint32_t)(v >> 32));
}

/* wr_str: -1 for a null string. */
static void fx_str(fx_t *x, const char *s, int32_t len)
{
    if (s == NULL || len < 0) {
        if (fx_room(x, 4))
            fx_u32(x, 0xffffffffu);
        return;
    }
    if (!fx_room(x, 4 + (size_t)len))
        return;
    fx_u32(x, (uint32_t)len);
    if (len)
        memcpy(x->p + x->o, s, (size_t)len);
    x->o += (size_t)len;
}

static void fx_value(fx_t *x, const tr_ck_value_t *v);

/* encode_seq's or encode_value's OBJECT bytes before the children. */
static void fx_head(fx_t *x, const tr_ck_value_t *v)
{
    int32_t k;
    if (!fx_room(x, 1))
        return;
    fx_u8(x, v->kind);
    if (v->kind == TR_CK_KIND_OBJECT) {
        fx_str(x, v->u.object.type_name, v->u.object.type_len);
        if (fx_room(x, 4))
            fx_u32(x, (uint32_t)v->n);
        return;
    }
    fx_str(x, v->u.seq.type_name, v->u.seq.type_len);
    if (v->kind == TR_CK_KIND_ARRAY) {
        if (v->u.seq.rank < 0 || !fx_room(x, 4 + 4 * (size_t)v->u.seq.rank))
            return;
        fx_u32(x, (uint32_t)v->u.seq.rank);
        for (k = 0; k < v->u.seq.rank; k++)
            fx_u32(x, (uint32_t)v->u.seq.lengths[k]);
    } else if (fx_room(x, 4)) {
        fx_u32(x, (uint32_t)v->n);
    }
}

static void fx_value(fx_t *x, const tr_ck_value_t *v)
{
    int32_t i;
    /* 17 bytes covers every fixed-size kind. */
    if (!fx_room(x, 32))
        return;
    switch (v->kind) {
    case TR_CK_KIND_NULL:
        fx_u8(x, TR_CK_KIND_NULL);
        return;
    case TR_CK_KIND_BOOL:
        fx_u8(x, TR_CK_KIND_BOOL);
        fx_u8(x, v->b);
        return;
    case TR_CK_KIND_I8:
        fx_u8(x, TR_CK_KIND_I8);
        fx_u8(x, (uint8_t)v->i8v);
        return;
    case TR_CK_KIND_U8:
        fx_u8(x, TR_CK_KIND_U8);
        fx_u8(x, v->u8v);
        return;
    case TR_CK_KIND_I16:
        fx_u8(x, TR_CK_KIND_I16);
        fx_u16(x, (uint16_t)v->u.i16);
        return;
    case TR_CK_KIND_U16:
        fx_u8(x, TR_CK_KIND_U16);
        fx_u16(x, v->u.u16);
        return;
    case TR_CK_KIND_I32:
        fx_u8(x, TR_CK_KIND_I32);
        fx_u32(x, (uint32_t)v->u.i32);
        return;
    case TR_CK_KIND_U32:
        fx_u8(x, TR_CK_KIND_U32);
        fx_u32(x, v->u.u32);
        return;
    case TR_CK_KIND_I64:
        fx_u8(x, TR_CK_KIND_I64);
        fx_u64(x, (uint64_t)v->u.i64);
        return;
    case TR_CK_KIND_U64:
        fx_u8(x, TR_CK_KIND_U64);
        fx_u64(x, v->u.u64);
        return;
    case TR_CK_KIND_F32:
        fx_u8(x, TR_CK_KIND_F32);
        fx_u32(x, bits_u32(v->u.f32));
        return;
    case TR_CK_KIND_F64:
        fx_u8(x, TR_CK_KIND_F64);
        fx_u64(x, bits_u64(v->u.f64));
        return;
    case TR_CK_KIND_STRING:
        fx_u8(x, TR_CK_KIND_STRING);
        fx_str(x, v->u.str.ptr, v->u.str.len);
        return;
    case TR_CK_KIND_ENUM:
        fx_u8(x, TR_CK_KIND_ENUM);
        fx_str(x, v->u.enumv.type_name, v->u.enumv.type_len);
        if (fx_room(x, 4))
            fx_u32(x, (uint32_t)v->u.enumv.raw);
        return;
    case TR_CK_KIND_GUID:
        fx_u8(x, TR_CK_KIND_GUID);
        memcpy(x->p + x->o, v->u.guid, 16);
        x->o += 16;
        return;
    case TR_CK_KIND_DATETIME:
        fx_u8(x, TR_CK_KIND_DATETIME);
        fx_u64(x, (uint64_t)v->u.datetime.ticks);
        fx_u32(x, (uint32_t)v->u.datetime.kind);
        return;
    case TR_CK_KIND_POINT:
        fx_u8(x, TR_CK_KIND_POINT);
        fx_u32(x, (uint32_t)v->u.point.x);
        fx_u32(x, (uint32_t)v->u.point.y);
        return;
    case TR_CK_KIND_POINT16:
        fx_u8(x, TR_CK_KIND_POINT16);
        fx_u16(x, (uint16_t)v->u.point16.x);
        fx_u16(x, (uint16_t)v->u.point16.y);
        return;
    case TR_CK_KIND_RECT:
        fx_u8(x, TR_CK_KIND_RECT);
        fx_u32(x, (uint32_t)v->u.rect.x);
        fx_u32(x, (uint32_t)v->u.rect.y);
        fx_u32(x, (uint32_t)v->u.rect.w);
        fx_u32(x, (uint32_t)v->u.rect.h);
        return;
    case TR_CK_KIND_VEC2:
        fx_u8(x, TR_CK_KIND_VEC2);
        fx_u32(x, bits_u32(v->u.vec2.x));
        fx_u32(x, bits_u32(v->u.vec2.y));
        return;
    case TR_CK_KIND_VEC2D:
        fx_u8(x, TR_CK_KIND_VEC2D);
        fx_u64(x, bits_u64(v->u.vec2d.x));
        fx_u64(x, bits_u64(v->u.vec2d.y));
        return;
    case TR_CK_KIND_COLOR:
        fx_u8(x, TR_CK_KIND_COLOR);
        fx_u8(x, v->u.color.r);
        fx_u8(x, v->u.color.g);
        fx_u8(x, v->u.color.b);
        fx_u8(x, v->u.color.a);
        return;
    case TR_CK_KIND_NULLABLE:
        fx_u8(x, TR_CK_KIND_NULLABLE);
        fx_value(x, v->u.inner);
        return;
    case TR_CK_KIND_ARRAY:
    case TR_CK_KIND_LIST:
    case TR_CK_KIND_QUEUE:
        fx_head(x, v);
        for (i = 0; i < v->n && !x->err; i++)
            fx_value(x, &v->u.seq.items[i]);
        return;
    case TR_CK_KIND_HASHSET:
        fx_head(x, v);
        if (v->n > 1) {
            size_t *off = (size_t *)malloc(((size_t)v->n + 1) * sizeof(*off));
            if (!off) {
                x->err = 2;
                return;
            }
            for (i = 0; i < v->n && !x->err; i++) {
                off[i] = x->o;
                fx_value(x, &v->u.seq.items[i]);
            }
            off[v->n] = x->o;
            if (!x->err && sort_encoded_items(x->p, off, v->n, 0) != 0)
                x->err = 2;
            free(off);
            return;
        }
        for (i = 0; i < v->n && !x->err; i++)
            fx_value(x, &v->u.seq.items[i]);
        return;
    case TR_CK_KIND_DICT:
        fx_u8(x, TR_CK_KIND_DICT);
        fx_str(x, v->u.dict.type_name, v->u.dict.type_len);
        if (!fx_room(x, 4))
            return;
        fx_u32(x, (uint32_t)v->n);
        {
            size_t *off = v->n > 1 ? (size_t *)malloc((2 * (size_t)v->n + 1) * sizeof(*off)) : NULL;
            if (v->n > 1 && !off) {
                x->err = 2;
                return;
            }
            for (i = 0; i < v->n && !x->err; i++) {
                if (off) off[2 * i] = x->o;
                fx_value(x, &v->u.dict.keys[i]);
                if (off) off[2 * i + 1] = x->o;
                fx_value(x, &v->u.dict.vals[i]);
            }
            if (off) {
                off[2 * v->n] = x->o;
                if (!x->err && sort_encoded_items(x->p, off, v->n, 1) != 0)
                    x->err = 2;
                free(off);
            }
        }
        return;
    case TR_CK_KIND_TUPLE2:
        fx_u8(x, TR_CK_KIND_TUPLE2);
        fx_str(x, v->u.seq.type_name, v->u.seq.type_len);
        fx_value(x, &v->u.seq.items[0]);
        fx_value(x, &v->u.seq.items[1]);
        return;
    case TR_CK_KIND_OBJECT:
        fx_head(x, v);
        for (i = 0; i < v->n && !x->err; i++) {
            fx_str(x, v->u.object.names[i], (int32_t)strlen(v->u.object.names[i]));
            fx_value(x, &v->u.object.fields[i]);
        }
        return;
    case TR_TICK_KIND_SLOT:
        fx_u8(x, TR_TICK_KIND_SLOT);
        fx_u8(x, v->u8v);
        fx_u32(x, (uint32_t)v->u.i32);
        return;
    default:
        x->err = 2;
        return;
    }
}

/* part->a == -1: the head. Otherwise children [a, b). */
static void sl_encode_part(fx_t *x, sl_part_t *part)
{
    const tr_ck_value_t *v = part->v;
    int32_t i;
    if (part->a < 0) {
        fx_head(x, v);
        return;
    }
    for (i = part->a; i < part->b && !x->err; i++) {
        if (v->kind == TR_CK_KIND_OBJECT)
            fx_str(x, v->u.object.names[i], (int32_t)strlen(v->u.object.names[i]));
        fx_value(x, v->kind == TR_CK_KIND_OBJECT ? &v->u.object.fields[i] : &v->u.seq.items[i]);
        part->ends[i - part->a] = (uint32_t)x->o;
    }
}

static int sl_encode_into(uint8_t **p, size_t *cap, const tr_ck_value_t *v, sl_part_t *part,
                          size_t *out_n, char *e, size_t e_cap)
{
    for (;;) {
        fx_t x;
        x.p = *p;
        x.n = *p ? *cap : 0;
        x.o = 0;
        x.err = 0;
        if (part)
            sl_encode_part(&x, part);
        else
            fx_value(&x, v);
        if (!x.err) {
            *out_n = x.o;
            return 0;
        }
        if (x.err != 1 || *cap > ((size_t)1 << 31)) {
            snprintf(e, e_cap, "cannot encode a value kind");
            return -1;
        }
        free(*p);
        *cap = *cap ? *cap * 2 : (size_t)64 * 1024u;
        *p = (uint8_t *)malloc(*cap);
        if (!*p) {
            *cap = 0;
            snprintf(e, e_cap, "alloc");
            return -1;
        }
    }
}

/* Point parts [p0, p0 + np) at v: the head, then np - 1 even child
 * ranges. 0 when v no longer has the shape they were planned for. */
static int sl_parts_aim(tr_tick_statelog_t *log, int32_t p0, int32_t np, const tr_ck_value_t *v)
{
    int32_t k;
    int32_t nc;
    if (np < 2 || !sl_splittable(v))
        return 0;
    nc = v->n;
    for (k = 0; k < np; k++) {
        sl_part_t *pt = &log->parts[p0 + k];
        pt->v = v;
        pt->whole = 0;
        pt->ok = 0;
        if (k == 0) {
            pt->a = -1;
            pt->b = -1;
        } else {
            pt->a = (int32_t)((int64_t)nc * (k - 1) / (np - 1));
            pt->b = (int32_t)((int64_t)nc * k / (np - 1));
        }
    }
    return 1;
}

static void sl_part_task(tr_tick_statelog_t *log, sl_worker_t *w, int32_t i)
{
    sl_part_t *pt = &log->parts[i];
    char e[256];
    (void)w;
    pt->ok = 0;
    if (!pt->v)
        return;
    if (!pt->whole && pt->b - pt->a > pt->ends_cap) {
        int32_t cap = pt->b - pt->a;
        uint32_t *q = (uint32_t *)realloc(pt->ends, (size_t)cap * sizeof(*q));
        if (!q)
            return;
        pt->ends = q;
        pt->ends_cap = cap;
    }
    if (sl_encode_into(&pt->buf.p, &pt->buf.cap, pt->whole ? pt->v : NULL, pt->whole ? NULL : pt,
                       &pt->buf.n, e, sizeof(e)) == 0)
        pt->ok = 1;
}

/* Concatenate parts into dst. 0 on success. */
static int sl_parts_join(tr_tick_statelog_t *log, int32_t p0, int32_t np, uint8_t **dst,
                         size_t *dst_cap, size_t *out_n)
{
    size_t n = 0;
    int32_t k;
    for (k = 0; k < np; k++) {
        if (!log->parts[p0 + k].ok)
            return -1;
        n += log->parts[p0 + k].buf.n;
    }
    if (n > *dst_cap || !*dst) {
        size_t cap = *dst_cap ? *dst_cap : (size_t)64 * 1024u;
        uint8_t *q;
        while (cap < n)
            cap *= 2u;
        q = (uint8_t *)malloc(cap);
        if (!q)
            return -1;
        free(*dst);
        *dst = q;
        *dst_cap = cap;
    }
    n = 0;
    for (k = 0; k < np; k++) {
        sl_part_t *pt = &log->parts[p0 + k];
        if (pt->buf.n)
            memcpy(*dst + n, pt->buf.p, pt->buf.n);
        n += pt->buf.n;
    }
    *out_n = n;
    return 0;
}

static int32_t sl_add_parts(tr_tick_statelog_t *log, int32_t np)
{
    int32_t p0;
    if (log->nparts + np > log->parts_cap) {
        int32_t cap = log->parts_cap ? log->parts_cap : 256;
        sl_part_t *q;
        while (cap < log->nparts + np)
            cap *= 2;
        q = (sl_part_t *)realloc(log->parts, (size_t)cap * sizeof(*q));
        if (!q)
            return -1;
        memset(q + log->parts_cap, 0, (size_t)(cap - log->parts_cap) * sizeof(*q));
        log->parts = q;
        log->parts_cap = cap;
    }
    p0 = log->nparts;
    log->nparts += np;
    return p0;
}

/* WriteArray's bytes before the first element, from a decoded array. */
static int sl_array_header(sl_ctx *c, const tr_ck_value_t *v, size_t *out_n)
{
    ck_ctx ctx;
    bout_t enc;
    char e[256];
    int32_t r;
    memset(&ctx, 0, sizeof(ctx));
    ctx.err = e;
    ctx.err_cap = sizeof(e);
    memset(&enc, 0, sizeof(enc));
    enc.p = c->w->scratch;
    enc.n = c->w->scratch_cap;
    enc.ctx = &ctx;
    wr_u8(&enc, TR_CK_KIND_ARRAY);
    wr_str(&enc, v->u.seq.type_name, v->u.seq.type_len);
    wr_i32(&enc, v->u.seq.rank);
    for (r = 0; r < v->u.seq.rank; r++)
        wr_i32(&enc, v->u.seq.lengths[r]);
    if (ctx.err_code != TR_CK_OK)
        return sl_fail(c, "statelog array header: %s", e);
    *out_n = enc.o;
    return 0;
}

static int sl_is_pool(const char *name, size_t n)
{
    static const char *const pools[] = {
        "Main.npc", "Main.player", "Main.projectile", "Main.item", "Main.dust",
        "Main.gore", "Main.chest", "Main.sign", "Main.liquid", "Main.liquidBuffer"
    };
    size_t i;
    for (i = 0; i < sizeof(pools) / sizeof(pools[0]); i++) {
        if (strlen(pools[i]) == n && memcmp(pools[i], name, n) == 0)
            return 1;
    }
    return 0;
}

static int sl_leaf_kind(uint8_t k)
{
    return k == TR_CK_KIND_NULL || k == TR_CK_KIND_BOOL || k == TR_CK_KIND_I8
        || k == TR_CK_KIND_U8 || k == TR_CK_KIND_I16 || k == TR_CK_KIND_U16
        || k == TR_CK_KIND_I32 || k == TR_CK_KIND_U32 || k == TR_CK_KIND_I64
        || k == TR_CK_KIND_U64 || k == TR_CK_KIND_F32 || k == TR_CK_KIND_F64
        || k == TR_CK_KIND_POINT || k == TR_CK_KIND_POINT16 || k == TR_CK_KIND_RECT
        || k == TR_CK_KIND_VEC2 || k == TR_CK_KIND_VEC2D || k == TR_CK_KIND_COLOR
        || k == TR_CK_KIND_GUID || k == TR_CK_KIND_DATETIME || k == TR_TICK_KIND_SLOT;
}

static int sl_shadow_same(const sl_shadow_t *sh, const tr_ck_value_t *v)
{
    return sh->valid && memcmp(&sh->node, v, sizeof(*v)) == 0
        && memcmp(sh->fields, v->u.object.fields, (size_t)v->n * sizeof(*v)) == 0;
}

/* Remember v after encoding it; object names and type names are schema
 * strings that are never written. */
static void sl_shadow_keep(sl_shadow_t *sh, const tr_ck_value_t *v)
{
    int32_t i;
    sh->valid = 0;
    if (v->kind != TR_CK_KIND_OBJECT || v->n < 0)
        return;
    for (i = 0; i < v->n; i++) {
        if (!sl_leaf_kind(v->u.object.fields[i].kind))
            return;
    }
    if (v->n > sh->cap) {
        tr_ck_value_t *q = (tr_ck_value_t *)realloc(sh->fields, (size_t)v->n * sizeof(*q));
        if (!q)
            return;
        sh->fields = q;
        sh->cap = v->n;
    }
    memcpy(&sh->node, v, sizeof(*v));
    if (v->n)
        memcpy(sh->fields, v->u.object.fields, (size_t)v->n * sizeof(*v));
    sh->valid = 1;
}

/* Slots [s0, s1) of a pool split from a decoded array value (work liquid
 * pools), with the array header first when head is set. pool_n is the
 * slot count of the first capture; -1 when the value was not an array. */
static int sl_pool_from_value(sl_ctx *c, const char *prefix, const char *name, size_t nlen,
                              const tr_ck_value_t *v, int head, int32_t s0, int32_t s1,
                              int32_t pool_n)
{
    size_t n;
    int32_t i;
    if (v->kind != TR_CK_KIND_ARRAY) {
        if (pool_n != -1)
            return sl_fail(c, "statelog %.*s is no longer an array", (int)nlen, name);
        if (sl_encode(c, v, &n) != 0)
            return -1;
        return sl_visit(c, prefix, name, nlen, -1, 0, c->w->scratch, n);
    }
    if (pool_n != v->n)
        return sl_fail(c, "statelog %.*s slot count %d != %d", (int)nlen, name, (int)v->n,
                       (int)pool_n);
    if (head) {
        if (sl_array_header(c, v, &n) != 0)
            return -1;
        if (sl_visit(c, prefix, name, nlen, -1, 1, c->w->scratch, n) != 0)
            return -1;
    }
    for (i = s0; i < s1; i++) {
        const tr_ck_value_t *it = &v->u.seq.items[i];
        sl_shadow_t *sh = c->u->shadow ? &c->u->shadow[i - s0] : NULL;
        if (sh && !c->log->first && sl_shadow_same(sh, it)) {
            if (sl_visit(c, prefix, name, nlen, i, 0, NULL, 0) != 0)
                return -1;
            continue;
        }
        if (sl_encode(c, it, &n) != 0)
            return -1;
        if (sl_visit(c, prefix, name, nlen, i, 0, c->w->scratch, n) != 0)
            return -1;
        if (sh)
            sl_shadow_keep(sh, it);
    }
    return 0;
}

/* Slot table of packed collections pool f (chest/sign/dust/gore):
 * col_off[f][0] is the end of the array head, col_off[f][s + 1] the end
 * of slot s, offsets into the field payload. From the parts prepare
 * spliced when it did, else by walking the bytes. */
static int sl_col_table(tr_tick_statelog_t *log, tr_tick_checkpoint_t *ck, int32_t f,
                        char *err, size_t err_cap)
{
    const char *name = tr_tick_packed_name(3, f);
    int nlen = name ? (int)strlen(name) : 0;
    const uint8_t *p = ck->pack_retain + ck->col_payload_off[f];
    size_t plen = ck->col_payload_len[f];
    ck_ctx ctx;
    bin_t b;
    char e[256];
    int32_t rank;
    int32_t r;
    int64_t total = 1;
    int64_t s;
    size_t *off;
    memset(&ctx, 0, sizeof(ctx));
    ctx.err = e;
    ctx.err_cap = sizeof(e);
    memset(&b, 0, sizeof(b));
    b.p = p;
    b.n = plen;
    b.ctx = &ctx;
    if (rd_u8(&b) != TR_CK_KIND_ARRAY || skip_str_bytes(&b) != TR_CK_OK) {
        snprintf(err, err_cap, "statelog %.*s is not an array", nlen, name);
        return -1;
    }
    rank = rd_i32(&b);
    for (r = 0; r < rank && ctx.err_code == TR_CK_OK; r++)
        total *= rd_i32(&b);
    if (ctx.err_code != TR_CK_OK || rank < 1 || total < 0 || total > INT32_MAX - 1) {
        snprintf(err, err_cap, "statelog %.*s header: %s", nlen, name, e);
        return -1;
    }
    if (total + 1 > log->col_off_cap[f]) {
        off = (size_t *)realloc(log->col_off[f], (size_t)(total + 1) * sizeof(*off));
        if (!off) {
            snprintf(err, err_cap, "statelog slot table alloc");
            return -1;
        }
        log->col_off[f] = off;
        log->col_off_cap[f] = (int32_t)(total + 1);
    }
    off = log->col_off[f];
    log->col_ns[f] = (int32_t)total;
    off[0] = b.o;
    if (log->col_pre[f] >= 0) {
        sl_pre_t *pre = &log->pre[log->col_pre[f]];
        if (pre->used && pre->nparts >= 2 && pre->bytes.n == plen
            && log->parts[pre->part0].buf.n == b.o
            && log->parts[pre->part0].v->n == (int32_t)total) {
            size_t base = b.o;
            int32_t k;
            for (k = 1; k < pre->nparts; k++) {
                sl_part_t *pt = &log->parts[pre->part0 + k];
                int32_t i;
                for (i = pt->a; i < pt->b; i++)
                    off[i + 1] = base + pt->ends[i - pt->a];
                base += pt->buf.n;
            }
            if (base == plen && off[total] == plen)
                return 0;
        }
    }
    for (s = 0; s < total; s++) {
        if (skip_value(&b, 0) != TR_CK_OK) {
            snprintf(err, err_cap, "statelog %.*s[%lld]: %s", nlen, name, (long long)s, e);
            return -1;
        }
        off[s + 1] = b.o;
    }
    return 0;
}

/* SL_U_COLP: the head (when u->head) and slots [s0, s1) through the
 * slot table. Chest and sign bytes change only when repacked (dust and
 * gore always, others once tr_tick_collections_touch marks them), so
 * after the first capture other fields' keys are skipped unread. */
static int sl_colp(sl_ctx *c)
{
    tr_tick_statelog_t *log = c->log;
    tr_tick_checkpoint_t *ck = c->ck;
    sl_unit_t *u = c->u;
    int32_t f = u->f;
    const char *name = tr_tick_packed_name(3, f);
    size_t nlen = name ? strlen(name) : 0;
    const uint8_t *p = ck->pack_retain + ck->col_payload_off[f];
    const size_t *off = log->col_off[f];
    int32_t s;
    if (!log->first && !collections_field_repack(ck, f)) {
        c->ki += u->nk;
        return 0;
    }
    if (u->s1 > log->col_ns[f])
        return sl_fail(c, "statelog %.*s slot count %d", (int)nlen, name, (int)log->col_ns[f]);
    if (u->head && sl_visit(c, "co", name, nlen, -1, 1, p, off[0]) != 0)
        return -1;
    for (s = u->s0; s < u->s1; s++) {
        if (sl_visit(c, "co", name, nlen, s, 0, p + off[s], off[s + 1] - off[s]) != 0)
            return -1;
    }
    return 0;
}

/* Collections field f, from the packed bytes prepare_statelog spliced. */
static int sl_collections_field(sl_ctx *c, int32_t f)
{
    tr_tick_statelog_t *log = c->log;
    tr_tick_checkpoint_t *ck = c->ck;
    const char *name = tr_tick_packed_name(3, f);
    size_t nlen = name ? strlen(name) : 0;
    const uint8_t *payload = ck->pack_retain + ck->col_payload_off[f];
    size_t plen = ck->col_payload_len[f];
    if (!name)
        return sl_fail(c, "statelog: collections field %d has no name", (int)f);
    if (ck->col_pool[f] != PACK_POOL_NONE) {
        int32_t s;
        int32_t ns = ck->col_nslots[f];
        const uint8_t *head = payload;
        size_t head_n = ns > 0 ? ck->col_slot_off[f][0] - ck->col_payload_off[f] : plen;
        if (log->first) {
            ck->log_slot_touched[f] = (uint8_t *)calloc((size_t)(ns > 0 ? ns : 1), 1);
            if (!ck->log_slot_touched[f])
                return sl_fail(c, "statelog touched alloc");
        }
        if (sl_visit(c, "co", name, nlen, -1, 1, log->first ? head : NULL, head_n) != 0)
            return -1;
        for (s = 0; s < ns; s++) {
            int want = log->first || ck->log_slot_touched[f][s];
            if (sl_visit(c, "co", name, nlen, s, 0,
                         want ? ck->pack_retain + ck->col_slot_off[f][s] : NULL,
                         ck->col_slot_len[f][s]) != 0)
                return -1;
        }
        memset(ck->log_slot_touched[f], 0, (size_t)(ns > 0 ? ns : 1));
        return 0;
    }
    /* Non-pool collections fields (TileEntity.*) change only when sim code
     * marks them for repack (tr_tick_collections_touch). */
    return sl_visit(c, "co", name, nlen, -1, 0,
                    (log->first || collections_field_repack(ck, f)) ? payload : NULL, plen);
}

/* Tile chunks [i0, i1). */
static int sl_tiles(sl_ctx *c, int32_t i0, int32_t i1)
{
    tr_tick_statelog_t *log = c->log;
    tr_tick_checkpoint_t *ck = c->ck;
    uint8_t *buf = c->w->tiles;
    int32_t i;
    for (i = i0; i < i1; i++) {
        tr_ck_chunk_t *ch = &ck->chunks[i];
        size_t o = 0;
        size_t want = (size_t)ch->width * (size_t)ch->height * (size_t)TR_CK_TILE_BYTES;
        int32_t x;
        int32_t y;
        if (!log->first && memcmp(log->chunk_digest[i], ch->digest, TR_CK_DIGEST_LEN) == 0)
            continue;
        memcpy(log->chunk_digest[i], ch->digest, TR_CK_DIGEST_LEN);
        if (want > (size_t)TR_CK_CHUNK_SIZE * (size_t)TR_CK_CHUNK_SIZE * (size_t)TR_CK_TILE_BYTES)
            return sl_fail(c, "statelog tiles");
        if (log->chunk_fresh && log->chunk_fresh[i]) {
            buf = log->dirty_enc[log->chunk_fresh[i] - 1];
            o = want;
        } else {
            buf = c->w->tiles;
        }
        for (x = 0; buf == c->w->tiles && x < ch->width; x++) {
            for (y = 0; y < ch->height; y++) {
                tr_tile_encode(&ck->world, tr_tile_id(&ck->world, ch->x + x, ch->y + y), buf + o);
                o += (size_t)TR_TILE_RECORD_BYTES;
            }
        }
        if (o != want)
            return sl_fail(c, "statelog tiles");
        if (!sl_differs(log->chunk_prev[i], log->chunk_prev[i] ? want : 0, buf, want))
            continue;
        sl_u8(c, SL_OP_CHUNK);
        sl_i32(c, ch->x / ck->chunk_size);
        sl_i32(c, ch->y / ck->chunk_size);
        sl_body(c, log->chunk_prev[i], log->chunk_prev[i] ? want : 0, buf, want);
        if (!log->chunk_prev[i]) {
            log->chunk_prev[i] = (uint8_t *)malloc(want);
            if (!log->chunk_prev[i])
                return sl_fail(c, "statelog tiles");
        }
        memcpy(log->chunk_prev[i], buf, want);
        c->u->changed++;
        c->u->chunks++;
    }
    return 0;
}

static int sl_run_unit(tr_tick_statelog_t *log, tr_tick_checkpoint_t *ck, sl_unit_t *u,
                       sl_worker_t *w)
{
    sl_ctx c;
    struct timespec t0 = {0, 0};
    struct timespec t1;
    int rc = 0;
    if (log->timing)
        clock_gettime(CLOCK_MONOTONIC, &t0);
    c.log = log;
    c.ck = ck;
    c.u = u;
    c.w = w;
    c.ki = u->k0;
    u->out.n = 0;
    u->changed = 0;
    u->entries = 0;
    u->chunks = 0;
    u->bytes_raw = 0;
    u->failed = 0;
    u->err[0] = 0;
    if (u->kind == SL_U_FIELD) {
        tr_ck_field_t *fd = &ck->bin_section[u->sec].fields[u->f];
        size_t n = 0;
        /* Parts were aimed at this field's value and encoded first. */
        if (!u->nparts || log->parts[u->part0].v != &fd->value
            || sl_parts_join(log, u->part0, u->nparts, &w->scratch, &w->scratch_cap, &n) != 0)
            rc = sl_encode(&c, &fd->value, &n);
        if (rc == 0)
            rc = sl_visit(&c, k_log_prefix[u->sec], fd->name, (size_t)fd->name_len, -1, 0,
                          w->scratch, n);
    } else if (u->kind == SL_U_POOL) {
        tr_ck_field_t *fd = &ck->bin_section[u->sec].fields[u->f];
        rc = sl_pool_from_value(&c, k_log_prefix[u->sec], fd->name, (size_t)fd->name_len,
                                &fd->value, u->head, u->s0, u->s1, u->pool_n);
    } else if (u->kind == SL_U_COL) {
        rc = sl_collections_field(&c, u->f);
    } else if (u->kind == SL_U_COLP) {
        rc = sl_colp(&c);
    } else {
        rc = sl_tiles(&c, u->s0, u->s1);
    }
    if (rc == 0 && u->failed)
        rc = -1;
    if (rc == 0) {
        if (log->first)
            u->nk = c.ki - u->k0;
        else if (c.ki != u->k0 + u->nk)
            rc = sl_fail(&c, "statelog key count %d != %d", (int)(c.ki - u->k0), (int)u->nk);
    }
    if (log->timing) {
        clock_gettime(CLOCK_MONOTONIC, &t1);
        u->cost = (double)(t1.tv_sec - t0.tv_sec) + (double)(t1.tv_nsec - t0.tv_nsec) * 1e-9;
    }
    return rc;
}

static sl_unit_t *sl_add_unit(tr_tick_statelog_t *log, uint8_t kind, int sec, int32_t f)
{
    sl_unit_t *u;
    if (log->nunits == log->units_cap) {
        int32_t cap = log->units_cap ? log->units_cap * 2 : 1024;
        sl_unit_t *p = (sl_unit_t *)realloc(log->units, (size_t)cap * sizeof(*p));
        if (!p)
            return NULL;
        log->units = p;
        log->units_cap = cap;
    }
    u = &log->units[log->nunits++];
    memset(u, 0, sizeof(*u));
    u->kind = kind;
    u->sec = (int8_t)sec;
    u->f = f;
    return u;
}

/* The unit list, from the checkpoint at the first capture. */
static int sl_build_units(tr_tick_statelog_t *log, tr_tick_checkpoint_t *ck, char *err,
                          size_t err_cap)
{
    int sec;
    int32_t i;
    for (sec = 0; sec < TR_TICK_BIN_SECTION_COUNT; sec++) {
        tr_ck_section_t *s = &ck->bin_section[sec];
        int32_t f;
        if (sec == 3) {
            for (f = 0; f < ck->col_nfields; f++) {
                const char *name = tr_tick_packed_name(3, f);
                int32_t s0;
                if (!name) {
                    snprintf(err, err_cap, "statelog: collections field %d has no name", (int)f);
                    return -1;
                }
                if (ck->col_pool[f] != PACK_POOL_NONE || !sl_is_pool(name, strlen(name))) {
                    if (!sl_add_unit(log, SL_U_COL, sec, f))
                        goto oom;
                    continue;
                }
                if (sl_col_table(log, ck, f, err, err_cap) != 0)
                    return -1;
                s0 = 0;
                do {
                    sl_unit_t *u = sl_add_unit(log, SL_U_COLP, sec, f);
                    if (!u)
                        goto oom;
                    u->head = s0 == 0;
                    u->s0 = s0;
                    u->s1 = log->col_ns[f] - s0 > SL_POOL_BLOCK ? s0 + SL_POOL_BLOCK : log->col_ns[f];
                    s0 = u->s1;
                } while (s0 < log->col_ns[f]);
            }
            continue;
        }
        for (f = 0; f < s->field_count; f++) {
            tr_ck_field_t *fd = &s->fields[f];
            sl_unit_t *u;
            int32_t s0;
            if (!(sec == 4 && sl_is_pool(fd->name, (size_t)fd->name_len))) {
                if (!sl_add_unit(log, SL_U_FIELD, sec, f))
                    goto oom;
                continue;
            }
            if (fd->value.kind != TR_CK_KIND_ARRAY) {
                u = sl_add_unit(log, SL_U_POOL, sec, f);
                if (!u)
                    goto oom;
                u->pool_n = -1;
                continue;
            }
            s0 = 0;
            do {
                u = sl_add_unit(log, SL_U_POOL, sec, f);
                if (!u)
                    goto oom;
                u->head = s0 == 0;
                u->s0 = s0;
                u->s1 = fd->value.n - s0 > SL_POOL_BLOCK ? s0 + SL_POOL_BLOCK : fd->value.n;
                u->pool_n = fd->value.n;
                if (u->s1 > u->s0) {
                    u->shadow = (sl_shadow_t *)calloc((size_t)(u->s1 - u->s0), sizeof(sl_shadow_t));
                    if (!u->shadow)
                        goto oom;
                }
                s0 = u->s1;
            } while (s0 < fd->value.n);
        }
    }
    if (ck->world_owned && ck->chunks && ck->chunk_count > 0) {
        log->nchunks = ck->chunk_count;
        log->chunk_digest = calloc((size_t)ck->chunk_count, TR_CK_DIGEST_LEN);
        log->chunk_prev = (uint8_t **)calloc((size_t)ck->chunk_count, sizeof(uint8_t *));
        log->dirty_chunks = (int32_t *)malloc((size_t)ck->chunk_count * sizeof(int32_t));
        log->dirty_enc = (uint8_t **)calloc((size_t)ck->chunk_count, sizeof(uint8_t *));
        log->chunk_fresh = (int32_t *)calloc((size_t)ck->chunk_count, sizeof(int32_t));
        if (!log->chunk_digest || !log->chunk_prev || !log->dirty_chunks || !log->dirty_enc
            || !log->chunk_fresh) {
            snprintf(err, err_cap, "statelog chunk alloc");
            return -1;
        }
        for (i = 0; i < ck->chunk_count; i += SL_TILE_BLOCK) {
            sl_unit_t *u = sl_add_unit(log, SL_U_TILES, 0, 0);
            if (!u)
                goto oom;
            u->s0 = i;
            u->s1 = ck->chunk_count - i > SL_TILE_BLOCK ? i + SL_TILE_BLOCK : ck->chunk_count;
        }
    }
    log->order = (int32_t *)malloc((size_t)(log->nunits > 0 ? log->nunits : 1) * sizeof(int32_t));
    log->early = (int32_t *)malloc((size_t)(log->nunits > 0 ? log->nunits : 1) * sizeof(int32_t));
    log->late = (int32_t *)malloc((size_t)(log->nunits > 0 ? log->nunits : 1) * sizeof(int32_t));
    if (!log->order || !log->early || !log->late)
        goto oom;
    for (i = 0; i < log->nunits; i++)
        log->order[i] = i;
    return 0;
oom:
    snprintf(err, err_cap, "statelog unit alloc");
    return -1;
}

/* After the first capture: split FIELD units whose bytes are large,
 * keeping a split only if its parts rebuild the sequential bytes. */
static int sl_plan_splits(tr_tick_statelog_t *log, tr_tick_checkpoint_t *ck)
{
    int32_t i;
    for (i = 0; i < log->nunits; i++) {
        sl_unit_t *u = &log->units[i];
        tr_ck_value_t *v;
        size_t n = 0;
        size_t m = 0;
        int32_t np;
        int32_t p0;
        int32_t k;
        char e[256];
        uint8_t *whole = NULL;
        size_t whole_cap = 0;
        uint8_t *joined = NULL;
        size_t joined_cap = 0;
        int same;
        if (u->kind != SL_U_FIELD)
            continue;
        v = &ck->bin_section[u->sec].fields[u->f].value;
        if (!sl_splittable(v) || v->n < 2)
            continue;
        if (sl_encode_into(&whole, &whole_cap, v, NULL, &n, e, sizeof(e)) != 0) {
            free(whole);
            continue;
        }
        if (n < (size_t)SL_SPLIT_BYTES) {
            free(whole);
            continue;
        }
        np = 1 + (v->n < SL_SPLIT_PARTS ? v->n : SL_SPLIT_PARTS);
        p0 = sl_add_parts(log, np);
        if (p0 < 0) {
            free(whole);
            return -1;
        }
        sl_parts_aim(log, p0, np, v);
        for (k = 0; k < np; k++)
            sl_part_task(log, NULL, p0 + k);
        same = sl_parts_join(log, p0, np, &joined, &joined_cap, &m) == 0 && m == n
            && memcmp(joined, whole, n) == 0;
        free(whole);
        free(joined);
        if (!same) {
            fprintf(stderr, "statelog: split of %s does not rebuild its bytes; not split\n",
                    ck->bin_section[u->sec].fields[u->f].name);
            for (k = 0; k < np; k++)
                log->parts[p0 + k].v = NULL;
            continue;
        }
        u->part0 = p0;
        u->nparts = np;
    }
    log->cap_nparts = log->nparts;
    return 0;
}

static int sl_worker_init(sl_worker_t *w)
{
    w->scratch_cap = (size_t)4 << 20;
    w->scratch = (uint8_t *)malloc(w->scratch_cap);
    w->tiles = (uint8_t *)malloc((size_t)TR_CK_CHUNK_SIZE * (size_t)TR_CK_CHUNK_SIZE
                                 * (size_t)TR_CK_TILE_BYTES);
    return w->scratch && w->tiles ? 0 : -1;
}

static void sl_worker_free(sl_worker_t *w)
{
    free(w->scratch);
    free(w->tiles);
    free(w->ranges);
}

/* Run tasks 0..task_n-1 until none are left. */
static void sl_drain(tr_tick_statelog_t *log, sl_worker_t *w)
{
    for (;;) {
        int32_t i = (int32_t)atomic_fetch_add(&log->next, 1);
        if (i >= log->task_n)
            return;
        log->task_fn(log, w, i);
    }
}

static void *sl_thread(void *arg)
{
    sl_worker_t *w = (sl_worker_t *)arg;
    tr_tick_statelog_t *log = w->log;
    uint64_t seen = 0;
    for (;;) {
        pthread_mutex_lock(&log->mu);
        while (!log->quit && log->gen == seen)
            pthread_cond_wait(&log->go, &log->mu);
        if (log->quit) {
            pthread_mutex_unlock(&log->mu);
            return NULL;
        }
        seen = log->gen;
        pthread_mutex_unlock(&log->mu);
        sl_drain(log, w);
        pthread_mutex_lock(&log->mu);
        if (--log->busy == 0)
            pthread_cond_signal(&log->done);
        pthread_mutex_unlock(&log->mu);
    }
}

static void sl_stop(tr_tick_statelog_t *log)
{
    int i;
    if (!log->started)
        return;
    pthread_mutex_lock(&log->mu);
    log->quit = 1;
    pthread_cond_broadcast(&log->go);
    pthread_mutex_unlock(&log->mu);
    for (i = 1; i < log->nthreads; i++)
        pthread_join(log->th[i], NULL);
    log->started = 0;
}

/* Workers[0] is the calling thread. */
static int sl_start(tr_tick_statelog_t *log)
{
    int i;
    sl_worker_t *w;
    if (pthread_mutex_init(&log->mu, NULL) != 0)
        return -1;
    if (log->nthreads <= 1)
        return 0;
    w = (sl_worker_t *)realloc(log->workers, (size_t)log->nthreads * sizeof(sl_worker_t));
    if (!w) {
        log->nthreads = 1;
        return 0;
    }
    log->workers = w;
    for (i = 1; i < log->nthreads; i++)
        memset(&log->workers[i], 0, sizeof(log->workers[i]));
    log->th = (pthread_t *)calloc((size_t)log->nthreads, sizeof(pthread_t));
    if (!log->th || pthread_cond_init(&log->go, NULL) != 0
        || pthread_cond_init(&log->done, NULL) != 0)
        goto single;
    for (i = 1; i < log->nthreads; i++) {
        log->workers[i].log = log;
        if (sl_worker_init(&log->workers[i]) != 0)
            goto single;
    }
    log->started = 1;
    for (i = 1; i < log->nthreads; i++) {
        if (pthread_create(&log->th[i], NULL, sl_thread, &log->workers[i]) != 0) {
            int n = log->nthreads;
            log->nthreads = i;
            sl_stop(log);
            log->nthreads = n;
            goto single;
        }
    }
    return 0;
single:
    /* Run on the calling thread; the output is the same. */
    for (i = 1; i < log->nthreads; i++) {
        if (log->workers)
            sl_worker_free(&log->workers[i]);
    }
    log->started = 0;
    log->nthreads = 1;
    return 0;
}

/* fn(i) for i in [0, n), on the pool when it runs. */
static void sl_parallel(tr_tick_statelog_t *log, int32_t n, sl_task_fn fn)
{
    int32_t i;
    if (n <= 0)
        return;
    if (!log->started) {
        for (i = 0; i < n; i++)
            fn(log, &log->workers[0], i);
        return;
    }
    pthread_mutex_lock(&log->mu);
    log->task_fn = fn;
    log->task_n = n;
    atomic_store(&log->next, 0);
    log->busy = log->nthreads - 1;
    log->gen++;
    pthread_cond_broadcast(&log->go);
    pthread_mutex_unlock(&log->mu);
    sl_drain(log, &log->workers[0]);
    pthread_mutex_lock(&log->mu);
    while (log->busy > 0)
        pthread_cond_wait(&log->done, &log->mu);
    pthread_mutex_unlock(&log->mu);
}

static void sl_ext_task(tr_tick_statelog_t *log, sl_worker_t *w, int32_t i)
{
    (void)w;
    log->ext_fn(log->ext_arg, i);
}

void tr_tick_statelog_par_for(void *ud, int32_t n, void (*fn)(void *arg, int32_t i), void *arg)
{
    tr_tick_statelog_t *log = (tr_tick_statelog_t *)ud;
    log->ext_fn = fn;
    log->ext_arg = arg;
    sl_parallel(log, n, sl_ext_task);
}

static void sl_unit_task(tr_tick_statelog_t *log, sl_worker_t *w, int32_t i)
{
    (void)sl_run_unit(log, log->cur_ck, &log->units[log->order[i]], w);
}

typedef struct {
    double cost;
    int32_t i;
} sl_rank_t;

static int sl_rank_cmp(const void *a, const void *b)
{
    const sl_rank_t *x = (const sl_rank_t *)a;
    const sl_rank_t *y = (const sl_rank_t *)b;
    if (x->cost != y->cost)
        return x->cost > y->cost ? -1 : 1;
    return x->i < y->i ? -1 : (x->i > y->i);
}

/* Most expensive units (last capture) first. */
static void sl_reorder(tr_tick_statelog_t *log)
{
    sl_rank_t *r = (sl_rank_t *)malloc((size_t)log->nunits * sizeof(*r));
    int32_t i;
    if (!r)
        return;
    for (i = 0; i < log->nunits; i++) {
        r[i].cost = log->units[i].cost;
        r[i].i = i;
    }
    qsort(r, (size_t)log->nunits, sizeof(*r), sl_rank_cmp);
    log->nearly = 0;
    log->nlate = 0;
    for (i = 0; i < log->nunits; i++) {
        sl_unit_t *u = &log->units[r[i].i];
        log->order[i] = r[i].i;
        if (log->early && log->late) {
            if ((u->kind == SL_U_FIELD && !u->nparts) || u->kind == SL_U_POOL)
                log->early[log->nearly++] = r[i].i;
            else
                log->late[log->nlate++] = r[i].i;
        }
    }
    free(r);
}

/* ---- prepare_statelog on the pool ---- */

/* Forget the chunk encodings of the last prepare. */
static void sl_fresh_clear(tr_tick_statelog_t *log)
{
    int32_t i;
    if (log->chunk_fresh) {
        for (i = 0; i < log->ndirty_chunks; i++)
            log->chunk_fresh[log->dirty_chunks[i]] = 0;
    }
    log->ndirty_chunks = 0;
}

/* Dirty tile chunk i of log->dirty_chunks: its digest, as
 * tr_tick_checkpoint_refresh_dirty_tiles. */
static void sl_chunk_task(tr_tick_statelog_t *log, sl_worker_t *w, int32_t i)
{
    tr_tick_checkpoint_t *ck = log->cur_ck;
    int32_t c = log->dirty_chunks[i];
    tr_ck_chunk_t *ch = &ck->chunks[c];
    uint8_t *buf = log->dirty_enc[i];
    size_t o = 0;
    int32_t x;
    int32_t y;
    (void)w;
    for (x = 0; x < ch->width; x++) {
        for (y = 0; y < ch->height; y++) {
            tr_tile_encode(&ck->world, tr_tile_id(&ck->world, ch->x + x, ch->y + y), buf + o);
            o += (size_t)TR_TILE_RECORD_BYTES;
        }
    }
    log->chunk_fresh[c] = i + 1;
    tr_ck_sha256(buf, o, ch->digest);
    tr_ck_hex32(ch->digest, ch->digest_hex);
    memcpy(ck->chunk_digest_cat + (size_t)c * (size_t)TR_CK_DIGEST_LEN, ch->digest,
           TR_CK_DIGEST_LEN);
}

/* Capture parts, prepare parts, dirty chunks, then the early units. */
static void sl_prep_task(tr_tick_statelog_t *log, sl_worker_t *w, int32_t i)
{
    if (i < log->cap_nparts) {
        sl_part_task(log, w, i);
        return;
    }
    i -= log->cap_nparts;
    if (i < log->prep_np) {
        sl_part_task(log, w, log->cap_nparts + i);
        return;
    }
    i -= log->prep_np;
    if (i < log->ndirty_chunks) {
        sl_chunk_task(log, w, i);
        return;
    }
    i -= log->ndirty_chunks;
    (void)sl_run_unit(log, log->cur_ck, &log->units[log->early[i]], w);
}

/* Point split fields' parts at their current values. */
static void sl_aim_capture_parts(tr_tick_statelog_t *log, tr_tick_checkpoint_t *ck)
{
    int32_t i;
    for (i = 0; i < log->nunits; i++) {
        sl_unit_t *u = &log->units[i];
        if (u->nparts
            && !sl_parts_aim(log, u->part0, u->nparts,
                             &ck->bin_section[u->sec].fields[u->f].value)) {
            int32_t k;
            for (k = 0; k < u->nparts; k++)
                log->parts[u->part0 + k].v = NULL;
        }
    }
}

static sl_pre_t *sl_add_pre(tr_tick_statelog_t *log, int32_t f, int32_t slot)
{
    sl_pre_t *p;
    if (log->npre == log->pre_cap) {
        int32_t cap = log->pre_cap ? log->pre_cap * 2 : 64;
        sl_pre_t *q = (sl_pre_t *)realloc(log->pre, (size_t)cap * sizeof(*q));
        if (!q)
            return NULL;
        memset(q + log->pre_cap, 0, (size_t)(cap - log->pre_cap) * sizeof(*q));
        log->pre = q;
        log->pre_cap = cap;
    }
    p = &log->pre[log->npre++];
    p->f = f;
    p->slot = slot;
    p->ok = 0;
    p->used = 0;
    p->bytes.n = 0;
    return p;
}

/* One value to splice: split in parts when it has many children. */
static int sl_plan_pre(tr_tick_statelog_t *log, int32_t f, int32_t slot, const tr_ck_value_t *v)
{
    sl_pre_t *p = sl_add_pre(log, f, slot);
    int32_t np;
    if (!p)
        return -1;
    np = sl_splittable(v) && v->n >= 2 ? 1 + (v->n < SL_SPLIT_PARTS ? v->n : SL_SPLIT_PARTS) : 0;
    p->nparts = 0;
    if (np) {
        p->part0 = sl_add_parts(log, np);
        if (p->part0 < 0)
            return -1;
        sl_parts_aim(log, p->part0, np, v);
        p->nparts = np;
        return 0;
    }
    /* A leaf: one part that is the whole value. */
    p->part0 = sl_add_parts(log, 1);
    if (p->part0 < 0)
        return -1;
    log->parts[p->part0].v = v;
    log->parts[p->part0].a = 0;
    log->parts[p->part0].b = 0;
    log->parts[p->part0].whole = 1;
    log->parts[p->part0].ok = 0;
    p->nparts = -1;
    return 0;
}

/* collections_splice_dirty asks for (f, slot) in its own order. */
static const uint8_t *sl_pre_lookup(void *ud, int32_t f, int32_t slot, size_t *n)
{
    tr_tick_statelog_t *log = (tr_tick_statelog_t *)ud;
    sl_pre_t *p;
    if (log->pre_next >= log->npre)
        return NULL;
    p = &log->pre[log->pre_next];
    if (p->f != f || p->slot != slot)
        return NULL;
    log->pre_next++;
    if (!p->ok)
        return NULL;
    p->used = 1;
    *n = p->bytes.n;
    return p->bytes.p;
}

/* First parallel prepare: each pre-encoded value against encode_value. */
static int sl_pre_check(tr_tick_statelog_t *log, const sl_pre_t *p)
{
    const tr_ck_value_t *v = log->parts[p->part0].v;
    ck_ctx ctx;
    bout_t enc;
    char e[256];
    uint8_t *ref = (uint8_t *)malloc(p->bytes.n ? p->bytes.n : 1);
    int same;
    if (!ref || !v) {
        free(ref);
        return -1;
    }
    memset(&ctx, 0, sizeof(ctx));
    ctx.err = e;
    ctx.err_cap = sizeof(e);
    memset(&enc, 0, sizeof(enc));
    enc.p = ref;
    enc.n = p->bytes.n;
    enc.ctx = &ctx;
    same = encode_value(&enc, v) == TR_CK_OK && enc.o == p->bytes.n
        && memcmp(ref, p->bytes.p, p->bytes.n) == 0;
    free(ref);
    return same ? 0 : -1;
}

int tr_tick_statelog_prepare(tr_tick_statelog_t *log, tr_tick_checkpoint_t *ck,
                             tr_ck_arena_t *arena, char *err, size_t err_cap)
{
    int32_t f;
    int32_t i;
    tr_ck_section_t *sec;
    if (!log || !ck)
        return TR_CK_ERR_ARG;
    if (log->first || !ck->pack_retain_ready || !ck->col_idx_ready || !log->started)
        return prepare_digest(ck, arena, err, err_cap, 0, NULL, NULL);
    log->cur_ck = ck;
    log->timing = log->ncap % SL_TIME_EVERY == 0;
    sl_fresh_clear(log);
    /* Dirty tile chunks. */
    if (ck->world_owned && ck->chunks && ck->chunk_count == log->nchunks
        && ck->world.tile_type && ck->chunk_digest_cat && ck->chunk_dirty
        && ck->chunk_dirty_any && log->dirty_chunks) {
        for (i = 0; i < ck->chunk_count; i++) {
            tr_ck_chunk_t *ch = &ck->chunks[i];
            if (!ck->chunk_dirty[i])
                continue;
            if ((size_t)ch->width * (size_t)ch->height * (size_t)TR_CK_TILE_BYTES
                > (size_t)TR_CK_CHUNK_SIZE * (size_t)TR_CK_CHUNK_SIZE * (size_t)TR_CK_TILE_BYTES) {
                log->ndirty_chunks = 0;
                break;
            }
            log->dirty_chunks[log->ndirty_chunks++] = i;
        }
        while (log->dirty_enc_n < log->ndirty_chunks) {
            uint8_t *q = (uint8_t *)malloc((size_t)TR_CK_CHUNK_SIZE * (size_t)TR_CK_CHUNK_SIZE
                                           * (size_t)TR_CK_TILE_BYTES);
            if (!q) {
                log->ndirty_chunks = 0;
                break;
            }
            log->dirty_enc[log->dirty_enc_n++] = q;
        }
    }
    /* Collections values collections_splice_dirty will encode, in its
     * order. */
    log->nparts = log->cap_nparts;
    log->npre = 0;
    log->pre_next = 0;
    for (f = 0; f < 16; f++)
        log->col_pre[f] = -1;
    sec = &ck->bin_section[3];
    for (f = 0; f < ck->col_nfields; f++) {
        int8_t pool = ck->col_pool[f];
        const uint8_t *dirty;
        int32_t dirty_n = 0;
        tr_ck_value_t *objs;
        int32_t obj_n = 0;
        int32_t n;
        int32_t s;
        if (pool == PACK_POOL_NONE) {
            if (collections_field_repack(ck, f) && f < sec->field_count) {
                if (sl_plan_pre(log, f, -1, &sec->fields[f].value) != 0)
                    goto plain;
                if (f < 16)
                    log->col_pre[f] = log->npre - 1;
            }
            continue;
        }
        dirty = pool_dirty(ck, pool, &dirty_n);
        objs = pool_objects(ck, pool, &obj_n);
        if (!dirty || !objs)
            continue;
        n = ck->col_nslots[f];
        if (n > dirty_n) n = dirty_n;
        if (n > obj_n) n = obj_n;
        for (s = 0; s < n; s++) {
            if (dirty[s] && sl_plan_pre(log, f, s, &objs[s]) != 0)
                goto plain;
        }
    }
    {
        int32_t nt;
        int32_t k;
        log->prep_np = log->nparts - log->cap_nparts;
        sl_aim_capture_parts(log, ck);
        nt = log->cap_nparts + log->prep_np + log->ndirty_chunks + log->nearly;
        sl_parallel(log, nt, sl_prep_task);
        log->early_done = 1;
        for (k = 0; k < log->npre; k++) {
            sl_pre_t *p = &log->pre[k];
            if (p->nparts == -1) {
                sl_part_t *pt = &log->parts[p->part0];
                size_t m = pt->buf.n;
                p->ok = pt->ok && sl_buf_reserve(&p->bytes, m ? m : 1) == 0;
                if (p->ok && m)
                    memcpy(p->bytes.p, pt->buf.p, m);
                p->bytes.n = m;
            } else {
                p->ok = sl_parts_join(log, p->part0, p->nparts, &p->bytes.p, &p->bytes.cap,
                                      &p->bytes.n) == 0;
            }
            if (p->ok && !log->pre_checked && sl_pre_check(log, p) != 0) {
                snprintf(err, err_cap, "statelog fast encoder differs from encode_value"
                         " (collections field %d slot %d)", (int)p->f, (int)p->slot);
                return TR_CK_ERR_SCHEMA;
            }
        }
        log->pre_checked = 1;
    }
    if (log->ndirty_chunks) {
        memset(ck->chunk_dirty, 0, (size_t)ck->chunk_count);
        ck->chunk_dirty_any = 0;
    }
    return prepare_digest(ck, arena, err, err_cap, 0, sl_pre_lookup, log);
plain:
    log->npre = 0;
    for (f = 0; f < 16; f++)
        log->col_pre[f] = -1;
    if (log->ndirty_chunks) {
        sl_parallel(log, log->ndirty_chunks, sl_chunk_task);
        memset(ck->chunk_dirty, 0, (size_t)ck->chunk_count);
        ck->chunk_dirty_any = 0;
    }
    return prepare_digest(ck, arena, err, err_cap, 0, NULL, NULL);
}

static FILE *sl_zstd(const char *dir, const char *name, const char *level)
{
    char cmd[8192];
    snprintf(cmd, sizeof(cmd), "zstd %s -q -f -o '%s/%s'", level, dir, name);
    return popen(cmd, "w");
}

tr_tick_statelog_t *tr_tick_statelog_open(const char *dir, const tr_tick_checkpoint_t *ck,
                                          char *err, size_t err_cap)
{
    tr_tick_statelog_t *log;
    if (!dir || !ck || strlen(dir) >= sizeof(log->dir)) {
        snprintf(err, err_cap, "statelog: bad arguments");
        return NULL;
    }
    if (mkdir_p(dir) != 0) {
        snprintf(err, err_cap, "statelog: mkdir %s failed", dir);
        return NULL;
    }
    log = (tr_tick_statelog_t *)calloc(1, sizeof(*log));
    if (!log)
        return NULL;
    memcpy(log->dir, dir, strlen(dir) + 1);
    log->first = 1;
    log->nthreads = 1;
    {
        int f;
        for (f = 0; f < 16; f++)
            log->col_pre[f] = -1;
    }
    log->workers = (sl_worker_t *)calloc(1, sizeof(sl_worker_t));
    if (log->workers) {
        log->workers[0].log = log;
        if (sl_worker_init(&log->workers[0]) != 0) {
            sl_worker_free(&log->workers[0]);
            free(log->workers);
            log->workers = NULL;
        }
    }
    /* No --long: tick 0 is about 350 MB raw and --long=27 compresses it
     * about 2x slower for an 8% smaller file. Single-threaded, so blocks
     * reach the file as they fill (statelog.py diff --follow reads them
     * during the replay). */
    log->state = sl_zstd(dir, "state.zst", "-3");
    log->events = sl_zstd(dir, "events.zst", "-3");
    if (!log->workers || !log->state || !log->events) {
        snprintf(err, err_cap, "statelog: could not start zstd in %s", dir);
        if (log->state) pclose(log->state);
        if (log->events) pclose(log->events);
        if (log->workers)
            sl_worker_free(&log->workers[0]);
        free(log->workers);
        free(log);
        return NULL;
    }
    sl_fi32(log, 0x314C534C);
    sl_fi32(log, 1);
    sl_fi32(log, ck->width);
    sl_fi32(log, ck->height);
    sl_fi32(log, ck->chunk_size);
    sl_fi32(log, TR_CK_TILE_BYTES);
    sl_fi32(log, 1);
    sl_fi32(log, 0);
    return log;
}

/* Base logs (tick_tape's fork server): detach after the base capture
 * closes the base stream and stops the encoder threads, keeping every key's
 * previous encoding; attach (in a forked child) opens a new stream in dir
 * whose first tick is a delta against the base. A reader takes the base
 * stream, then the new one (sldiff: DIR/base.txt). */
int tr_tick_statelog_detach(tr_tick_statelog_t *log)
{
    int rc = 0;
    if (!log)
        return -1;
    sl_stop(log);
    if (log->state && pclose(log->state) != 0)
        rc = -1;
    if (log->events && pclose(log->events) != 0)
        rc = -1;
    log->state = NULL;
    log->events = NULL;
    return rc;
}

int tr_tick_statelog_attach(tr_tick_statelog_t *log, const char *dir, const tr_tick_checkpoint_t *ck,
                            char *err, size_t err_cap)
{
    if (!log || !dir || !ck || strlen(dir) >= sizeof(log->dir)) {
        snprintf(err, err_cap, "statelog attach: bad arguments");
        return -1;
    }
    if (mkdir_p(dir) != 0) {
        snprintf(err, err_cap, "statelog: mkdir %s failed", dir);
        return -1;
    }
    memcpy(log->dir, dir, strlen(dir) + 1);
    log->state = sl_zstd(dir, "state.zst", "-3");
    log->events = sl_zstd(dir, "events.zst", "-3");
    if (!log->state || !log->events) {
        snprintf(err, err_cap, "statelog: could not start zstd in %s", dir);
        return -1;
    }
    log->failed = 0;
    log->quit = 0;
    if (log->nthreads > 1)
        (void)sl_start(log);
    sl_fi32(log, 0x314C534C);
    sl_fi32(log, 1);
    sl_fi32(log, ck->width);
    sl_fi32(log, ck->height);
    sl_fi32(log, ck->chunk_size);
    sl_fi32(log, TR_CK_TILE_BYTES);
    sl_fi32(log, 1);
    sl_fi32(log, 0);
    return 0;
}

void tr_tick_statelog_set_threads(tr_tick_statelog_t *log, int nthreads)
{
    if (!log || !log->first)
        return;
    log->nthreads = nthreads < 1 ? 1 : (nthreads > 256 ? 256 : nthreads);
}

void tr_tick_statelog_text(tr_tick_statelog_t *log, int32_t tick, const char *channel,
                           const char *text)
{
    uint8_t op = SL_OP_TEXT;
    size_t n;
    if (!log)
        return;
    fprintf(log->events, "%d\t%s\t%s\n", (int)tick, channel, text);
    sl_fput(log, &op, 1);
    n = strlen(channel);
    sl_fi32(log, (int32_t)n);
    sl_fput(log, channel, n);
    n = strlen(text);
    sl_fi32(log, (int32_t)n);
    sl_fput(log, text, n);
}

/* Write a unit's buffer to the stream and add up its counts; returns its
 * changed count. Tick 0 buffers are released (they hold full bodies). */
static int32_t sl_flush_unit(tr_tick_statelog_t *log, sl_unit_t *u)
{
    sl_fput(log, u->out.p, u->out.n);
    log->entries += u->entries;
    log->chunks += u->chunks;
    log->bytes_raw += u->bytes_raw;
    if (u->out.cap > ((size_t)4 << 20)) {
        free(u->out.p);
        u->out.p = NULL;
        u->out.cap = 0;
    }
    u->out.n = 0;
    return u->changed;
}

static void sl_tile0_task(tr_tick_statelog_t *log, sl_worker_t *w, int32_t i)
{
    (void)sl_run_unit(log, log->cur_ck, &log->units[log->tile0 + i], w);
}

static void sl_late_task(tr_tick_statelog_t *log, sl_worker_t *w, int32_t i)
{
    (void)sl_run_unit(log, log->cur_ck, &log->units[log->late[i]], w);
}

static void sl_part_capture_task(tr_tick_statelog_t *log, sl_worker_t *w, int32_t i)
{
    sl_part_task(log, w, i);
}

int tr_tick_statelog_capture(tr_tick_statelog_t *log, tr_tick_checkpoint_t *ck,
                             int32_t tick, int64_t rand_draws, uint64_t rand_state,
                             char *err, size_t err_cap)
{
    struct timespec t0;
    struct timespec t1;
    uint8_t op;
    int32_t changed = 0;
    int32_t i;
    int32_t ki = 0;
    int was_first;
    int early;
    if (!log || !ck)
        return -1;
    clock_gettime(CLOCK_MONOTONIC, &t0);
    if (err_cap)
        err[0] = 0;
    early = log->early_done && log->cur_ck == ck;
    if (!early)
        log->timing = log->ncap % SL_TIME_EVERY == 0;
    log->tick = tick;
    log->cur_ck = ck;
    if (!ck->pack_retain_ready || !ck->col_idx_ready) {
        snprintf(err, err_cap, "statelog: collections not packed (call prepare_statelog first)");
        return -1;
    }
    was_first = log->first;
    if (log->first) {
        int32_t nt0;
        if (sl_build_units(log, ck, err, err_cap) != 0)
            return -1;
        (void)sl_start(log);
        op = SL_OP_TICK;
        sl_fput(log, &op, 1);
        sl_fi32(log, tick);
        /* Sequential: grows the key table and fixes each unit's keys.
         * Each buffer goes to zstd as soon as it is full (tick 0 is the
         * whole state, about 350 MB raw). Tile units come last. */
        for (i = 0; i < log->nunits && log->units[i].kind != SL_U_TILES; i++) {
            sl_unit_t *u = &log->units[i];
            u->k0 = ki;
            if (sl_run_unit(log, ck, u, &log->workers[0]) != 0) {
                snprintf(err, err_cap, "%s", u->err);
                return -1;
            }
            ki += u->nk;
            changed += sl_flush_unit(log, u);
        }
        /* Tile units touch no keys: on the pool. */
        nt0 = i;
        log->tile0 = nt0;
        sl_parallel(log, log->nunits - nt0, sl_tile0_task);
        for (i = nt0; i < log->nunits; i++) {
            sl_unit_t *u = &log->units[i];
            if (u->failed) {
                snprintf(err, err_cap, "%s", u->err);
                return -1;
            }
            u->k0 = ki;
            changed += sl_flush_unit(log, u);
        }
    } else {
        int32_t f;
        for (f = 0; f < ck->col_nfields && f < 16; f++) {
            const char *name = tr_tick_packed_name(3, f);
            if (ck->col_pool[f] == PACK_POOL_NONE && name && sl_is_pool(name, strlen(name))
                && collections_field_repack(ck, f)
                && sl_col_table(log, ck, f, err, err_cap) != 0)
                return -1;
        }
        if (early) {
            /* prepare ran the parts and early units. */
            sl_parallel(log, log->nlate, sl_late_task);
        } else {
            /* Parts of split fields, then every unit. */
            sl_aim_capture_parts(log, ck);
            sl_parallel(log, log->cap_nparts, sl_part_capture_task);
            sl_parallel(log, log->nunits, sl_unit_task);
        }
    }
    if (!was_first) {
        for (i = 0; i < log->nunits; i++) {
            if (log->units[i].failed) {
                snprintf(err, err_cap, "%s", log->units[i].err);
                return -1;
            }
        }
        op = SL_OP_TICK;
        sl_fput(log, &op, 1);
        sl_fi32(log, tick);
        for (i = 0; i < log->nunits; i++)
            changed += sl_flush_unit(log, &log->units[i]);
    } else {
        log->nkeys = ki;
        log->first = 0;
        if (sl_plan_splits(log, ck) != 0) {
            snprintf(err, err_cap, "statelog split alloc");
            return -1;
        }
    }
    if (log->timing)
        sl_reorder(log);
    log->ncap++;
    sl_fresh_clear(log);
    log->early_done = 0;
    for (i = 0; i < 16; i++)
        log->col_pre[i] = -1;
    op = SL_OP_END;
    sl_fput(log, &op, 1);
    sl_fu64(log, (uint64_t)rand_draws);
    sl_fu64(log, rand_state);
    sl_fi32(log, 0);
    sl_fi32(log, 0);
    sl_fi32(log, changed);
    clock_gettime(CLOCK_MONOTONIC, &t1);
    log->encode_s += (double)(t1.tv_sec - t0.tv_sec) + (double)(t1.tv_nsec - t0.tv_nsec) * 1e-9;
    if (log->failed) {
        snprintf(err, err_cap, "statelog write failed");
        return -1;
    }
    return 0;
}

int tr_tick_statelog_close(tr_tick_statelog_t *log, tr_tick_checkpoint_t *ck,
                           const char *summary_json)
{
    int rc = log->failed;
    int32_t i;
    char path[4200];
    FILE *f;
    sl_stop(log);
    if (pclose(log->state) != 0)
        rc = 1;
    if (pclose(log->events) != 0)
        rc = 1;
    snprintf(path, sizeof(path), "%s/statelog.json", log->dir);
    f = fopen(path, "w");
    if (f) {
        fprintf(f, "{\n  \"format_version\": 1,\n  \"writer\": \"hellstone tick_tape\",\n"
                   "  \"entry_records\": %lld,\n  \"chunk_records\": %lld,\n"
                   "  \"bytes_raw\": %lld,\n  \"encode_ms\": %.3f%s%s\n}\n",
                (long long)log->entries, (long long)log->chunks, (long long)log->bytes_raw,
                log->encode_s * 1000.0, summary_json ? ",\n  " : "", summary_json ? summary_json : "");
        if (fclose(f) != 0)
            rc = 1;
    } else
        rc = 1;
    for (i = 0; i < log->nkeys; i++)
        free(log->prev[i]);
    free(log->prev);
    free(log->prev_n);
    for (i = 0; i < log->nchunks; i++)
        free(log->chunk_prev[i]);
    free(log->chunk_prev);
    free(log->chunk_digest);
    free(log->dirty_chunks);
    for (i = 0; i < log->dirty_enc_n; i++)
        free(log->dirty_enc[i]);
    free(log->dirty_enc);
    free(log->chunk_fresh);
    for (i = 0; i < log->nunits; i++) {
        sl_unit_t *u = &log->units[i];
        if (u->shadow) {
            int32_t k;
            for (k = 0; k < u->s1 - u->s0; k++)
                free(u->shadow[k].fields);
            free(u->shadow);
        }
        free(u->out.p);
    }
    free(log->units);
    free(log->order);
    free(log->early);
    free(log->late);
    for (i = 0; i < log->parts_cap; i++) {
        free(log->parts[i].buf.p);
        free(log->parts[i].ends);
    }
    for (i = 0; i < 16; i++)
        free(log->col_off[i]);
    free(log->parts);
    for (i = 0; i < log->pre_cap; i++)
        free(log->pre[i].bytes.p);
    free(log->pre);
    for (i = 0; i < log->nthreads; i++)
        sl_worker_free(&log->workers[i]);
    free(log->workers);
    free(log->th);
    if (ck) {
        for (i = 0; i < 16; i++) {
            free(ck->log_slot_touched[i]);
            ck->log_slot_touched[i] = NULL;
        }
    }
    free(log);
    return rc;
}

