/* gentable.c: Faithful C port of TableGen (gen_common.py).
 *
 * Generates byte-identical C tables (.h, .c, tables_*_dump.c) from oracle
 * JSONL dumps (tile_sets, wall_sets, npc_sets, proj_sets, item_sets).
 *
 * Usage:
 *   gentable --table NAME --dump PATH --out-c PATH --out-h PATH --out-dump PATH
 *            [--skip KEY ...] [--prefix PFX]
 */
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif

#include "jdom.h"
#include <openssl/sha.h>
#include <sys/stat.h>

typedef enum {
    K_NULL = 0,
    K_BOOL,
    K_NBOOL,
    K_I16,
    K_I32,
    K_NI32,
    K_U32,
    K_STR,
    K_NSTR,
    K_F32,
    K_F64,
    K_NF32,
    K_NF64,
    K_LIST_BOOL,
    K_LIST_I32,
    K_LIST_STR,
    K_LIST_NBOOL,
    K_OBJ,
    K_NOBJ
} kind_t;

typedef struct spec spec_t;
struct spec {
    kind_t kind;
    int nullable;
    char *key;
    char *ident;
    char *path;
    spec_t *obj_fields;
    size_t n_obj_fields;
};

typedef struct col col_t;
struct col {
    const spec_t *spec;
    uint8_t *u8;       /* BOOL (non-interned), present, or bit-packed bits */
    size_t n_u8;
    int8_t *i8;        /* NBOOL or LIST_NBOOL pool */
    size_t n_i8;
    int64_t *ints;     /* I16, I32, NI32, U32 */
    size_t n_ints;
    uint8_t *present;  /* NI32, NSTR, NF32, NF64, NOBJ (non-interned) */
    size_t n_present;
    uint32_t *off;     /* STR, NSTR, LIST_* */
    size_t n_off;
    uint32_t *count;   /* LIST_* */
    size_t n_count;
    uint64_t *fbits;   /* F32, F64, NF32, NF64 */
    size_t n_fbits;
    int32_t *pool_i32; /* LIST_I32 */
    uint32_t *pool_u32;/* LIST_STR */
    uint8_t *pool_u8;  /* LIST_BOOL */
    size_t n_pool;
    int16_t *idx;      /* OBJ, NOBJ (interned) */
    size_t n_idx;
    col_t *fields;     /* OBJ, NOBJ child columns (aligned with spec->obj_fields) */
    size_t n_fields;
};

/* ---- String table with open-addressing hash map ---- */
typedef struct {
    char *buf;
    size_t len, cap;
    uint32_t *ht_off; /* 0xFFFFFFFF = empty */
    size_t ht_cap;
    size_t ht_used;
} strtab_t;

static uint64_t fnv1a(const void *data, size_t len)
{
    const unsigned char *p = data;
    uint64_t h = 14695981039346656037ULL;
    for (size_t i = 0; i < len; i++) {
        h ^= p[i];
        h *= 1099511628211ULL;
    }
    return h;
}

static void strtab_rehash(strtab_t *st, size_t new_cap)
{
    uint32_t *nh = malloc(new_cap * sizeof(uint32_t));
    if (!nh) jdom_die("oom");
    memset(nh, 0xFF, new_cap * sizeof(uint32_t));
    size_t mask = new_cap - 1;
    for (size_t i = 0; i < st->ht_cap; i++) {
        uint32_t off = st->ht_off[i];
        if (off == 0xFFFFFFFFu) continue;
        const char *s = st->buf + off;
        size_t sl = strlen(s);
        size_t slot = (size_t)fnv1a(s, sl) & mask;
        while (nh[slot] != 0xFFFFFFFFu) slot = (slot + 1) & mask;
        nh[slot] = off;
    }
    free(st->ht_off);
    st->ht_off = nh;
    st->ht_cap = new_cap;
}

static void strtab_init(strtab_t *st)
{
    memset(st, 0, sizeof(*st));
    st->cap = 4096;
    st->buf = malloc(st->cap);
    if (!st->buf) jdom_die("oom");
    st->buf[0] = 0;
    st->len = 1;
    strtab_rehash(st, 1024);
    size_t slot = (size_t)fnv1a("", 0) & (st->ht_cap - 1);
    st->ht_off[slot] = 0;
    st->ht_used = 1;
}

static uint32_t strtab_add(strtab_t *st, const char *s, size_t slen)
{
    if (memchr(s, 0, slen) != NULL) jdom_die("string contains NUL");
    if (st->ht_used * 2 >= st->ht_cap) strtab_rehash(st, st->ht_cap * 2);
    size_t mask = st->ht_cap - 1;
    size_t slot = (size_t)fnv1a(s, slen) & mask;
    while (st->ht_off[slot] != 0xFFFFFFFFu) {
        uint32_t off = st->ht_off[slot];
        const char *ex = st->buf + off;
        if (strlen(ex) == slen && memcmp(ex, s, slen) == 0)
            return off;
        slot = (slot + 1) & mask;
    }
    uint32_t off = (uint32_t)st->len;
    while (st->len + slen + 1 > st->cap) {
        st->cap *= 2;
        st->buf = realloc(st->buf, st->cap);
        if (!st->buf) jdom_die("oom");
    }
    memcpy(st->buf + st->len, s, slen);
    st->buf[st->len + slen] = 0;
    st->len += slen + 1;
    st->ht_off[slot] = off;
    st->ht_used++;
    return off;
}

static void strtab_free(strtab_t *st)
{
    free(st->buf);
    free(st->ht_off);
}

/* ---- Generic byte-slice -> uint32_t intern map ---- */
typedef struct {
    unsigned char *key;
    size_t klen;
    uint32_t val;
} bmap_ent_t;

typedef struct {
    bmap_ent_t *ents;
    size_t cap, used;
} bmap_t;

static void bmap_rehash(bmap_t *m, size_t ncap)
{
    bmap_ent_t *ne = calloc(ncap, sizeof(bmap_ent_t));
    if (!ne) jdom_die("oom");
    size_t mask = ncap - 1;
    for (size_t i = 0; i < m->cap; i++) {
        if (!m->ents[i].key) continue;
        size_t slot = (size_t)fnv1a(m->ents[i].key, m->ents[i].klen) & mask;
        while (ne[slot].key) slot = (slot + 1) & mask;
        ne[slot] = m->ents[i];
    }
    free(m->ents);
    m->ents = ne;
    m->cap = ncap;
}

static void bmap_init(bmap_t *m)
{
    memset(m, 0, sizeof(*m));
    bmap_rehash(m, 256);
}

static int bmap_get_or_put(bmap_t *m, const void *key, size_t klen, uint32_t new_val, uint32_t *out_val)
{
    if (m->used * 2 >= m->cap) bmap_rehash(m, m->cap * 2);
    size_t mask = m->cap - 1;
    size_t slot = (size_t)fnv1a(key, klen) & mask;
    while (m->ents[slot].key) {
        if (m->ents[slot].klen == klen && memcmp(m->ents[slot].key, key, klen) == 0) {
            *out_val = m->ents[slot].val;
            return 0; /* existed */
        }
        slot = (slot + 1) & mask;
    }
    unsigned char *dup = malloc(klen ? klen : 1);
    if (!dup) jdom_die("oom");
    if (klen) memcpy(dup, key, klen);
    m->ents[slot].key = dup;
    m->ents[slot].klen = klen;
    m->ents[slot].val = new_val;
    m->used++;
    *out_val = new_val;
    return 1; /* inserted */
}

static void bmap_free(bmap_t *m)
{
    for (size_t i = 0; i < m->cap; i++) free(m->ents[i].key);
    free(m->ents);
}

/* ---- Helpers ---- */
static char *read_file_all(const char *path, size_t *out_len)
{
    FILE *f = fopen(path, "rb");
    if (!f) {
        fprintf(stderr, "FAIL gen_table: cannot open %s: %s\n", path, strerror(errno));
        exit(1);
    }
    if (fseek(f, 0, SEEK_END) != 0) jdom_die("seek");
    long n = ftell(f);
    if (n < 0) jdom_die("tell");
    rewind(f);
    char *buf = malloc((size_t)n + 1);
    if (!buf) jdom_die("oom");
    if (n > 0 && fread(buf, 1, (size_t)n, f) != (size_t)n) jdom_die("short read");
    buf[n] = 0;
    fclose(f);
    if (out_len) *out_len = (size_t)n;
    return buf;
}

static void sha256_hex(const char *buf, size_t len, char out[65])
{
    unsigned char md[SHA256_DIGEST_LENGTH];
    SHA256((const unsigned char *)buf, len, md);
    for (int i = 0; i < SHA256_DIGEST_LENGTH; i++)
        sprintf(out + i * 2, "%02x", md[i]);
    out[64] = 0;
}

static void write_if_changed(const char *path, const char *text, size_t len)
{
    FILE *ex = fopen(path, "rb");
    if (ex) {
        fseek(ex, 0, SEEK_END);
        long n = ftell(ex);
        if (n == (long)len) {
            rewind(ex);
            char *eb = malloc(len + 1);
            if (eb && (len == 0 || fread(eb, 1, len, ex) == len) && memcmp(eb, text, len) == 0) {
                free(eb);
                fclose(ex);
                return;
            }
            free(eb);
        }
        fclose(ex);
    }
    size_t plen = strlen(path);
    char *tmp = malloc(plen + 5);
    if (!tmp) jdom_die("oom");
    snprintf(tmp, plen + 5, "%s.tmp", path);
    FILE *f = fopen(tmp, "wb");
    if (!f) {
        fprintf(stderr, "FAIL gen_table: cannot write %s: %s\n", tmp, strerror(errno));
        exit(1);
    }
    if (len > 0 && fwrite(text, 1, len, f) != len) jdom_die("fwrite");
    if (fclose(f) != 0) jdom_die("fclose");
    if (rename(tmp, path) != 0) jdom_die("rename");
    free(tmp);
}

static char *c_ident(const char *key)
{
    size_t n = strlen(key);
    char *raw = malloc(n * 2 + 8);
    if (!raw) jdom_die("oom");
    size_t w = 0;
    int prev_alnum_lower = 0;
    for (size_t i = 0; i < n; i++) {
        unsigned char ch = (unsigned char)key[i];
        if (ch == '.' || !(isalnum(ch) || ch == '_')) {
            raw[w++] = '_';
            prev_alnum_lower = 0;
            continue;
        }
        if (isupper(ch) && prev_alnum_lower)
            raw[w++] = '_';
        raw[w++] = (char)tolower(ch);
        prev_alnum_lower = (islower(ch) || isdigit(ch));
    }
    raw[w] = 0;
    /* Collapse _+ and strip leading/trailing _ */
    char *out = malloc(w + 4);
    if (!out) jdom_die("oom");
    size_t ow = 0;
    for (size_t i = 0; i < w; i++) {
        if (raw[i] == '_') {
            if (ow > 0 && out[ow - 1] != '_') out[ow++] = '_';
        } else {
            out[ow++] = raw[i];
        }
    }
    while (ow > 0 && out[ow - 1] == '_') ow--;
    out[ow] = 0;
    free(raw);
    if (ow == 0) jdom_die("empty identifier");
    if (isdigit((unsigned char)out[0])) {
        memmove(out + 2, out, ow + 1);
        out[0] = 'f';
        out[1] = '_';
    }
    return out;
}

static int is_float_token(const jval_t *v)
{
    if (!v || v->type != J_OBJ || v->u.obj.n != 2) return 0;
    const jval_t *b = j_obj_get(v, "bits");
    const jval_t *val = j_obj_get(v, "value");
    if (!b || !val || b->type != J_STR) return 0;
    return b->u.str.len == 8 || b->u.str.len == 16;
}

static int float_width(const jval_t *v)
{
    const jval_t *b = j_obj_get(v, "bits");
    if (b->u.str.len == 8) return 32;
    if (b->u.str.len == 16) return 64;
    jdom_die("float bits length not 8 or 16");
    return 0;
}

static uint64_t parse_hex_bits(const char *s)
{
    char *ep = NULL;
    errno = 0;
    uint64_t v = strtoull(s, &ep, 16);
    if (errno || ep == s || *ep != 0) jdom_die("invalid float bits");
    return v;
}

static int cmp_str_ptr(const void *a, const void *b)
{
    return strcmp(*(const char *const *)a, *(const char *const *)b);
}

static int cmp_jkv(const void *a, const void *b)
{
    return strcmp(((const jkv_t *)a)->key, ((const jkv_t *)b)->key);
}

/* Canonical compact sorted-key JSON for object interning (matches json.dumps(v, sort_keys=True, separators=(",",":"))). */
static void canon_json(FILE *f, const jval_t *v)
{
    switch (v->type) {
        case J_NULL: fputs("null", f); break;
        case J_BOOL: fputs(v->u.b ? "true" : "false", f); break;
        case J_INT: fprintf(f, "%lld", (long long)v->u.i); break;
        case J_NUM: fputs(v->u.str.s, f); break;
        case J_STR:
            fputc('"', f);
            for (size_t i = 0; i < v->u.str.len; i++) {
                unsigned char c = (unsigned char)v->u.str.s[i];
                if (c == '"' || c == '\\') { fputc('\\', f); fputc((char)c, f); }
                else if (c == '\n') fputs("\\n", f);
                else if (c == '\r') fputs("\\r", f);
                else if (c == '\t') fputs("\\t", f);
                else if (c < 0x20) fprintf(f, "\\u%04x", (unsigned)c);
                else fputc((char)c, f);
            }
            fputc('"', f);
            break;
        case J_ARR:
            fputc('[', f);
            for (size_t i = 0; i < v->u.arr.n; i++) {
                if (i) fputc(',', f);
                canon_json(f, v->u.arr.items[i]);
            }
            fputc(']', f);
            break;
        case J_OBJ: {
            size_t n = v->u.obj.n;
            jkv_t *sorted = n ? malloc(n * sizeof(jkv_t)) : NULL;
            if (n) {
                memcpy(sorted, v->u.obj.kvs, n * sizeof(jkv_t));
                qsort(sorted, n, sizeof(jkv_t), cmp_jkv);
            }
            fputc('{', f);
            for (size_t i = 0; i < n; i++) {
                if (i) fputc(',', f);
                fprintf(f, "\"%s\":", sorted[i].key);
                canon_json(f, sorted[i].val);
            }
            fputc('}', f);
            free(sorted);
            break;
        }
    }
}

/* ---- Type inference ---- */
static void infer_from_values(const jval_t **vals, size_t nvals, const char *path, int allow_i16, spec_t *out)
{
    memset(out, 0, sizeof(*out));
    out->path = strdup(path);
    int has_null = 0, has_bool = 0, has_int = 0, has_str = 0, has_list = 0, has_obj = 0, has_f32 = 0, has_f64 = 0;
    int64_t lo = INT64_MAX, hi = INT64_MIN;
    int lb = 0, li = 0, ls = 0, ln = 0, lother = 0;

    char **obj_keys = NULL;
    size_t n_obj_keys = 0;

    for (size_t i = 0; i < nvals; i++) {
        const jval_t *v = vals[i];
        if (!v || v->type == J_NULL) { has_null = 1; continue; }
        if (v->type == J_BOOL) { has_bool = 1; continue; }
        if (v->type == J_INT) {
            has_int = 1;
            if (v->u.i < lo) lo = v->u.i;
            if (v->u.i > hi) hi = v->u.i;
            continue;
        }
        if (v->type == J_STR) { has_str = 1; continue; }
        if (v->type == J_ARR) {
            has_list = 1;
            for (size_t j = 0; j < v->u.arr.n; j++) {
                const jval_t *el = v->u.arr.items[j];
                if (el->type == J_BOOL) lb = 1;
                else if (el->type == J_INT) li = 1;
                else if (el->type == J_STR) ls = 1;
                else if (el->type == J_NULL) ln = 1;
                else lother = 1;
            }
            continue;
        }
        if (is_float_token(v)) {
            if (float_width(v) == 32) has_f32 = 1;
            else has_f64 = 1;
            continue;
        }
        if (v->type == J_OBJ) {
            has_obj = 1;
            size_t kn = v->u.obj.n;
            char **ks = kn ? malloc(kn * sizeof(char *)) : NULL;
            for (size_t j = 0; j < kn; j++) ks[j] = v->u.obj.kvs[j].key;
            if (kn) qsort(ks, kn, sizeof(char *), cmp_str_ptr);
            if (!obj_keys && n_obj_keys == 0) {
                obj_keys = ks;
                n_obj_keys = kn;
            } else {
                if (kn != n_obj_keys) jdom_die("object key sets differ");
                for (size_t j = 0; j < kn; j++) {
                    if (strcmp(ks[j], obj_keys[j]) != 0) jdom_die("object key sets differ");
                }
                free(ks);
            }
            continue;
        }
        jdom_die("unsupported JSON value type");
    }

    int ntrue = has_bool + has_int + has_str + has_list + has_obj + has_f32 + has_f64;
    out->nullable = has_null;
    if (ntrue == 0) { out->kind = K_NULL; free(obj_keys); return; }
    if (has_bool && ntrue == 1) { out->kind = has_null ? K_NBOOL : K_BOOL; free(obj_keys); return; }
    if (has_int && ntrue == 1) {
        if (has_null) {
            if (lo < -2147483648LL || hi > 2147483647LL) jdom_die("nullable int out of int32");
            out->kind = K_NI32;
        } else if (lo >= 0 && hi > 2147483647LL) {
            if (hi > 4294967295LL) jdom_die("int out of uint32");
            out->kind = K_U32;
        } else if (allow_i16 && lo >= -32768 && hi <= 32767) {
            out->kind = K_I16;
        } else if (lo >= -2147483648LL && hi <= 2147483647LL) {
            out->kind = K_I32;
        } else if (lo >= 0 && hi <= 4294967295LL) {
            out->kind = K_U32;
        } else {
            jdom_die("int out of range");
        }
        free(obj_keys);
        return;
    }
    if (has_str && ntrue == 1) { out->kind = has_null ? K_NSTR : K_STR; free(obj_keys); return; }
    if (has_f32 && ntrue == 1) { out->kind = has_null ? K_NF32 : K_F32; free(obj_keys); return; }
    if (has_f64 && ntrue == 1) { out->kind = has_null ? K_NF64 : K_F64; free(obj_keys); return; }
    if (has_list && ntrue == 1) {
        if (has_null || lother) jdom_die("unsupported list kind");
        if (lb && !li && !ls && !ln) out->kind = K_LIST_BOOL;
        else if (li && !lb && !ls && !ln) out->kind = K_LIST_I32;
        else if (ls && !lb && !li && !ln) out->kind = K_LIST_STR;
        else if ((lb || ln) && !li && !ls) out->kind = K_LIST_NBOOL;
        else jdom_die("unsupported list element kinds");
        free(obj_keys);
        return;
    }
    if (has_obj && ntrue == 1) {
        out->kind = has_null ? K_NOBJ : K_OBJ;
        out->n_obj_fields = n_obj_keys;
        out->obj_fields = calloc(n_obj_keys, sizeof(spec_t));
        const jval_t **child_vals = malloc(nvals * sizeof(jval_t *));
        for (size_t fi = 0; fi < n_obj_keys; fi++) {
            size_t cn = 0;
            for (size_t i = 0; i < nvals; i++) {
                if (vals[i] && vals[i]->type == J_OBJ)
                    child_vals[cn++] = j_obj_get(vals[i], obj_keys[fi]);
            }
            char cpath[512];
            snprintf(cpath, sizeof(cpath), "%s.%s", path, obj_keys[fi]);
            infer_from_values(child_vals, cn, cpath, 0, &out->obj_fields[fi]);
            out->obj_fields[fi].key = strdup(obj_keys[fi]);
            out->obj_fields[fi].ident = c_ident(obj_keys[fi]);
        }
        free(child_vals);
        free(obj_keys);
        return;
    }
    jdom_die("mixed kinds not represented");
}

/* ---- Build columns ---- */
static void store_spec(strtab_t *st, const spec_t *spec, const jval_t **vals, size_t nvals, int intern_objects, col_t *col)
{
    memset(col, 0, sizeof(*col));
    col->spec = spec;
    kind_t k = spec->kind;

    if (k == K_BOOL) {
        if (intern_objects) {
            size_t nb = (nvals + 7) / 8;
            col->u8 = calloc(nb ? nb : 1, 1);
            col->n_u8 = nb;
            for (size_t i = 0; i < nvals; i++) {
                if (vals[i] && vals[i]->type == J_BOOL && vals[i]->u.b)
                    col->u8[i >> 3] |= (uint8_t)(1u << (i & 7));
            }
        } else {
            col->u8 = calloc(nvals ? nvals : 1, 1);
            col->n_u8 = nvals;
            for (size_t i = 0; i < nvals; i++)
                col->u8[i] = (vals[i] && vals[i]->type == J_BOOL && vals[i]->u.b) ? 1 : 0;
        }
    } else if (k == K_NBOOL) {
        col->i8 = malloc((nvals ? nvals : 1) * sizeof(int8_t));
        col->n_i8 = nvals;
        for (size_t i = 0; i < nvals; i++) {
            if (!vals[i] || vals[i]->type == J_NULL) col->i8[i] = -1;
            else col->i8[i] = vals[i]->u.b ? 1 : 0;
        }
    } else if (k == K_I16 || k == K_I32 || k == K_U32) {
        col->ints = calloc(nvals ? nvals : 1, sizeof(int64_t));
        col->n_ints = nvals;
        for (size_t i = 0; i < nvals; i++)
            col->ints[i] = (vals[i] && vals[i]->type == J_INT) ? vals[i]->u.i : 0;
    } else if (k == K_NI32) {
        col->present = calloc(nvals ? nvals : 1, 1);
        col->ints = calloc(nvals ? nvals : 1, sizeof(int64_t));
        col->n_present = col->n_ints = nvals;
        for (size_t i = 0; i < nvals; i++) {
            if (vals[i] && vals[i]->type == J_INT) {
                col->present[i] = 1;
                col->ints[i] = vals[i]->u.i;
            }
        }
    } else if (k == K_STR || k == K_NSTR) {
        col->off = calloc(nvals ? nvals : 1, sizeof(uint32_t));
        col->present = calloc(nvals ? nvals : 1, 1);
        col->n_off = col->n_present = nvals;
        for (size_t i = 0; i < nvals; i++) {
            if (vals[i] && vals[i]->type == J_STR) {
                col->off[i] = strtab_add(st, vals[i]->u.str.s, vals[i]->u.str.len);
                col->present[i] = 1;
            }
        }
    } else if (k == K_F32 || k == K_F64 || k == K_NF32 || k == K_NF64) {
        col->fbits = calloc(nvals ? nvals : 1, sizeof(uint64_t));
        col->present = calloc(nvals ? nvals : 1, 1);
        col->n_fbits = col->n_present = nvals;
        for (size_t i = 0; i < nvals; i++) {
            if (vals[i] && vals[i]->type != J_NULL) {
                col->fbits[i] = parse_hex_bits(j_obj_get(vals[i], "bits")->u.str.s);
                col->present[i] = 1;
            }
        }
    } else if (k == K_LIST_BOOL || k == K_LIST_I32 || k == K_LIST_STR || k == K_LIST_NBOOL) {
        col->off = calloc(nvals ? nvals : 1, sizeof(uint32_t));
        col->count = calloc(nvals ? nvals : 1, sizeof(uint32_t));
        col->n_off = col->n_count = nvals;
        size_t pcap = 64;
        if (k == K_LIST_BOOL) col->pool_u8 = malloc(pcap);
        else if (k == K_LIST_NBOOL) col->i8 = malloc(pcap);
        else if (k == K_LIST_I32) col->pool_i32 = malloc(pcap * sizeof(int32_t));
        else col->pool_u32 = malloc(pcap * sizeof(uint32_t));

        bmap_t intern;
        bmap_init(&intern);
        for (size_t i = 0; i < nvals; i++) {
            const jval_t *a = vals[i];
            size_t an = a->u.arr.n;
            uint32_t off = 0;
            if (k == K_LIST_BOOL) {
                uint8_t *t = an ? malloc(an) : NULL;
                for (size_t j = 0; j < an; j++) t[j] = a->u.arr.items[j]->u.b ? 1 : 0;
                if (bmap_get_or_put(&intern, t, an, (uint32_t)col->n_pool, &off)) {
                    while (col->n_pool + an > pcap) { pcap *= 2; col->pool_u8 = realloc(col->pool_u8, pcap); }
                    if (an) memcpy(col->pool_u8 + col->n_pool, t, an);
                    col->n_pool += an;
                }
                free(t);
            } else if (k == K_LIST_NBOOL) {
                int8_t *t = an ? malloc(an) : NULL;
                for (size_t j = 0; j < an; j++) {
                    const jval_t *el = a->u.arr.items[j];
                    t[j] = (el->type == J_NULL) ? -1 : (el->u.b ? 1 : 0);
                }
                if (bmap_get_or_put(&intern, t, an, (uint32_t)col->n_pool, &off)) {
                    while (col->n_pool + an > pcap) { pcap *= 2; col->i8 = realloc(col->i8, pcap); }
                    if (an) memcpy(col->i8 + col->n_pool, t, an);
                    col->n_pool += an;
                }
                free(t);
            } else if (k == K_LIST_I32) {
                int32_t *t = an ? malloc(an * sizeof(int32_t)) : NULL;
                for (size_t j = 0; j < an; j++) t[j] = (int32_t)a->u.arr.items[j]->u.i;
                if (bmap_get_or_put(&intern, t, an * sizeof(int32_t), (uint32_t)col->n_pool, &off)) {
                    while (col->n_pool + an > pcap) { pcap *= 2; col->pool_i32 = realloc(col->pool_i32, pcap * sizeof(int32_t)); }
                    if (an) memcpy(col->pool_i32 + col->n_pool, t, an * sizeof(int32_t));
                    col->n_pool += an;
                }
                free(t);
            } else {
                uint32_t *t = an ? malloc(an * sizeof(uint32_t)) : NULL;
                for (size_t j = 0; j < an; j++) {
                    const jval_t *el = a->u.arr.items[j];
                    t[j] = strtab_add(st, el->u.str.s, el->u.str.len);
                }
                if (bmap_get_or_put(&intern, t, an * sizeof(uint32_t), (uint32_t)col->n_pool, &off)) {
                    while (col->n_pool + an > pcap) { pcap *= 2; col->pool_u32 = realloc(col->pool_u32, pcap * sizeof(uint32_t)); }
                    if (an) memcpy(col->pool_u32 + col->n_pool, t, an * sizeof(uint32_t));
                    col->n_pool += an;
                }
                free(t);
            }
            col->off[i] = off;
            col->count[i] = (uint32_t)an;
        }
        bmap_free(&intern);
    } else if (k == K_OBJ || k == K_NOBJ) {
        const jval_t **aligned = NULL;
        size_t n_aligned = 0;
        if (intern_objects) {
            col->idx = malloc((nvals ? nvals : 1) * sizeof(int16_t));
            col->n_idx = nvals;
            aligned = malloc((nvals ? nvals : 1) * sizeof(jval_t *));
            bmap_t intern;
            bmap_init(&intern);
            for (size_t i = 0; i < nvals; i++) {
                if (!vals[i] || vals[i]->type == J_NULL) {
                    col->idx[i] = -1;
                    continue;
                }
                char *sig = NULL;
                size_t slen = 0;
                FILE *mf = open_memstream(&sig, &slen);
                canon_json(mf, vals[i]);
                fclose(mf);
                uint32_t uix = 0;
                if (bmap_get_or_put(&intern, sig, slen, (uint32_t)n_aligned, &uix)) {
                    aligned[n_aligned++] = vals[i];
                }
                free(sig);
                col->idx[i] = (int16_t)uix;
            }
            bmap_free(&intern);
        } else {
            col->present = calloc(nvals ? nvals : 1, 1);
            col->n_present = nvals;
            for (size_t i = 0; i < nvals; i++)
                col->present[i] = (vals[i] && vals[i]->type != J_NULL) ? 1 : 0;
            aligned = vals;
            n_aligned = nvals;
        }
        col->n_fields = spec->n_obj_fields;
        col->fields = calloc(spec->n_obj_fields, sizeof(col_t));
        const jval_t **cvals = malloc((n_aligned ? n_aligned : 1) * sizeof(jval_t *));
        for (size_t fi = 0; fi < spec->n_obj_fields; fi++) {
            const char *fk = spec->obj_fields[fi].key;
            for (size_t i = 0; i < n_aligned; i++)
                cvals[i] = (aligned[i] && aligned[i]->type == J_OBJ) ? j_obj_get(aligned[i], fk) : NULL;
            store_spec(st, &spec->obj_fields[fi], cvals, n_aligned, 0, &col->fields[fi]);
        }
        free(cvals);
        if (intern_objects) free(aligned);
    }
}

/* ---- Code emitters ---- */
static void emit_c_escaped(FILE *f, const char *s)
{
    fputc('"', f);
    for (const unsigned char *p = (const unsigned char *)s; *p; ) {
        unsigned cp = 0;
        if (*p < 0x80) { cp = *p++; }
        else if ((*p & 0xE0) == 0xC0) { cp = ((*p & 0x1Fu) << 6) | (p[1] & 0x3Fu); p += 2; }
        else if ((*p & 0xF0) == 0xE0) { cp = ((*p & 0x0Fu) << 12) | ((p[1] & 0x3Fu) << 6) | (p[2] & 0x3Fu); p += 3; }
        else { cp = ((*p & 0x07u) << 18) | ((p[1] & 0x3Fu) << 12) | ((p[2] & 0x3Fu) << 6) | (p[3] & 0x3Fu); p += 4; }
        if (cp == '\\') fputs("\\\\", f);
        else if (cp == '"') fputs("\\\"", f);
        else if (cp == '\n') fputs("\\n", f);
        else if (cp == '\r') fputs("\\r", f);
        else if (cp == '\t') fputs("\\t", f);
        else if (cp < 32 || cp > 126) fprintf(f, "\\x%02x", cp);
        else fputc((char)cp, f);
    }
    fputs("\\0\"", f);
}

static void emit_strtab(FILE *f, const strtab_t *st)
{
    fputs("static const char strtab[] =\n", f);
    size_t i = 0;
    int first = 1;
    while (i < st->len) {
        if (!first) fputc('\n', f);
        first = 0;
        fputs("    ", f);
        emit_c_escaped(f, st->buf + i);
        i += strlen(st->buf + i) + 1;
    }
    fputs(";\n\n", f);
}

static void emit_u8_arr(FILE *f, const char *typ, const char *name, const uint8_t *v, size_t n, int hex)
{
    if (n == 0) { fprintf(f, "static const %s %s[1] = { 0 };\n", typ, name); return; }
    fprintf(f, "static const %s %s[%zu] = {\n", typ, name, n);
    size_t w = hex ? 16 : 20;
    for (size_t i = 0; i < n; i += w) {
        fputs("    ", f);
        for (size_t j = 0; j < w && i + j < n; j++) {
            if (j) fputs(", ", f);
            if (hex) fprintf(f, "0x%02x", v[i + j]);
            else fprintf(f, "%u", v[i + j]);
        }
        fputs(",\n", f);
    }
    fputs("};\n", f);
}

static void emit_i8_arr(FILE *f, const char *name, const int8_t *v, size_t n)
{
    if (n == 0) { fprintf(f, "static const int8_t %s[1] = { 0 };\n", name); return; }
    fprintf(f, "static const int8_t %s[%zu] = {\n", name, n);
    for (size_t i = 0; i < n; i += 20) {
        fputs("    ", f);
        for (size_t j = 0; j < 20 && i + j < n; j++) {
            if (j) fputs(", ", f);
            fprintf(f, "%d", (int)v[i + j]);
        }
        fputs(",\n", f);
    }
    fputs("};\n", f);
}

static void emit_i16_arr(FILE *f, const char *name, const int16_t *v, size_t n)
{
    if (n == 0) { fprintf(f, "static const int16_t %s[1] = { 0 };\n", name); return; }
    fprintf(f, "static const int16_t %s[%zu] = {\n", name, n);
    for (size_t i = 0; i < n; i += 20) {
        fputs("    ", f);
        for (size_t j = 0; j < 20 && i + j < n; j++) {
            if (j) fputs(", ", f);
            fprintf(f, "%d", (int)v[i + j]);
        }
        fputs(",\n", f);
    }
    fputs("};\n", f);
}

static void emit_i32_arr(FILE *f, const char *name, const int32_t *v, size_t n)
{
    if (n == 0) { fprintf(f, "static const int32_t %s[1] = { 0 };\n", name); return; }
    fprintf(f, "static const int32_t %s[%zu] = {\n", name, n);
    for (size_t i = 0; i < n; i += 20) {
        fputs("    ", f);
        for (size_t j = 0; j < 20 && i + j < n; j++) {
            if (j) fputs(", ", f);
            fprintf(f, "%d", v[i + j]);
        }
        fputs(",\n", f);
    }
    fputs("};\n", f);
}

static void emit_u32_arr(FILE *f, const char *name, const uint32_t *v, size_t n, const char *sfx)
{
    if (n == 0) { fprintf(f, "static const uint32_t %s[1] = { 0 };\n", name); return; }
    fprintf(f, "static const uint32_t %s[%zu] = {\n", name, n);
    for (size_t i = 0; i < n; i += 20) {
        fputs("    ", f);
        for (size_t j = 0; j < 20 && i + j < n; j++) {
            if (j) fputs(", ", f);
            fprintf(f, "%u%s", v[i + j], sfx);
        }
        fputs(",\n", f);
    }
    fputs("};\n", f);
}

static void emit_i64_as_arr(FILE *f, const char *typ, const char *name, const int64_t *v, size_t n, const char *sfx)
{
    if (n == 0) { fprintf(f, "static const %s %s[1] = { 0 };\n", typ, name); return; }
    fprintf(f, "static const %s %s[%zu] = {\n", typ, name, n);
    for (size_t i = 0; i < n; i += 20) {
        fputs("    ", f);
        for (size_t j = 0; j < 20 && i + j < n; j++) {
            if (j) fputs(", ", f);
            fprintf(f, "%lld%s", (long long)v[i + j], sfx);
        }
        fputs(",\n", f);
    }
    fputs("};\n", f);
}

static void emit_u64_arr(FILE *f, const char *typ, const char *name, const uint64_t *v, size_t n)
{
    if (n == 0) { fprintf(f, "static const %s %s[1] = { 0 };\n", typ, name); return; }
    fprintf(f, "static const %s %s[%zu] = {\n", typ, name, n);
    for (size_t i = 0; i < n; i += 20) {
        fputs("    ", f);
        for (size_t j = 0; j < 20 && i + j < n; j++) {
            if (j) fputs(", ", f);
            fprintf(f, "%llu", (unsigned long long)v[i + j]);
        }
        fputs(",\n", f);
    }
    fputs("};\n", f);
}

static int spec_uses_strtab(const spec_t *s)
{
    if (s->kind == K_STR || s->kind == K_NSTR || s->kind == K_LIST_STR) return 1;
    if (s->kind == K_OBJ || s->kind == K_NOBJ) {
        for (size_t i = 0; i < s->n_obj_fields; i++)
            if (spec_uses_strtab(&s->obj_fields[i])) return 1;
    }
    return 0;
}

typedef struct { int b, i32, u32, str, f32, f64, list; } needs_t;
static void gather_needs(const spec_t *s, needs_t *nd)
{
    kind_t k = s->kind;
    if (k == K_BOOL || k == K_NBOOL || k == K_LIST_BOOL || k == K_LIST_NBOOL) nd->b = 1;
    if (k == K_I16 || k == K_I32 || k == K_NI32 || k == K_LIST_I32) nd->i32 = 1;
    if (k == K_U32) nd->u32 = 1;
    if (k == K_STR || k == K_NSTR || k == K_LIST_STR) nd->str = 1;
    if (k == K_F32 || k == K_NF32) nd->f32 = 1;
    if (k == K_F64 || k == K_NF64) nd->f64 = 1;
    if (k == K_LIST_BOOL || k == K_LIST_I32 || k == K_LIST_STR || k == K_LIST_NBOOL) nd->list = 1;
    if (k == K_OBJ || k == K_NOBJ) {
        for (size_t i = 0; i < s->n_obj_fields; i++) gather_needs(&s->obj_fields[i], nd);
    }
}

static void emit_header_spec(FILE *f, const char *pfx, const char *ident, const spec_t *s)
{
    char fn[256];
    snprintf(fn, sizeof(fn), "%s_%s", pfx, ident);
    switch (s->kind) {
        case K_BOOL: fprintf(f, "int %s(int32_t id);\n", fn); break;
        case K_NBOOL: fprintf(f, "int %s_is_null(int32_t id);\nint %s(int32_t id);\n", fn, fn); break;
        case K_I16: case K_I32: fprintf(f, "int32_t %s(int32_t id);\n", fn); break;
        case K_U32: fprintf(f, "uint32_t %s(int32_t id);\n", fn); break;
        case K_NI32: fprintf(f, "int %s_is_null(int32_t id);\nint32_t %s(int32_t id);\n", fn, fn); break;
        case K_STR: fprintf(f, "const char *%s(int32_t id);\n", fn); break;
        case K_NSTR: fprintf(f, "int %s_is_null(int32_t id);\nconst char *%s(int32_t id);\n", fn, fn); break;
        case K_F32: fprintf(f, "uint32_t %s_bits(int32_t id);\n", fn); break;
        case K_NF32: fprintf(f, "int %s_is_null(int32_t id);\nuint32_t %s_bits(int32_t id);\n", fn, fn); break;
        case K_F64: fprintf(f, "uint64_t %s_bits(int32_t id);\n", fn); break;
        case K_NF64: fprintf(f, "int %s_is_null(int32_t id);\nuint64_t %s_bits(int32_t id);\n", fn, fn); break;
        case K_LIST_BOOL: fprintf(f, "int32_t %s_count(int32_t id);\nint %s_at(int32_t id, int32_t index);\n", fn, fn); break;
        case K_LIST_NBOOL: fprintf(f, "int32_t %s_count(int32_t id);\nint %s_is_null_at(int32_t id, int32_t index);\nint %s_at(int32_t id, int32_t index);\n", fn, fn, fn); break;
        case K_LIST_I32: fprintf(f, "int32_t %s_count(int32_t id);\nint32_t %s_at(int32_t id, int32_t index);\n", fn, fn); break;
        case K_LIST_STR: fprintf(f, "int32_t %s_count(int32_t id);\nconst char *%s_at(int32_t id, int32_t index);\n", fn, fn); break;
        case K_OBJ: case K_NOBJ:
            fprintf(f, "int %s_is_null(int32_t id);\n", fn);
            for (size_t i = 0; i < s->n_obj_fields; i++) {
                char ci[256];
                snprintf(ci, sizeof(ci), "%s_%s", ident, s->obj_fields[i].ident);
                emit_header_spec(f, pfx, ci, &s->obj_fields[i]);
            }
            break;
        case K_NULL: fprintf(f, "int %s_is_null(int32_t id);\n", fn); break;
    }
}

static void emit_arrays(FILE *f, const char *base, const spec_t *s, const col_t *c, int interned)
{
    char nm[256];
    int blank = interned;
    switch (s->kind) {
        case K_BOOL:
            if (interned) { snprintf(nm, sizeof(nm), "%s_bits", base); emit_u8_arr(f, "uint8_t", nm, c->u8, c->n_u8, 1); }
            else emit_u8_arr(f, "uint8_t", base, c->u8, c->n_u8, 0);
            break;
        case K_NBOOL: emit_i8_arr(f, base, c->i8, c->n_i8); break;
        case K_I16: emit_i64_as_arr(f, "int16_t", base, c->ints, c->n_ints, ""); break;
        case K_U32: emit_i64_as_arr(f, "uint32_t", base, c->ints, c->n_ints, "u"); break;
        case K_I32: emit_i64_as_arr(f, "int32_t", base, c->ints, c->n_ints, ""); break;
        case K_NI32:
            snprintf(nm, sizeof(nm), "%s_present", base);
            emit_u8_arr(f, "uint8_t", nm, c->present, c->n_present, 0);
            emit_i64_as_arr(f, "int32_t", base, c->ints, c->n_ints, "");
            break;
        case K_STR: case K_NSTR:
            if (s->kind == K_NSTR) {
                snprintf(nm, sizeof(nm), "%s_present", base);
                emit_u8_arr(f, "uint8_t", nm, c->present, c->n_present, 0);
            }
            if (!interned && s->kind == K_STR) snprintf(nm, sizeof(nm), "%s", base);
            else snprintf(nm, sizeof(nm), "%s_off", base);
            emit_u32_arr(f, nm, c->off, c->n_off, "");
            break;
        case K_F32: case K_NF32:
            if (s->kind == K_NF32) {
                snprintf(nm, sizeof(nm), "%s_present", base);
                emit_u8_arr(f, "uint8_t", nm, c->present, c->n_present, 0);
            }
            snprintf(nm, sizeof(nm), "%s_bits", base);
            emit_u64_arr(f, "uint32_t", nm, c->fbits, c->n_fbits);
            break;
        case K_F64: case K_NF64:
            if (s->kind == K_NF64) {
                snprintf(nm, sizeof(nm), "%s_present", base);
                emit_u8_arr(f, "uint8_t", nm, c->present, c->n_present, 0);
            }
            snprintf(nm, sizeof(nm), "%s_bits", base);
            emit_u64_arr(f, "uint64_t", nm, c->fbits, c->n_fbits);
            break;
        case K_LIST_BOOL:
            snprintf(nm, sizeof(nm), "%s_pool", base); emit_u8_arr(f, "uint8_t", nm, c->pool_u8, c->n_pool, 0);
            snprintf(nm, sizeof(nm), "%s_off", base); emit_u32_arr(f, nm, c->off, c->n_off, "");
            snprintf(nm, sizeof(nm), "%s_count", base); emit_u32_arr(f, nm, c->count, c->n_count, "");
            break;
        case K_LIST_NBOOL:
            snprintf(nm, sizeof(nm), "%s_pool", base); emit_i8_arr(f, nm, c->i8, c->n_pool);
            snprintf(nm, sizeof(nm), "%s_off", base); emit_u32_arr(f, nm, c->off, c->n_off, "");
            snprintf(nm, sizeof(nm), "%s_count", base); emit_u32_arr(f, nm, c->count, c->n_count, "");
            break;
        case K_LIST_I32:
            snprintf(nm, sizeof(nm), "%s_pool", base); emit_i32_arr(f, nm, c->pool_i32, c->n_pool);
            snprintf(nm, sizeof(nm), "%s_off", base); emit_u32_arr(f, nm, c->off, c->n_off, "");
            snprintf(nm, sizeof(nm), "%s_count", base); emit_u32_arr(f, nm, c->count, c->n_count, "");
            break;
        case K_LIST_STR:
            snprintf(nm, sizeof(nm), "%s_pool", base); emit_u32_arr(f, nm, c->pool_u32, c->n_pool, "");
            snprintf(nm, sizeof(nm), "%s_off", base); emit_u32_arr(f, nm, c->off, c->n_off, "");
            snprintf(nm, sizeof(nm), "%s_count", base); emit_u32_arr(f, nm, c->count, c->n_count, "");
            break;
        case K_OBJ: case K_NOBJ:
            if (interned) {
                snprintf(nm, sizeof(nm), "%s_idx", base);
                emit_i16_arr(f, nm, c->idx, c->n_idx);
            } else if (s->kind == K_NOBJ) {
                snprintf(nm, sizeof(nm), "%s_present", base);
                emit_u8_arr(f, "uint8_t", nm, c->present, c->n_present, 0);
            }
            for (size_t i = 0; i < s->n_obj_fields; i++) {
                char cb[256];
                snprintf(cb, sizeof(cb), "%s_%s", base, s->obj_fields[i].ident);
                emit_arrays(f, cb, &s->obj_fields[i], &c->fields[i], 0);
            }
            blank = interned;
            break;
        case K_NULL:
            blank = 0;
            break;
    }
    if (blank) fputc('\n', f);
}

static void emit_fn_start(FILE *f, const char *ret, const char *fn, const char *sfx, const char *zero, const char *idx_base)
{
    fprintf(f, "%s %s%s(int32_t id)\n{\n", ret, fn, sfx);
    if (idx_base) fputs("    int16_t ix;\n", f);
    fprintf(f, "    if (!in_range(id))\n        return %s;\n", zero);
    if (idx_base)
        fprintf(f, "    ix = %s_idx[id];\n    if (ix < 0)\n        return %s;\n", idx_base, zero);
}

static void emit_accessors(FILE *f, const char *pfx, const char *ident, const spec_t *s, const char *base, const char *idx_base)
{
    char fn[256];
    snprintf(fn, sizeof(fn), "%s_%s", pfx, ident);
    const char *ix = idx_base ? "ix" : "id";
    switch (s->kind) {
        case K_BOOL:
            if (idx_base) {
                emit_fn_start(f, "int", fn, "", "0", idx_base);
                fprintf(f, "    return %s[ix] ? 1 : 0;\n}\n\n", base);
            } else {
                fprintf(f, "int %s(int32_t id)\n{\n    return bit_at(%s_bits, id);\n}\n\n", fn, base);
            }
            break;
        case K_NBOOL:
            emit_fn_start(f, "int", fn, "_is_null", "1", idx_base);
            fprintf(f, "    return %s[%s] < 0;\n}\n\n", base, ix);
            emit_fn_start(f, "int", fn, "", "0", idx_base);
            fprintf(f, "    if (%s[%s] < 0)\n        return 0;\n    return %s[%s] ? 1 : 0;\n}\n\n", base, ix, base, ix);
            break;
        case K_I16: case K_I32: case K_U32: {
            const char *ret = (s->kind == K_U32) ? "uint32_t" : "int32_t";
            const char *zero = (s->kind == K_U32) ? "(uint32_t)0" : "0";
            const char *cast = (s->kind == K_I16) ? "(int32_t)" : "";
            emit_fn_start(f, ret, fn, "", zero, idx_base);
            fprintf(f, "    return %s%s[%s];\n}\n\n", cast, base, ix);
            break;
        }
        case K_NI32:
            emit_fn_start(f, "int", fn, "_is_null", "1", idx_base);
            fprintf(f, "    return %s_present[%s] ? 0 : 1;\n}\n\n", base, ix);
            emit_fn_start(f, "int32_t", fn, "", "0", idx_base);
            fprintf(f, "    if (!%s_present[%s])\n        return 0;\n    return %s[%s];\n}\n\n", base, ix, base, ix);
            break;
        case K_STR: case K_NSTR: {
            char offn[256];
            if (idx_base && s->kind == K_STR) snprintf(offn, sizeof(offn), "%s", base);
            else snprintf(offn, sizeof(offn), "%s_off", base);
            if (s->kind == K_NSTR) {
                emit_fn_start(f, "int", fn, "_is_null", "1", idx_base);
                fprintf(f, "    return %s_present[%s] ? 0 : 1;\n}\n\n", base, ix);
            }
            emit_fn_start(f, "const char *", fn, "", "NULL", idx_base);
            if (s->kind == K_NSTR) fprintf(f, "    if (!%s_present[%s])\n        return NULL;\n", base, ix);
            fprintf(f, "    return strtab + %s[%s];\n}\n\n", offn, ix);
            break;
        }
        case K_F32: case K_NF32: case K_F64: case K_NF64: {
            int is32 = (s->kind == K_F32 || s->kind == K_NF32);
            int nullb = (s->kind == K_NF32 || s->kind == K_NF64);
            const char *bt = is32 ? "uint32_t" : "uint64_t";
            const char *zb = is32 ? "(uint32_t)0" : "(uint64_t)0";
            if (nullb) {
                emit_fn_start(f, "int", fn, "_is_null", "1", idx_base);
                fprintf(f, "    return %s_present[%s] ? 0 : 1;\n}\n\n", base, ix);
            }
            emit_fn_start(f, bt, fn, "_bits", zb, idx_base);
            if (nullb) fprintf(f, "    if (!%s_present[%s])\n        return %s;\n", base, ix, zb);
            fprintf(f, "    return %s_bits[%s];\n}\n\n", base, ix);
            break;
        }
        case K_LIST_BOOL: case K_LIST_NBOOL: case K_LIST_I32: case K_LIST_STR: {
            const char *ret_at = (s->kind == K_LIST_I32) ? "int32_t" : (s->kind == K_LIST_STR ? "const char *" : "int");
            const char *zero_at = (s->kind == K_LIST_STR) ? "NULL" : "0";
            fprintf(f, "int32_t %s_count(int32_t id)\n{\n    if (!in_range(id))\n        return 0;\n    return (int32_t)%s_count[id];\n}\n\n", fn, base);
            if (s->kind == K_LIST_NBOOL) {
                fprintf(f, "int %s_is_null_at(int32_t id, int32_t index)\n{\n"
                           "    uint32_t n;\n    uint32_t u;\n"
                           "    if (!in_range(id) || index < 0)\n        return 1;\n"
                           "    n = %s_count[id];\n    u = (uint32_t)index;\n"
                           "    if (u >= n)\n        return 1;\n"
                           "    return %s_pool[%s_off[id] + u] < 0;\n}\n\n", fn, base, base, base);
            }
            fprintf(f, "%s %s_at(int32_t id, int32_t index)\n{\n"
                       "    uint32_t n;\n    uint32_t u;\n"
                       "    if (!in_range(id) || index < 0)\n        return %s;\n"
                       "    n = %s_count[id];\n    u = (uint32_t)index;\n"
                       "    if (u >= n)\n        return %s;\n", ret_at, fn, zero_at, base, zero_at);
            if (s->kind == K_LIST_BOOL)
                fprintf(f, "    return %s_pool[%s_off[id] + u] ? 1 : 0;\n}\n\n", base, base);
            else if (s->kind == K_LIST_NBOOL)
                fprintf(f, "    if (%s_pool[%s_off[id] + u] < 0)\n        return 0;\n    return %s_pool[%s_off[id] + u] ? 1 : 0;\n}\n\n", base, base, base, base);
            else if (s->kind == K_LIST_I32)
                fprintf(f, "    return %s_pool[%s_off[id] + u];\n}\n\n", base, base);
            else
                fprintf(f, "    return strtab + %s_pool[%s_off[id] + u];\n}\n\n", base, base);
            break;
        }
        case K_OBJ: case K_NOBJ: {
            if (idx_base) {
                emit_fn_start(f, "int", fn, "_is_null", "1", idx_base);
                if (s->kind == K_NOBJ) fprintf(f, "    return %s_present[ix] ? 0 : 1;\n}\n\n", base);
                else fputs("    return 0;\n}\n\n", f);
            } else {
                fprintf(f, "int %s_is_null(int32_t id)\n{\n    if (!in_range(id))\n        return 1;\n    return %s_idx[id] < 0;\n}\n\n", fn, base);
            }
            const char *child_idx = idx_base ? idx_base : base;
            for (size_t i = 0; i < s->n_obj_fields; i++) {
                char ci[256], cb[256];
                snprintf(ci, sizeof(ci), "%s_%s", ident, s->obj_fields[i].ident);
                snprintf(cb, sizeof(cb), "%s_%s", base, s->obj_fields[i].ident);
                emit_accessors(f, pfx, ci, &s->obj_fields[i], cb, child_idx);
            }
            break;
        }
        case K_NULL:
            fprintf(f, "int %s_is_null(int32_t id)\n{\n    (void)id;\n    return 1;\n}\n\n", fn);
            break;
    }
}

static void emit_dump_val(FILE *f, const char *pfx, const char *ident, const spec_t *s, const char *ind)
{
    char fn[256];
    snprintf(fn, sizeof(fn), "%s_%s", pfx, ident);
    switch (s->kind) {
        case K_BOOL: fprintf(f, "%sprint_bool(stdout, %s(id));\n", ind, fn); break;
        case K_NBOOL: fprintf(f, "%sif (%s_is_null(id))\n%s    fputs(\"null\", stdout);\n%selse\n%s    print_bool(stdout, %s(id));\n", ind, fn, ind, ind, ind, fn); break;
        case K_I16: case K_I32: fprintf(f, "%sprint_i32(stdout, %s(id));\n", ind, fn); break;
        case K_U32: fprintf(f, "%sprint_u32(stdout, %s(id));\n", ind, fn); break;
        case K_NI32: fprintf(f, "%sif (%s_is_null(id))\n%s    fputs(\"null\", stdout);\n%selse\n%s    print_i32(stdout, %s(id));\n", ind, fn, ind, ind, ind, fn); break;
        case K_STR: fprintf(f, "%sprint_string(stdout, %s(id));\n", ind, fn); break;
        case K_NSTR: fprintf(f, "%sif (%s_is_null(id))\n%s    fputs(\"null\", stdout);\n%selse\n%s    print_string(stdout, %s(id));\n", ind, fn, ind, ind, ind, fn); break;
        case K_F32: fprintf(f, "%sprint_f32(stdout, %s_bits(id));\n", ind, fn); break;
        case K_NF32: fprintf(f, "%sif (%s_is_null(id))\n%s    fputs(\"null\", stdout);\n%selse\n%s    print_f32(stdout, %s_bits(id));\n", ind, fn, ind, ind, ind, fn); break;
        case K_F64: fprintf(f, "%sprint_f64(stdout, %s_bits(id));\n", ind, fn); break;
        case K_NF64: fprintf(f, "%sif (%s_is_null(id))\n%s    fputs(\"null\", stdout);\n%selse\n%s    print_f64(stdout, %s_bits(id));\n", ind, fn, ind, ind, ind, fn); break;
        case K_LIST_BOOL:
            fprintf(f, "%scount = %s_count(id);\n%sfputc('[', stdout);\n%sfor (i = 0; i < count; i++) {\n%s    if (i)\n%s        fputc(',', stdout);\n%s    print_bool(stdout, %s_at(id, i));\n%s}\n%sfputc(']', stdout);\n", ind, fn, ind, ind, ind, ind, ind, fn, ind, ind);
            break;
        case K_LIST_NBOOL:
            fprintf(f, "%scount = %s_count(id);\n%sfputc('[', stdout);\n%sfor (i = 0; i < count; i++) {\n%s    if (i)\n%s        fputc(',', stdout);\n%s    if (%s_is_null_at(id, i))\n%s        fputs(\"null\", stdout);\n%s    else\n%s        print_bool(stdout, %s_at(id, i));\n%s}\n%sfputc(']', stdout);\n", ind, fn, ind, ind, ind, ind, ind, fn, ind, ind, ind, fn, ind, ind);
            break;
        case K_LIST_I32:
            fprintf(f, "%scount = %s_count(id);\n%sfputc('[', stdout);\n%sfor (i = 0; i < count; i++) {\n%s    if (i)\n%s        fputc(',', stdout);\n%s    print_i32(stdout, %s_at(id, i));\n%s}\n%sfputc(']', stdout);\n", ind, fn, ind, ind, ind, ind, ind, fn, ind, ind);
            break;
        case K_LIST_STR:
            fprintf(f, "%scount = %s_count(id);\n%sfputc('[', stdout);\n%sfor (i = 0; i < count; i++) {\n%s    if (i)\n%s        fputc(',', stdout);\n%s    print_string(stdout, %s_at(id, i));\n%s}\n%sfputc(']', stdout);\n", ind, fn, ind, ind, ind, ind, ind, fn, ind, ind);
            break;
        case K_OBJ: case K_NOBJ: {
            char inner[64];
            snprintf(inner, sizeof(inner), "%s    ", ind);
            fprintf(f, "%sif (%s_is_null(id)) {\n%s    fputs(\"null\", stdout);\n%s} else {\n%s    fputc('{', stdout);\n", ind, fn, ind, ind, ind);
            for (size_t fi = 0; fi < s->n_obj_fields; fi++) {
                char fident[256];
                snprintf(fident, sizeof(fident), "%s_%s", ident, s->obj_fields[fi].ident);
                if (fi) fprintf(f, "%sfputc(',', stdout);\n", inner);
                fprintf(f, "%sfputs(\"\\\"%s\\\":\", stdout);\n", inner, s->obj_fields[fi].key);
                emit_dump_val(f, pfx, fident, &s->obj_fields[fi], inner);
            }
            fprintf(f, "%s    fputc('}', stdout);\n%s}\n", ind, ind);
            break;
        }
        case K_NULL:
            fprintf(f, "%sif (!%s_is_null(id))\n%s    return 1;\n%sfputs(\"null\", stdout);\n", ind, fn, ind, ind);
            break;
    }
}

static int is_skipped(const char *key, const char **skips, size_t nskips)
{
    for (size_t i = 0; i < nskips; i++)
        if (strcmp(key, skips[i]) == 0) return 1;
    return 0;
}

static int jval_equal(const jval_t *e, const jval_t *a)
{
    if (!e || !a) return e == a;
    if (e->type == J_NULL || a->type == J_NULL) return e->type == a->type;
    if (is_float_token(e) || is_float_token(a)) {
        if (!is_float_token(e) || !is_float_token(a)) return 0;
        const char *eb = j_obj_get(e, "bits")->u.str.s;
        const char *ab = j_obj_get(a, "bits")->u.str.s;
        for (; *eb && *ab; eb++, ab++) {
            if (tolower((unsigned char)*eb) != tolower((unsigned char)*ab)) return 0;
        }
        return *eb == 0 && *ab == 0;
    }
    if (e->type != a->type) return 0;
    switch (e->type) {
        case J_BOOL: return e->u.b == a->u.b;
        case J_INT: return e->u.i == a->u.i;
        case J_NUM:
        case J_STR: return e->u.str.len == a->u.str.len && memcmp(e->u.str.s, a->u.str.s, e->u.str.len) == 0;
        case J_ARR:
            if (e->u.arr.n != a->u.arr.n) return 0;
            for (size_t i = 0; i < e->u.arr.n; i++)
                if (!jval_equal(e->u.arr.items[i], a->u.arr.items[i])) return 0;
            return 1;
        case J_OBJ:
            if (e->u.obj.n != a->u.obj.n) return 0;
            for (size_t i = 0; i < e->u.obj.n; i++) {
                const jval_t *av = j_obj_get(a, e->u.obj.kvs[i].key);
                if (!av || !jval_equal(e->u.obj.kvs[i].val, av)) return 0;
            }
            return 1;
        default: return 0;
    }
}

static int run_check_bin(const char *table, const char *dump_p, const char *bin_p, const char **skips, size_t nskips)
{
    size_t dlen = 0;
    char *dbuf = read_file_all(dump_p, &dlen);
    FILE *pp = popen(bin_p, "r");
    if (!pp) jdom_die("popen failed");
    size_t cap = 65536, alen = 0;
    char *abuf = malloc(cap);
    if (!abuf) jdom_die("oom");
    size_t r;
    while ((r = fread(abuf + alen, 1, cap - alen - 1, pp)) > 0) {
        alen += r;
        if (cap - alen - 1 < 4096) {
            cap *= 2;
            abuf = realloc(abuf, cap);
            if (!abuf) jdom_die("oom");
        }
    }
    abuf[alen] = 0;
    int rc = pclose(pp);
    if (rc != 0) {
        fprintf(stderr, "FAIL %s dump binary rc=%d\n", table, rc);
        exit(1);
    }

    jarena_t arena = {0};
    size_t ecap = 1024, en = 0, acap = 1024, an = 0;
    jval_t **erows = malloc(ecap * sizeof(jval_t *));
    jval_t **arows = malloc(acap * sizeof(jval_t *));
    for (char *p = dbuf; *p; ) {
        char *nl = strchr(p, '\n');
        if (nl) *nl = 0;
        const char *q = j_skip_ws(p);
        if (*q) {
            if (en == ecap) { ecap *= 2; erows = realloc(erows, ecap * sizeof(jval_t *)); }
            erows[en++] = j_parse(&arena, q);
        }
        if (!nl) break;
        p = nl + 1;
    }
    for (char *p = abuf; *p; ) {
        char *nl = strchr(p, '\n');
        if (nl) *nl = 0;
        const char *q = j_skip_ws(p);
        if (*q) {
            if (an == acap) { acap *= 2; arows = realloc(arows, acap * sizeof(jval_t *)); }
            arows[an++] = j_parse(&arena, q);
        }
        if (!nl) break;
        p = nl + 1;
    }
    if (en != an) {
        fprintf(stderr, "mismatch row count expected=%zu actual=%zu\n", en, an);
        exit(1);
    }
    for (size_t i = 0; i < en; i++) {
        const jval_t *er = erows[i], *ar = arows[i];
        for (size_t k = 0; k < er->u.obj.n; k++) {
            const char *key = er->u.obj.kvs[k].key;
            if (is_skipped(key, skips, nskips)) continue;
            const jval_t *av = j_obj_get(ar, key);
            if (!av) {
                fprintf(stderr, "mismatch row_id=%zu key=%s actual=<missing>\n", i, key);
                exit(1);
            }
            if (!jval_equal(er->u.obj.kvs[k].val, av)) {
                fprintf(stderr, "mismatch row_id=%zu key=%s\n", i, key);
                exit(1);
            }
        }
        for (size_t k = 0; k < ar->u.obj.n; k++) {
            const char *key = ar->u.obj.kvs[k].key;
            if (!j_obj_get(er, key)) {
                fprintf(stderr, "mismatch row_id=%zu key=%s expected=<missing>\n", i, key);
                exit(1);
            }
        }
    }
    printf("PASS tables-%s-check rows=%zu\n", table, en);
    jarena_free(&arena);
    free(erows);
    free(arows);
    free(dbuf);
    free(abuf);
    return 0;
}

int main(int argc, char **argv)
{
    const char *table = NULL, *dump_p = NULL, *out_c = NULL, *out_h = NULL, *out_dump = NULL, *pfx_arg = NULL, *check_bin = NULL;
    const char *skips[32];
    size_t nskips = 0;
    int explicit_skips = 0;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--table") == 0 && i + 1 < argc) table = argv[++i];
        else if (strcmp(argv[i], "--dump") == 0 && i + 1 < argc) dump_p = argv[++i];
        else if (strcmp(argv[i], "--out-c") == 0 && i + 1 < argc) out_c = argv[++i];
        else if (strcmp(argv[i], "--out-h") == 0 && i + 1 < argc) out_h = argv[++i];
        else if (strcmp(argv[i], "--out-dump") == 0 && i + 1 < argc) out_dump = argv[++i];
        else if (strcmp(argv[i], "--check-bin") == 0 && i + 1 < argc) check_bin = argv[++i];
        else if (strcmp(argv[i], "--prefix") == 0 && i + 1 < argc) pfx_arg = argv[++i];
        else if (strcmp(argv[i], "--skip") == 0 && i + 1 < argc) {
            explicit_skips = 1;
            if (nskips < 32) skips[nskips++] = argv[++i];
        }
    }
    if (table && !explicit_skips) {
        if (strcmp(table, "proj_sets") == 0) {
            skips[nskips++] = "CharacterPreviewAnimations";
        } else if (strcmp(table, "item_sets") == 0) {
            skips[nskips++] = "DrinkParticleColors";
            skips[nskips++] = "FoodParticleColors";
            skips[nskips++] = "flowerPacketInfo";
        }
    }
    if (check_bin) {
        if (!table || !dump_p) jdom_die("--check-bin requires --table and --dump");
        return run_check_bin(table, dump_p, check_bin, skips, nskips);
    }
    if (!table || !dump_p || !out_c || !out_h || !out_dump) {
        fprintf(stderr, "usage: gentable --table NAME --dump PATH (--out-c PATH --out-h PATH --out-dump PATH | --check-bin BIN) [--skip KEY]\n");
        return 2;
    }

    size_t dlen = 0;
    char *dbuf = read_file_all(dump_p, &dlen);
    char sha[65];
    sha256_hex(dbuf, dlen, sha);

    jarena_t arena = {0};
    size_t rcap = 1024, nrows = 0;
    jval_t **rows = malloc(rcap * sizeof(jval_t *));
    for (char *p = dbuf; *p; ) {
        char *nl = strchr(p, '\n');
        if (nl) *nl = 0;
        const char *q = j_skip_ws(p);
        if (*q) {
            jval_t *r = j_parse(&arena, q);
            if (r->type != J_OBJ) jdom_die("row is not an object");
            if (nrows == rcap) { rcap *= 2; rows = realloc(rows, rcap * sizeof(jval_t *)); }
            rows[nrows++] = r;
        }
        if (!nl) break;
        p = nl + 1;
    }
    if (nrows == 0) jdom_die("no rows");

    /* Validate manifest.json beside dump */
    const char *slash = strrchr(dump_p, '/');
    char man_path[1024];
    if (slash) snprintf(man_path, sizeof(man_path), "%.*s/manifest.json", (int)(slash - dump_p), dump_p);
    else snprintf(man_path, sizeof(man_path), "manifest.json");
    size_t mlen = 0;
    char *mbuf = read_file_all(man_path, &mlen);
    jval_t *man = j_parse(&arena, mbuf);
    const jval_t *mtables = j_obj_get(man, "tables");
    const jval_t *minfo = j_obj_get(mtables, table);
    if (!minfo) jdom_die("manifest missing table");
    if ((size_t)j_obj_get(minfo, "rows")->u.i != nrows) jdom_die("manifest row count mismatch");
    if (strcmp(j_obj_get(minfo, "sha256")->u.str.s, sha) != 0) jdom_die("manifest sha256 mismatch");
    free(mbuf);

    /* Validate keys and row ids */
    size_t nkeys = rows[0]->u.obj.n;
    for (size_t k = 1; k < nkeys; k++) {
        if (strcmp(rows[0]->u.obj.kvs[k - 1].key, rows[0]->u.obj.kvs[k].key) >= 0)
            jdom_die("dump keys are not sorted");
    }
    for (size_t i = 0; i < nrows; i++) {
        if (rows[i]->u.obj.n != nkeys) jdom_die("row key count mismatch");
        const jval_t *rid = j_obj_get(rows[i], "id");
        if (!rid || rid->type != J_INT || (size_t)rid->u.i != i) jdom_die("row id mismatch");
    }

    /* Infer specs for non-skipped keys */
    spec_t *specs = calloc(nkeys, sizeof(spec_t));
    size_t nspecs = 0;
    const jval_t **col_vals = malloc(nrows * sizeof(jval_t *));
    for (size_t k = 0; k < nkeys; k++) {
        const char *key = rows[0]->u.obj.kvs[k].key;
        if (is_skipped(key, skips, nskips)) continue;
        for (size_t i = 0; i < nrows; i++)
            col_vals[i] = rows[i]->u.obj.kvs[k].val;
        infer_from_values(col_vals, nrows, key, 1, &specs[nspecs]);
        specs[nspecs].key = strdup(key);
        specs[nspecs].ident = c_ident(key);
        nspecs++;
    }

    /* Build columns */
    strtab_t st;
    strtab_init(&st);
    col_t *cols = calloc(nspecs, sizeof(col_t));
    size_t si = 0;
    for (size_t k = 0; k < nkeys; k++) {
        const char *key = rows[0]->u.obj.kvs[k].key;
        if (is_skipped(key, skips, nskips)) continue;
        for (size_t i = 0; i < nrows; i++)
            col_vals[i] = rows[i]->u.obj.kvs[k].val;
        store_spec(&st, &specs[si], col_vals, nrows, 1, &cols[si]);
        si++;
    }
    free(col_vals);

    char pfx[128], macro[128];
    if (pfx_arg) snprintf(pfx, sizeof(pfx), "%s", pfx_arg);
    else snprintf(pfx, sizeof(pfx), "tr_%s", table);
    for (size_t i = 0; table[i] && i + 1 < sizeof(macro); i++)
        macro[i] = (char)toupper((unsigned char)table[i]);
    macro[strlen(table)] = 0;

    /* 1. Emit header */
    {
        char *hbuf = NULL;
        size_t hlen = 0;
        FILE *f = open_memstream(&hbuf, &hlen);
        fprintf(f, "/* Generated by tools/tables/gen_%s.py. Do not edit. */\n"
                   "#ifndef TERRARIA_TABLES_%s_H\n"
                   "#define TERRARIA_TABLES_%s_H\n\n"
                   "#include <stdint.h>\n\n"
                   "enum { TR_%s_COUNT = %zu };\n"
                   "#define TR_%s_DUMP_SHA256 \"%s\"\n\n"
                   "int32_t %s_count(void);\n"
                   "const char *%s_dump_sha256(void);\n\n"
                   "/* Out-of-range ids fail closed: 0, NULL, or is_null = 1. */\n\n",
                   table, macro, macro, macro, nrows, macro, sha, pfx, pfx);
        for (size_t i = 0; i < nspecs; i++) {
            emit_header_spec(f, pfx, specs[i].ident, &specs[i]);
            fputc('\n', f);
        }
        fprintf(f, "#endif /* TERRARIA_TABLES_%s_H */\n", macro);
        fclose(f);
        write_if_changed(out_h, hbuf, hlen);
        free(hbuf);
    }

    /* 2. Emit C implementation */
    {
        int uses_str = 0, uses_bits = 0;
        for (size_t i = 0; i < nspecs; i++) {
            if (spec_uses_strtab(&specs[i])) uses_str = 1;
            if (specs[i].kind == K_BOOL) uses_bits = 1;
        }
        char *cbuf = NULL;
        size_t clen = 0;
        FILE *f = open_memstream(&cbuf, &clen);
        fprintf(f, "/* Generated by tools/tables/gen_%s.py. Do not edit. */\n"
                   "#include \"terraria/tables/%s.h\"\n\n"
                   "#include <stddef.h>\n"
                   "#include <stdint.h>\n\n", table, table);
        if (uses_str) emit_strtab(f, &st);
        fprintf(f, "static int in_range(int32_t id)\n{\n    return id >= 0 && id < TR_%s_COUNT;\n}\n\n", macro);
        if (uses_bits) {
            fputs("static int bit_at(const uint8_t *bits, int32_t id)\n"
                  "{\n"
                  "    uint32_t u;\n"
                  "    if (!in_range(id))\n"
                  "        return 0;\n"
                  "    u = (uint32_t)id;\n"
                  "    return (int)(((unsigned)bits[u >> 3] >> (u & 7u)) & 1u);\n"
                  "}\n\n", f);
        }
        for (size_t i = 0; i < nspecs; i++) {
            char base[256];
            snprintf(base, sizeof(base), "col_%s", specs[i].ident);
            emit_arrays(f, base, &specs[i], &cols[i], 1);
        }
        fprintf(f, "int32_t %s_count(void)\n{\n    return TR_%s_COUNT;\n}\n\n"
                   "const char *%s_dump_sha256(void)\n{\n    return TR_%s_DUMP_SHA256;\n}\n\n",
                   pfx, macro, pfx, macro);
        for (size_t i = 0; i < nspecs; i++) {
            char base[256];
            snprintf(base, sizeof(base), "col_%s", specs[i].ident);
            emit_accessors(f, pfx, specs[i].ident, &specs[i], base, NULL);
        }
        fclose(f);
        /* Python's "\n".join(lines) has a single trailing newline because the last accessor appended "". */
        if (clen > 1 && cbuf[clen - 1] == '\n' && cbuf[clen - 2] == '\n') clen--;
        write_if_changed(out_c, cbuf, clen);
        free(cbuf);
    }

    /* 3. Emit dump C test */
    {
        needs_t nd = {0};
        for (size_t i = 0; i < nspecs; i++) gather_needs(&specs[i], &nd);
        char *tbuf = NULL;
        size_t tlen = 0;
        FILE *f = open_memstream(&tbuf, &tlen);
        fprintf(f, "/* Generated by tools/tables/gen_%s.py. Do not edit. */\n"
                   "#include \"terraria/tables/%s.h\"\n\n"
                   "#include <stdint.h>\n"
                   "#include <stdio.h>\n\n", table, table);
        if (nd.b) fputs("static void print_bool(FILE *fp, int v)\n{\n    fputs(v ? \"true\" : \"false\", fp);\n}\n\n", f);
        if (nd.i32) fputs("static void print_i32(FILE *fp, int32_t v)\n{\n    fprintf(fp, \"%d\", (int)v);\n}\n\n", f);
        if (nd.u32) fputs("static void print_u32(FILE *fp, uint32_t v)\n{\n    fprintf(fp, \"%u\", v);\n}\n\n", f);
        if (nd.f32) fputs("static void print_u32_hex(FILE *fp, uint32_t v)\n{\n    fprintf(fp, \"%08x\", v);\n}\n\n", f);
        if (nd.f64) fputs("static void print_u64_hex(FILE *fp, uint64_t v)\n{\n    fprintf(fp, \"%016llx\", (unsigned long long)v);\n}\n\n", f);
        if (nd.str) {
            fputs("static void print_string(FILE *fp, const char *s)\n"
                  "{\n"
                  "    const unsigned char *p;\n"
                  "    fputc('\"', fp);\n"
                  "    if (s == NULL) {\n"
                  "        fputc('\"', fp);\n"
                  "        return;\n"
                  "    }\n"
                  "    for (p = (const unsigned char *)s; *p != 0; p++) {\n"
                  "        unsigned char c = *p;\n"
                  "        if (c == '\"' || c == '\\\\') {\n"
                  "            fputc('\\\\', fp);\n"
                  "            fputc((char)c, fp);\n"
                  "        } else if (c == '\\n') {\n"
                  "            fputs(\"\\\\n\", fp);\n"
                  "        } else if (c < 0x20u) {\n"
                  "            fprintf(fp, \"\\\\u%04x\", (unsigned)c);\n"
                  "        } else {\n"
                  "            fputc((char)c, fp);\n"
                  "        }\n"
                  "    }\n"
                  "    fputc('\"', fp);\n"
                  "}\n\n", f);
        }
        if (nd.f32) {
            fputs("static void print_f32(FILE *fp, uint32_t bits)\n"
                  "{\n"
                  "    union { uint32_t u; float f; } conv;\n"
                  "    conv.u = bits;\n"
                  "    fputs(\"{\\\"bits\\\":\\\"\", fp);\n"
                  "    print_u32_hex(fp, bits);\n"
                  "    fputs(\"\\\",\\\"value\\\":\", fp);\n"
                  "    fprintf(fp, \"%.9g\", (double)conv.f);\n"
                  "    fputc('}', fp);\n"
                  "}\n\n", f);
        }
        if (nd.f64) {
            fputs("static void print_f64(FILE *fp, uint64_t bits)\n"
                  "{\n"
                  "    union { uint64_t u; double d; } conv;\n"
                  "    conv.u = bits;\n"
                  "    fputs(\"{\\\"bits\\\":\\\"\", fp);\n"
                  "    print_u64_hex(fp, bits);\n"
                  "    fputs(\"\\\",\\\"value\\\":\", fp);\n"
                  "    fprintf(fp, \"%.17g\", conv.d);\n"
                  "    fputc('}', fp);\n"
                  "}\n\n", f);
        }
        fprintf(f, "int main(void)\n{\n    int32_t n = %s_count();\n    int32_t id;\n    int first;\n", pfx);
        if (nd.list) fputs("    int32_t i;\n    int32_t count;\n", f);
        fputs("    for (id = 0; id < n; id++) {\n        first = 1;\n        fputc('{', stdout);\n", f);
        for (size_t i = 0; i < nspecs; i++) {
            fprintf(f, "        if (!first)\n            fputc(',', stdout);\n        first = 0;\n        fputs(\"\\\"%s\\\":\", stdout);\n", specs[i].key);
            emit_dump_val(f, pfx, specs[i].ident, &specs[i], "        ");
        }
        fputs("        fputc('}', stdout);\n        fputc('\\n', stdout);\n    }\n    return 0;\n}\n", f);
        fclose(f);
        write_if_changed(out_dump, tbuf, tlen);
        free(tbuf);
    }

    printf("generated %s rows=%zu sha256=%s c=%s h=%s dump=%s\n", table, nrows, sha, out_c, out_h, out_dump);
    strtab_free(&st);
    jarena_free(&arena);
    free(rows);
    free(dbuf);
    return 0;
}
