/* sldiff: statelog.py diff in C (LSL1 state logs, statelog/state.zst).
 *
 *   sldiff A B [--start T] [--max N] [--keys K] [--ignore RE] [--follow DONE]
 *              [--dump DIR]
 *
 * A is the reference (normally the oracle). The rules are scripts/statelog.py
 * cmd_diff's: B's ticks are aligned to A's (A's earlier ticks applied first
 * when B starts later), keys are compared on the ticks A re-encoded them
 * (Observed: cold_period / hot_limit, hot pools by their active flag, liquid
 * slots by the live counters), and a difference on a key A had not
 * re-encoded waits until A does. Output lines are cmd_diff's; with --dump
 * each differing key's two encoded values go to DIR/N.a and DIR/N.b and its
 * line is "  @N KEY" (statelog.py diff prints the field-level lines from
 * those). Exit 1 when a divergence was shown, 0 otherwise, 2 on error.
 *
 * Streams both logs once, decompressing with libzstd and parsing in place;
 * no index needed. --follow DONE: B is still being written; wait for more
 * bytes until the file DONE exists.
 */
#define _POSIX_C_SOURCE 200809L
#include <errno.h>
#include <regex.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#include <zstd.h>

enum { OP_TICK = 1, OP_ENTRY = 2, OP_CHUNK = 3, OP_END = 4, OP_TEXT = 5 };
enum { FLAG_FULL = 1, FLAG_COLD = 2 };
#define MAGIC 0x314C534Cu

static void die(const char *m)
{
    fprintf(stderr, "sldiff: %s\n", m);
    exit(2);
}

static void *xmalloc(size_t n)
{
    void *p = malloc(n ? n : 1);
    if (!p)
        die("out of memory");
    return p;
}

static void *xrealloc(void *p, size_t n)
{
    p = realloc(p, n ? n : 1);
    if (!p)
        die("out of memory");
    return p;
}

/* ---- decompressed stream ---------------------------------------------- */

typedef struct {
    FILE *f;
    const char *path;
    const char *done; /* follow: the writer is finished once this exists */
    ZSTD_DStream *z;
    uint8_t *in;
    ZSTD_inBuffer ib;
    uint8_t *d; /* decompressed, unparsed bytes d[p..n) */
    size_t p, n, cap;
    int eof;
} stream_t;

static int file_exists(const char *p)
{
    struct stat st;
    return stat(p, &st) == 0;
}

static void nap(void)
{
    struct timespec ts = { 0, 5000000 };
    nanosleep(&ts, NULL);
}

static void st_open(stream_t *s, const char *path, const char *done)
{
    memset(s, 0, sizeof(*s));
    s->path = path;
    s->done = done;
    for (;;) {
        s->f = fopen(path, "rb");
        if (s->f)
            break;
        if (!done || file_exists(done)) {
            fprintf(stderr, "sldiff: cannot open %s: %s\n", path, strerror(errno));
            exit(2);
        }
        nap();
    }
    s->z = ZSTD_createDStream();
    ZSTD_initDStream(s->z);
    ZSTD_DCtx_setParameter(s->z, ZSTD_d_windowLogMax, 31);
    s->in = xmalloc(1 << 20);
    s->cap = 1 << 24;
    s->d = xmalloc(s->cap);
}

/* Make at least want bytes available at d[p]; 0 at the end of the stream. */
static int st_need(stream_t *s, size_t want)
{
    while (s->n - s->p < want) {
        ZSTD_outBuffer ob;
        size_t r;
        if (s->p > 0) {
            memmove(s->d, s->d + s->p, s->n - s->p);
            s->n -= s->p;
            s->p = 0;
        }
        if (s->cap - s->n < (1 << 20) || s->cap < want + (1 << 20)) {
            s->cap = (s->cap * 2 > want + (2 << 20)) ? s->cap * 2 : want + (2 << 20);
            s->d = xrealloc(s->d, s->cap);
        }
        if (s->ib.pos >= s->ib.size) {
            size_t got;
            if (s->eof)
                return 0;
            got = fread(s->in, 1, 1 << 20, s->f);
            if (got == 0) {
                if (s->done && !file_exists(s->done)) {
                    clearerr(s->f);
                    nap();
                    continue;
                }
                if (s->done) {
                    /* Done appeared: one more read for the tail. */
                    clearerr(s->f);
                    got = fread(s->in, 1, 1 << 20, s->f);
                }
                if (got == 0) {
                    s->eof = 1;
                    if (s->n - s->p < want)
                        return 0;
                    return 1;
                }
            }
            s->ib.src = s->in;
            s->ib.size = got;
            s->ib.pos = 0;
        }
        ob.dst = s->d + s->n;
        ob.size = s->cap - s->n;
        ob.pos = 0;
        r = ZSTD_decompressStream(s->z, &ob, &s->ib);
        if (ZSTD_isError(r)) {
            fprintf(stderr, "sldiff: %s: %s\n", s->path, ZSTD_getErrorName(r));
            exit(2);
        }
        s->n += ob.pos;
    }
    return 1;
}

static uint32_t rd32(const uint8_t *p)
{
    uint32_t v;
    memcpy(&v, p, 4);
    return v;
}

static int32_t rdi32(const uint8_t *p)
{
    int32_t v;
    memcpy(&v, p, 4);
    return v;
}

/* ---- keys and state ----------------------------------------------------- */

typedef struct {
    uint8_t *v;
    size_t n;
    int has;
} blob_t;

typedef struct {
    char *key;
    uint32_t hash;
    blob_t a, b;
    int32_t idx0;   /* position in A's sorted tick-0 keys, -1 if absent */
    uint8_t small;  /* Observed.small */
    uint8_t ign;    /* --ignore matched */
    uint8_t pending;
    uint32_t touched; /* tick stamp: touched by either log this tick */
    uint32_t touched_a;
    int32_t pool;   /* 0 none, 1 hot pool, 2 liquid, 3 liquidBuffer */
    int32_t slot;   /* liquid slot */
} key_t;

static key_t *K;
static int32_t nk, capk;
static int32_t *ht;
static uint32_t htcap;

static uint32_t hash_str(const char *s, size_t n)
{
    uint32_t h = 2166136261u;
    size_t i;
    for (i = 0; i < n; i++) {
        h ^= (uint8_t)s[i];
        h *= 16777619u;
    }
    return h ? h : 1;
}

static regex_t ign_re;
static int have_ign;

static const char *HOT[] = { "co:Main.npc[", "co:Main.item[", "co:Main.projectile[",
                             "co:Main.player[", "co:Main.dust[", "co:Main.gore[" };

static void ht_grow(void)
{
    uint32_t i, nc = htcap ? htcap * 2 : 1 << 16;
    int32_t *nt = xmalloc(sizeof(int32_t) * nc);
    for (i = 0; i < nc; i++)
        nt[i] = -1;
    for (i = 0; i < (uint32_t)nk; i++) {
        uint32_t j = K[i].hash & (nc - 1);
        while (nt[j] >= 0)
            j = (j + 1) & (nc - 1);
        nt[j] = (int32_t)i;
    }
    free(ht);
    ht = nt;
    htcap = nc;
}

static int32_t key_id(const uint8_t *s, size_t n)
{
    uint32_t h = hash_str((const char *)s, n), j;
    key_t *k;
    size_t i;
    if ((uint32_t)nk * 2 >= htcap)
        ht_grow();
    j = h & (htcap - 1);
    while (ht[j] >= 0) {
        k = &K[ht[j]];
        if (k->hash == h && strlen(k->key) == n && memcmp(k->key, s, n) == 0)
            return ht[j];
        j = (j + 1) & (htcap - 1);
    }
    if (nk == capk) {
        capk = capk ? capk * 2 : 1 << 15;
        K = xrealloc(K, sizeof(key_t) * (size_t)capk);
    }
    k = &K[nk];
    memset(k, 0, sizeof(*k));
    k->key = xmalloc(n + 1);
    memcpy(k->key, s, n);
    k->key[n] = 0;
    k->hash = h;
    k->idx0 = -1;
    for (i = 0; i < sizeof(HOT) / sizeof(HOT[0]); i++)
        if (strncmp(k->key, HOT[i], strlen(HOT[i])) == 0)
            k->pool = 1;
    if (strncmp(k->key, "wk:Main.liquid[", 15) == 0) {
        k->pool = 2;
        k->slot = atoi(k->key + 15);
    } else if (strncmp(k->key, "wk:Main.liquidBuffer[", 21) == 0) {
        k->pool = 3;
        k->slot = atoi(k->key + 21);
    }
    if (have_ign && regexec(&ign_re, k->key, 0, NULL, 0) == 0)
        k->ign = 1;
    ht[j] = nk;
    return nk++;
}

static void blob_apply(blob_t *b, int flags, uint32_t n, const uint8_t *body, uint32_t cnt)
{
    if (flags & FLAG_FULL) {
        b->v = xrealloc(b->v, n);
        memcpy(b->v, body, n);
        b->n = n;
        b->has = 1;
        return;
    }
    {
        uint32_t i;
        const uint8_t *p = body;
        if (!b->has)
            die("patch on an absent value");
        for (i = 0; i < cnt; i++) {
            uint32_t off = rd32(p), ln = rd32(p + 4);
            p += 8;
            if ((size_t)off + ln > b->n)
                die("patch past the value end");
            memcpy(b->v + off, p, ln);
            p += ln;
        }
    }
}

static int blob_eq(const blob_t *x, const blob_t *y)
{
    if (x->has != y->has)
        return 0;
    if (!x->has)
        return 1;
    return x->n == y->n && memcmp(x->v, y->v, x->n) == 0;
}

/* Tile chunks: (cx, cy) -> blob per log, touched stamp. */
typedef struct {
    int32_t cx, cy;
    blob_t a, b;
    uint32_t touched;
    int used;
} chunk_t;
static chunk_t *C;
static uint32_t ccap;
static int32_t cnt_chunks;

static chunk_t *chunk_get(int32_t cx, int32_t cy)
{
    uint32_t h, j;
    if ((uint32_t)cnt_chunks * 2 >= ccap) {
        uint32_t i, nc = ccap ? ccap * 2 : 1 << 12;
        chunk_t *nt = xmalloc(sizeof(chunk_t) * nc);
        memset(nt, 0, sizeof(chunk_t) * nc);
        for (i = 0; i < ccap; i++) {
            if (!C[i].used)
                continue;
            h = (uint32_t)C[i].cx * 73856093u ^ (uint32_t)C[i].cy * 19349663u;
            j = h & (nc - 1);
            while (nt[j].used)
                j = (j + 1) & (nc - 1);
            nt[j] = C[i];
        }
        free(C);
        C = nt;
        ccap = nc;
    }
    h = (uint32_t)cx * 73856093u ^ (uint32_t)cy * 19349663u;
    j = h & (ccap - 1);
    while (C[j].used) {
        if (C[j].cx == cx && C[j].cy == cy)
            return &C[j];
        j = (j + 1) & (ccap - 1);
    }
    C[j].used = 1;
    C[j].cx = cx;
    C[j].cy = cy;
    cnt_chunks++;
    return &C[j];
}

/* ---- value decoding (Dec in statelog.py), only what Observed needs ------ */

typedef struct {
    const uint8_t *d;
    size_t n, o;
    int bad;
} dec_t;

static int dn(dec_t *x, size_t k)
{
    if (x->bad || x->o + k > x->n) {
        x->bad = 1;
        return 0;
    }
    return 1;
}

static void d_str(dec_t *x)
{
    int32_t n;
    if (!dn(x, 4))
        return;
    n = rdi32(x->d + x->o);
    x->o += 4;
    if (n > 0 && dn(x, (size_t)n))
        x->o += (size_t)n;
}

static void d_skip(dec_t *x);

static void d_skip(dec_t *x)
{
    uint8_t k;
    if (!dn(x, 1))
        return;
    k = x->d[x->o++];
    switch (k) {
    case 0: return;
    case 1: case 2: case 3: if (dn(x, 1)) x->o += 1; return;
    case 4: case 5: if (dn(x, 2)) x->o += 2; return;
    case 6: case 7: case 10: if (dn(x, 4)) x->o += 4; return;
    case 8: case 9: case 11: if (dn(x, 8)) x->o += 8; return;
    case 12: d_str(x); return;
    case 13: d_str(x); if (dn(x, 4)) x->o += 4; return;
    case 14: {
        int32_t rank, i;
        int64_t total = 1;
        d_str(x);
        if (!dn(x, 4)) return;
        rank = rdi32(x->d + x->o);
        x->o += 4;
        for (i = 0; i < rank && !x->bad; i++) {
            if (!dn(x, 4)) return;
            total *= rdi32(x->d + x->o);
            x->o += 4;
        }
        for (; total > 0 && !x->bad; total--)
            d_skip(x);
        return;
    }
    case 15: case 16: case 17: {
        int32_t n;
        d_str(x);
        if (!dn(x, 4)) return;
        n = rdi32(x->d + x->o);
        x->o += 4;
        while (n-- > 0 && !x->bad)
            d_skip(x);
        return;
    }
    case 18: {
        int32_t n;
        d_str(x);
        if (!dn(x, 4)) return;
        n = rdi32(x->d + x->o);
        x->o += 4;
        while (n-- > 0 && !x->bad) {
            d_skip(x);
            d_skip(x);
        }
        return;
    }
    case 19: {
        int32_t n;
        d_str(x);
        if (!dn(x, 4)) return;
        n = rdi32(x->d + x->o);
        x->o += 4;
        while (n-- > 0 && !x->bad) {
            d_str(x);
            d_skip(x);
        }
        return;
    }
    case 20: if (dn(x, 8)) x->o += 8; return;
    case 21: if (dn(x, 4)) x->o += 4; return;
    case 22: if (dn(x, 16)) x->o += 16; return;
    case 23: if (dn(x, 8)) x->o += 8; return;
    case 24: if (dn(x, 16)) x->o += 16; return;
    case 25: if (dn(x, 4)) x->o += 4; return;
    case 26: d_skip(x); return;
    case 27: d_str(x); d_skip(x); d_skip(x); return;
    case 28: if (dn(x, 16)) x->o += 16; return;
    case 29: if (dn(x, 12)) x->o += 12; return;
    case 30: if (dn(x, 5)) x->o += 5; return;
    default: x->bad = 1; return;
    }
}

/* decode(raw) is an object whose "active" field is True. */
static int is_active(const blob_t *b)
{
    dec_t x;
    int32_t n;
    if (!b->has)
        return 0;
    x.d = b->v;
    x.n = b->n;
    x.o = 0;
    x.bad = 0;
    if (!dn(&x, 1) || x.d[x.o] != 19)
        return 0;
    x.o++;
    d_str(&x);
    if (!dn(&x, 4))
        return 0;
    n = rdi32(x.d + x.o);
    x.o += 4;
    while (n-- > 0 && !x.bad) {
        int32_t ln;
        if (!dn(&x, 4))
            return 0;
        ln = rdi32(x.d + x.o);
        x.o += 4;
        if (ln == 6 && dn(&x, 6) && memcmp(x.d + x.o, "active", 6) == 0) {
            x.o += 6;
            return dn(&x, 2) && x.d[x.o] == 1 && x.d[x.o + 1] == 1;
        }
        if (ln > 0 && dn(&x, (size_t)ln))
            x.o += (size_t)ln;
        d_skip(&x);
    }
    return 0;
}

/* Observed.count: decode(raw) as a number (0 when absent or not a number). */
static int64_t as_count(const blob_t *b)
{
    if (!b->has || b->n < 1)
        return 0;
    switch (b->v[0]) {
    case 2: return b->n >= 2 ? (int8_t)b->v[1] : 0;
    case 3: return b->n >= 2 ? b->v[1] : 0;
    case 4: { int16_t v; if (b->n < 3) return 0; memcpy(&v, b->v + 1, 2); return v; }
    case 5: { uint16_t v; if (b->n < 3) return 0; memcpy(&v, b->v + 1, 2); return v; }
    case 6: return b->n >= 5 ? rdi32(b->v + 1) : 0;
    case 7: return b->n >= 5 ? (int64_t)rd32(b->v + 1) : 0;
    case 8: case 9: { int64_t v; if (b->n < 9) return 0; memcpy(&v, b->v + 1, 8); return v; }
    default: return 0;
    }
}

/* ---- tick parsing ------------------------------------------------------- */

typedef struct {
    int32_t key; /* key id, or -1 for a chunk */
    int32_t cx, cy;
    int flags;
    uint32_t n, cnt;
    size_t body; /* offset in the tick buffer */
} rec_t;

typedef struct {
    int32_t tick;
    int64_t draws;
    uint64_t state;
    uint8_t *buf; /* copy of the tick's bytes */
    size_t blen, bcap;
    rec_t *r;
    int32_t nr, cr;
    int ok;
} tick_t;

typedef struct {
    stream_t s;
    int32_t width, height, chunk, tile_bytes, cold_period, hot_limit;
    /* A delta log (tick_tape's fork server): DIR/base.txt names the base
     * log; the base stream is read first, then this one. */
    char *next;
    const char *next_done;
} log_t;

static void log_open(log_t *l, const char *dir, const char *done)
{
    char path[4096];
    struct stat st;
    l->next = NULL;
    {
        /* A delta log names its base in base.txt (written before the
         * stream, so it is there for a followed log too once the
         * directory is). */
        char bp[4200], line[4096];
        FILE *bf;
        int tries;
        snprintf(bp, sizeof(bp), "%s/state.zst", dir);
        /* base.txt is written before state.zst: once state.zst is there,
         * so is base.txt for a delta log. */
        for (tries = 0; done && !file_exists(bp) && !file_exists(done) && tries < 1000000; tries++)
            nap();
        snprintf(bp, sizeof(bp), "%s/base.txt", dir);
        bf = fopen(bp, "r");
        if (bf) {
            if (fgets(line, sizeof(line), bf)) {
                size_t n = strlen(line);
                while (n && (line[n - 1] == '\n' || line[n - 1] == '\r'))
                    line[--n] = 0;
                snprintf(path, sizeof(path), "%s/state.zst", dir);
                l->next = strdup(path);
                l->next_done = done;
                fclose(bf);
                snprintf(path, sizeof(path), "%s/state.zst", line);
                st_open(&l->s, strdup(path), NULL);
                goto header;
            }
            fclose(bf);
        }
    }
    size_t dl = strlen(dir);
    /* A followed log's directory may not exist yet: a path not ending in
     * .zst is a statelog directory. */
    if ((stat(dir, &st) == 0 && S_ISDIR(st.st_mode))
        || (done && !(dl > 4 && strcmp(dir + dl - 4, ".zst") == 0)))
        snprintf(path, sizeof(path), "%s/state.zst", dir);
    else
        snprintf(path, sizeof(path), "%s", dir);
    st_open(&l->s, strdup(path), done);
header:
    if (!st_need(&l->s, 32))
        die("missing LSL1 header");
    {
        const uint8_t *h = l->s.d + l->s.p;
        if (rd32(h) != MAGIC || rd32(h + 4) != 1)
            die("not an LSL1 v1 stream");
        l->width = rdi32(h + 8);
        l->height = rdi32(h + 12);
        l->chunk = rdi32(h + 16);
        l->tile_bytes = rdi32(h + 20);
        l->cold_period = rdi32(h + 24);
        l->hot_limit = rdi32(h + 28);
    }
    l->s.p += 32;
}

static void tbuf_put(tick_t *t, const uint8_t *p, size_t n)
{
    if (t->blen + n > t->bcap) {
        t->bcap = (t->blen + n) * 2 + 4096;
        t->buf = xrealloc(t->buf, t->bcap);
    }
    memcpy(t->buf + t->blen, p, n);
    t->blen += n;
}

static rec_t *rec_new(tick_t *t)
{
    if (t->nr == t->cr) {
        t->cr = t->cr ? t->cr * 2 : 1024;
        t->r = xrealloc(t->r, sizeof(rec_t) * (size_t)t->cr);
    }
    return &t->r[t->nr++];
}

/* Read the next whole tick (TICK ... END); 0 at the end of the stream. */
static int read_tick(log_t *l, tick_t *t)
{
    stream_t *s = &l->s;
    int started = 0;
    t->nr = 0;
    t->blen = 0;
    t->ok = 0;
    for (;;) {
        uint8_t op;
        if (!st_need(s, 1)) {
            if (l->next && !started) {
                /* The base is done: the delta log goes on from its state. */
                ZSTD_freeDStream(s->z);
                fclose(s->f);
                st_open(s, l->next, l->next_done);
                l->next = NULL;
                if (!st_need(s, 32))
                    die("delta log without a header");
                s->p += 32;
                continue;
            }
            return 0;
        }
        op = s->d[s->p];
        if (op == OP_TICK) {
            if (!st_need(s, 5))
                die("truncated state log");
            t->tick = rdi32(s->d + s->p + 1);
            s->p += 5;
            started = 1;
        } else if (op == OP_ENTRY || op == OP_CHUNK) {
            size_t hdr, q;
            uint32_t n, cnt = 0;
            int flags;
            rec_t *r;
            int32_t kl = 0, cx = 0, cy = 0;
            if (op == OP_ENTRY) {
                if (!st_need(s, 5))
                    die("truncated state log");
                kl = rdi32(s->d + s->p + 1);
                if (!st_need(s, 5 + (size_t)kl + 5))
                    die("truncated state log");
                hdr = 5 + (size_t)kl;
            } else {
                if (!st_need(s, 14))
                    die("truncated state log");
                cx = rdi32(s->d + s->p + 1);
                cy = rdi32(s->d + s->p + 5);
                hdr = 9;
            }
            flags = s->d[s->p + hdr];
            n = rd32(s->d + s->p + hdr + 1);
            q = hdr + 5;
            if (flags & FLAG_FULL) {
                if (!st_need(s, q + n))
                    die("truncated state log");
            } else {
                uint32_t i;
                size_t qq;
                if (!st_need(s, q + 4))
                    die("truncated state log");
                cnt = rd32(s->d + s->p + q);
                qq = q + 4;
                for (i = 0; i < cnt; i++) {
                    if (!st_need(s, qq + 8))
                        die("truncated state log");
                    qq += 8 + rd32(s->d + s->p + qq + 4);
                }
                if (!st_need(s, qq))
                    die("truncated state log");
                n = (uint32_t)(qq - q - 4); /* body bytes of the patch list */
                q += 4;
            }
            r = rec_new(t);
            r->key = op == OP_ENTRY ? key_id(s->d + s->p + 5, (size_t)kl) : -1;
            r->cx = cx;
            r->cy = cy;
            r->flags = flags;
            r->cnt = cnt;
            r->n = (flags & FLAG_FULL) ? n : rd32(s->d + s->p + hdr + 1);
            r->body = t->blen;
            tbuf_put(t, s->d + s->p + q, (flags & FLAG_FULL) ? n : n);
            s->p += q + ((flags & FLAG_FULL) ? n : n);
        } else if (op == OP_TEXT) {
            int i;
            size_t q = 1;
            for (i = 0; i < 2; i++) {
                if (!st_need(s, q + 4))
                    die("truncated state log");
                q += 4 + (size_t)rdi32(s->d + s->p + q);
            }
            if (!st_need(s, q))
                die("truncated state log");
            s->p += q;
        } else if (op == OP_END) {
            if (!st_need(s, 29))
                die("truncated state log");
            memcpy(&t->draws, s->d + s->p + 1, 8);
            memcpy(&t->state, s->d + s->p + 9, 8);
            s->p += 29;
            if (!started)
                die("END without TICK");
            t->ok = 1;
            return 1;
        } else {
            fprintf(stderr, "sldiff: bad op %d\n", op);
            exit(2);
        }
    }
}

/* ---- the diff ------------------------------------------------------------ */

static uint32_t stamp = 1;

static int key_cmp(const void *x, const void *y)
{
    return strcmp(K[*(const int32_t *)x].key, K[*(const int32_t *)y].key);
}
static int32_t *small_keys;

static void first_tick(log_t *la, tick_t *t)
{
    /* Observed.first_tick: index of each tick-0 key in sorted order, and the
     * small set. */
    int32_t i, *ids = xmalloc(sizeof(int32_t) * (size_t)(t->nr ? t->nr : 1)), m = 0;
    for (i = 0; i < t->nr; i++) {
        rec_t *r = &t->r[i];
        key_t *k;
        if (r->key < 0)
            continue;
        k = &K[r->key];
        ids[m++] = r->key;
        if ((strncmp(k->key, "wg", 2) == 0 || strncmp(k->key, "co", 2) == 0
             || strncmp(k->key, "wk", 2) == 0 || strncmp(k->key, "rn", 2) == 0)
            && k->key[strlen(k->key) - 1] != '#' && !strchr(k->key, '[')
            && (int64_t)r->n <= (int64_t)la->hot_limit)
            k->small = 1;
    }
    /* sorted(keys): byte order of UTF-8 equals code point order. */
    qsort(ids, (size_t)m, sizeof(int32_t), key_cmp);
    for (i = 0; i < m; i++)
        K[ids[i]].idx0 = i;
    free(ids);
    (void)small_keys;
}

int main(int argc, char **argv)
{
    const char *A = NULL, *B = NULL, *follow = NULL, *dump = NULL, *ignore = NULL;
    int32_t start = 0, maxshow = 1, maxkeys = 25;
    log_t la, lb;
    tick_t ta, tb;
    int shown = 0, i, have_a = 0, a_end = 0;
    int32_t *pend = NULL, npend = 0, cpend = 0;
    int32_t *bad = NULL, cbad = 0;
    int32_t dumpn = 0;
    int first_seen = 0;
    int64_t liq_prev[2];
    int liq_touched[2];
    int32_t liq_counter[2];

    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--start") == 0 && i + 1 < argc)
            start = atoi(argv[++i]);
        else if (strcmp(argv[i], "--max") == 0 && i + 1 < argc)
            maxshow = atoi(argv[++i]);
        else if (strcmp(argv[i], "--keys") == 0 && i + 1 < argc)
            maxkeys = atoi(argv[++i]);
        else if (strcmp(argv[i], "--ignore") == 0 && i + 1 < argc)
            ignore = argv[++i];
        else if (strcmp(argv[i], "--follow") == 0 && i + 1 < argc)
            follow = argv[++i];
        else if (strcmp(argv[i], "--dump") == 0 && i + 1 < argc)
            dump = argv[++i];
        else if (!A)
            A = argv[i];
        else if (!B)
            B = argv[i];
        else
            die("usage: sldiff A B [--start T] [--max N] [--keys K] [--ignore RE] [--follow DONE] [--dump DIR]");
    }
    if (!A || !B)
        die("usage: sldiff A B [--start T] [--max N] [--keys K] [--ignore RE] [--follow DONE] [--dump DIR]");
    if (ignore) {
        if (regcomp(&ign_re, ignore, REG_EXTENDED | REG_NOSUB) != 0)
            die("bad --ignore regex");
        have_ign = 1;
    }
    log_open(&la, A, NULL);
    log_open(&lb, B, follow);
    memset(&ta, 0, sizeof(ta));
    memset(&tb, 0, sizeof(tb));
    liq_counter[0] = key_id((const uint8_t *)"wk:Liquid.numLiquid", 19);
    liq_counter[1] = key_id((const uint8_t *)"wk:LiquidBuffer.numLiquidBuffer", 31);

    while (read_tick(&lb, &tb)) {
        /* aligned(): advance A to B's tick, applying A's earlier ticks. */
        if (tb.tick < start) {
            for (i = 0; i < tb.nr; i++) {
                rec_t *r = &tb.r[i];
                blob_t *bl = r->key >= 0 ? &K[r->key].b : &chunk_get(r->cx, r->cy)->b;
                blob_apply(bl, r->flags, r->n, tb.buf + r->body, r->cnt);
            }
            continue;
        }
        for (;;) {
            if (!have_a) {
                if (a_end || !read_tick(&la, &ta)) {
                    a_end = 1;
                    goto done;
                }
                have_a = 1;
            }
            if (ta.tick == tb.tick)
                break;
            if (ta.tick > tb.tick) {
                printf("tick numbering differs: %d vs %d\n", ta.tick, tb.tick);
                return 2;
            }
            if (ta.tick == 0 && !first_seen) {
                first_tick(&la, &ta);
                first_seen = 1;
            }
            for (i = 0; i < ta.nr; i++) {
                rec_t *r = &ta.r[i];
                blob_t *bl = r->key >= 0 ? &K[r->key].a : &chunk_get(r->cx, r->cy)->a;
                blob_apply(bl, r->flags, r->n, ta.buf + r->body, r->cnt);
            }
            have_a = 0;
        }
        have_a = 0;
        /* The aligned pair (ta, tb). */
        if (ta.tick == 0 && !first_seen) {
            first_tick(&la, &ta);
            first_seen = 1;
        }
        stamp++;
        for (i = 0; i < 2; i++) {
            liq_prev[i] = 0;
            liq_touched[i] = 0;
        }
        for (i = 0; i < ta.nr; i++) {
            rec_t *r = &ta.r[i];
            if (r->key >= 0) {
                key_t *k = &K[r->key];
                int c;
                for (c = 0; c < 2; c++)
                    if (r->key == liq_counter[c]) {
                        liq_prev[c] = as_count(&k->a);
                        liq_touched[c] = 1;
                    }
                blob_apply(&k->a, r->flags, r->n, ta.buf + r->body, r->cnt);
                k->touched_a = stamp;
                k->touched = stamp;
            } else {
                chunk_t *ch = chunk_get(r->cx, r->cy);
                blob_apply(&ch->a, r->flags, r->n, ta.buf + r->body, r->cnt);
                ch->touched = stamp;
            }
        }
        for (i = 0; i < tb.nr; i++) {
            rec_t *r = &tb.r[i];
            if (r->key >= 0) {
                key_t *k = &K[r->key];
                blob_apply(&k->b, r->flags, r->n, tb.buf + r->body, r->cnt);
                k->touched = stamp;
            } else {
                chunk_t *ch = chunk_get(r->cx, r->cy);
                blob_apply(&ch->b, r->flags, r->n, tb.buf + r->body, r->cnt);
                ch->touched = stamp;
            }
        }
        if (ta.tick < start)
            continue;
        {
            /* Candidates: touched this tick, and the pending set. */
            int32_t nb = 0, j;
            int32_t period = la.cold_period;
            int64_t cnt_now[2] = { as_count(&K[liq_counter[0]].a), as_count(&K[liq_counter[1]].a) };
            int64_t cnt_prev[2] = { liq_touched[0] ? liq_prev[0] : 0, liq_touched[1] ? liq_prev[1] : 0 };
            int32_t nbadc = 0;
            int rngd;
            int32_t *cand = NULL, ncand = 0;
            for (j = 0; j < nk; j++)
                if (K[j].touched == stamp || K[j].pending)
                    ncand++;
            cand = xmalloc(sizeof(int32_t) * (size_t)(ncand ? ncand : 1));
            ncand = 0;
            for (j = 0; j < nk; j++)
                if (K[j].touched == stamp || K[j].pending)
                    cand[ncand++] = j;
            for (j = 0; j < ncand; j++) {
                key_t *k = &K[cand[j]];
                int chk;
                if (k->ign)
                    continue;
                if (blob_eq(&k->a, &k->b)) {
                    k->pending = 0;
                    continue;
                }
                if (period <= 1 || k->touched_a == stamp || k->small)
                    chk = 1;
                else if (k->idx0 >= 0 && k->idx0 % period == ta.tick % period)
                    chk = 1;
                else if (k->pool == 1)
                    chk = is_active(&k->a); /* not touched by A: prev == current */
                else if (k->pool == 2 || k->pool == 3) {
                    int c = k->pool - 2;
                    chk = k->slot < cnt_now[c] || k->slot < cnt_prev[c];
                } else
                    chk = 0;
                if (chk) {
                    if (nb == cbad) {
                        cbad = cbad ? cbad * 2 : 64;
                        bad = xrealloc(bad, sizeof(int32_t) * (size_t)cbad);
                    }
                    bad[nb++] = cand[j];
                    k->pending = 0;
                } else
                    k->pending = 1;
            }
            free(cand);
            for (j = 0; j < (int32_t)ccap; j++)
                if (C[j].used && C[j].touched == stamp && !blob_eq(&C[j].a, &C[j].b))
                    nbadc++;
            rngd = ta.draws != tb.draws || ta.state != tb.state;
            if (!nb && !nbadc && !rngd)
                continue;
            /* sorted(touched | pending): print in key order. */
            {
                int32_t a2, b2;
                for (a2 = 1; a2 < nb; a2++) {
                    int32_t v = bad[a2];
                    b2 = a2 - 1;
                    while (b2 >= 0 && strcmp(K[bad[b2]].key, K[v].key) > 0) {
                        bad[b2 + 1] = bad[b2];
                        b2--;
                    }
                    bad[b2 + 1] = v;
                }
            }
            printf("tick %d: %d entries and %d chunks differ", ta.tick, nb, nbadc);
            if (rngd)
                printf("; rand draws %lld vs %lld, state %016llx vs %016llx", (long long)ta.draws,
                       (long long)tb.draws, (unsigned long long)ta.state, (unsigned long long)tb.state);
            printf("\n");
            for (j = 0; j < nb && j < maxkeys; j++) {
                key_t *k = &K[bad[j]];
                if (!k->a.has || !k->b.has) {
                    printf("  %s: present only in %s\n", k->key, k->a.has ? "A" : "B");
                    continue;
                }
                if (dump) {
                    char p[4200];
                    FILE *f;
                    snprintf(p, sizeof(p), "%s/%d.a", dump, dumpn);
                    f = fopen(p, "wb");
                    if (!f)
                        die("cannot write --dump");
                    fwrite(k->a.v, 1, k->a.n, f);
                    fclose(f);
                    snprintf(p, sizeof(p), "%s/%d.b", dump, dumpn);
                    f = fopen(p, "wb");
                    if (!f)
                        die("cannot write --dump");
                    fwrite(k->b.v, 1, k->b.n, f);
                    fclose(f);
                    printf("  @%d %s\n", dumpn++, k->key);
                } else
                    printf("  %s: values differ (%zu vs %zu bytes)\n", k->key, k->a.n, k->b.n);
            }
            if (nb > maxkeys)
                printf("  ... %d more entries\n", nb - maxkeys);
            {
                int32_t shownc = 0;
                /* sorted chunk tuples */
                int32_t *cl = xmalloc(sizeof(int32_t) * (size_t)(nbadc ? nbadc : 1)), m = 0, a2, b2;
                for (j = 0; j < (int32_t)ccap; j++)
                    if (C[j].used && C[j].touched == stamp && !blob_eq(&C[j].a, &C[j].b))
                        cl[m++] = j;
                for (a2 = 1; a2 < m; a2++) {
                    int32_t v = cl[a2];
                    b2 = a2 - 1;
                    while (b2 >= 0 && (C[cl[b2]].cx > C[v].cx
                                       || (C[cl[b2]].cx == C[v].cx && C[cl[b2]].cy > C[v].cy))) {
                        cl[b2 + 1] = cl[b2];
                        b2--;
                    }
                    cl[b2 + 1] = v;
                }
                for (j = 0; j < m && shownc < 8; j++, shownc++)
                    printf("  tile chunk (%d, %d) differs\n", C[cl[j]].cx, C[cl[j]].cy);
                free(cl);
            }
            fflush(stdout);
            shown++;
            if (shown >= maxshow)
                return 1;
        }
    }
done:
    for (i = 0; i < nk; i++)
        if (K[i].pending)
            npend++;
    if (npend && !shown) {
        int32_t *pl = xmalloc(sizeof(int32_t) * (size_t)npend), m = 0, a2, b2;
        (void)cpend;
        (void)pend;
        for (i = 0; i < nk; i++)
            if (K[i].pending)
                pl[m++] = i;
        for (a2 = 1; a2 < m; a2++) {
            int32_t v = pl[a2];
            b2 = a2 - 1;
            while (b2 >= 0 && strcmp(K[pl[b2]].key, K[v].key) > 0) {
                pl[b2 + 1] = pl[b2];
                b2--;
            }
            pl[b2 + 1] = v;
        }
        printf("no observed divergence; %d keys differ only where A had not re-encoded them (e.g. [", npend);
        for (i = 0; i < m && i < 3; i++)
            printf("%s'%s'", i ? ", " : "", K[pl[i]].key);
        printf("])\n");
        free(pl);
    }
    if (!shown)
        printf("no divergence\n");
    return shown ? 1 : 0;
}
