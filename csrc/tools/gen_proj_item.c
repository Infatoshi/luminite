/* gen_proj_item.c: Standalone C11 port of gen_projectile_defaults.py and
 * gen_item_defaults.py. Produces byte-identical .h, .c, and optional dump .c
 * outputs.
 *
 * Subcommands:
 *   projectile-defaults --dump PATH --manifest PATH --out-c PATH --out-h PATH [--out-dump-c PATH]
 *   item-defaults       --dump PATH --manifest PATH --out-c PATH --out-h PATH [--out-dump-c PATH]
 */
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif

#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#endif
#include "tg_util.h"
#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic pop
#endif
#include <stdbool.h>

/* =========================================================================
 * Shared helpers
 * ========================================================================= */

static void *xmalloc(size_t n)
{
    void *p = malloc(n ? n : 1);
    if (!p) jdom_die("out of memory");
    return p;
}

static void *xcalloc(size_t nm, size_t sz)
{
    void *p = calloc(nm ? nm : 1, sz ? sz : 1);
    if (!p) jdom_die("out of memory");
    return p;
}

static void *xrealloc(void *ptr, size_t n)
{
    void *p = realloc(ptr, n ? n : 1);
    if (!p) jdom_die("out of memory");
    return p;
}

static char *xstrdup(const char *s)
{
    size_t n = strlen(s);
    char *d = xmalloc(n + 1);
    memcpy(d, s, n + 1);
    return d;
}

static void fputs_c_escaped(FILE *f, const char *s)
{
    for (; *s; s++) {
        if (*s == '\\' || *s == '"') fputc('\\', f);
        fputc(*s, f);
    }
}

static uint64_t fnv1a_bytes(const void *data, size_t len)
{
    const unsigned char *p = (const unsigned char *)data;
    uint64_t h = UINT64_C(14695981039346656037);
    for (size_t i = 0; i < len; i++) {
        h ^= (uint64_t)p[i];
        h *= UINT64_C(1099511628211);
    }
    return h;
}

/* =========================================================================
 * PART 1: projectile-defaults (port of gen_projectile_defaults.py)
 * ========================================================================= */

#define PD_EXPECTED_ROWS 1022

typedef enum {
    PK_NULL = 0,
    PK_BOOL,
    PK_I32,
    PK_STR,
    PK_F32,
    PK_LIST,
    PK_OBJ
} pkind_t;

typedef struct ptype ptype_t;

typedef struct {
    char *key;
    char *cname;
    ptype_t *type;
} pfield_t;

struct ptype {
    pkind_t kind;
    int nullable;
    ptype_t *elem;       /* PK_LIST */
    pfield_t *fields;    /* PK_OBJ */
    size_t nfields;
};

static int pd_is_f32(const jval_t *v)
{
    if (!v || v->type != J_OBJ || v->u.obj.n != 2) return 0;
    const jval_t *b = j_obj_get(v, "bits");
    const jval_t *val = j_obj_get(v, "value");
    if (!b || !val) return 0;
    if (b->type != J_STR) return 0;
    if (val->type != J_INT && val->type != J_NUM) return 0;
    return 1;
}

static uint32_t pd_f32_bits(const jval_t *v)
{
    const jval_t *b = j_obj_get(v, "bits");
    if (!b || b->type != J_STR || b->u.str.len != 8)
        jdom_die("projectile_defaults: float bits must be 8 hex chars");
    char *ep = NULL;
    unsigned long val = strtoul(b->u.str.s, &ep, 16);
    if (!ep || *ep != 0)
        jdom_die("projectile_defaults: float bits not hex");
    return (uint32_t)val;
}

static char *pd_c_ident(const char *key)
{
    size_t n = strlen(key);
    char *buf = xmalloc(n + 4);
    size_t w = 0;
    for (size_t i = 0; i < n; ) {
        if (key[i] == '<') {
            const char *gt = strchr(key + i + 1, '>');
            if (gt && gt > key + i + 1 && strncmp(gt + 1, "k__BackingField", 15) == 0) {
                size_t inner_len = (size_t)(gt - (key + i + 1));
                memcpy(buf + w, key + i + 1, inner_len);
                w += inner_len;
                i = (size_t)((gt + 1 + 15) - key);
                continue;
            }
        }
        buf[w++] = key[i++];
    }
    buf[w] = 0;
    for (size_t i = 0; i < w; i++) {
        unsigned char c = (unsigned char)buf[i];
        if (!(isalnum(c) || c == '_')) buf[i] = '_';
    }
    if (w == 0 || isdigit((unsigned char)buf[0])) {
        memmove(buf + 1, buf, w + 1);
        buf[0] = '_';
    }
    return buf;
}

static void ptype_free(ptype_t *t)
{
    if (!t) return;
    if (t->kind == PK_LIST) {
        ptype_free(t->elem);
    } else if (t->kind == PK_OBJ) {
        for (size_t i = 0; i < t->nfields; i++) {
            free(t->fields[i].key);
            free(t->fields[i].cname);
            ptype_free(t->fields[i].type);
        }
        free(t->fields);
    }
    free(t);
}

static int ptype_eq(const ptype_t *a, const ptype_t *b)
{
    if (a == b) return 1;
    if (!a || !b) return 0;
    if (a->kind != b->kind || a->nullable != b->nullable) return 0;
    if (a->kind == PK_LIST) return ptype_eq(a->elem, b->elem);
    if (a->kind == PK_OBJ) {
        if (a->nfields != b->nfields) return 0;
        for (size_t i = 0; i < a->nfields; i++) {
            if (strcmp(a->fields[i].key, b->fields[i].key) != 0) return 0;
            if (!ptype_eq(a->fields[i].type, b->fields[i].type)) return 0;
        }
    }
    return 1;
}

static ptype_t *pd_merge_kind(ptype_t *a, ptype_t *b)
{
    if (!a) return b;
    if (!b) return a;
    if (ptype_eq(a, b)) {
        ptype_free(b);
        return a;
    }
    if (a->kind == PK_NULL && b->kind != PK_NULL) {
        ptype_free(a);
        b->nullable = 1;
        return b;
    }
    if (b->kind == PK_NULL && a->kind != PK_NULL) {
        ptype_free(b);
        a->nullable = 1;
        return a;
    }
    if (a->kind == PK_LIST && b->kind == PK_LIST) {
        ptype_t *out = xcalloc(1, sizeof(ptype_t));
        out->kind = PK_LIST;
        out->elem = pd_merge_kind(a->elem, b->elem);
        a->elem = NULL;
        b->elem = NULL;
        ptype_free(a);
        ptype_free(b);
        return out;
    }
    if (a->kind == PK_OBJ && b->kind == PK_OBJ) {
        if (a->nfields != b->nfields)
            jdom_die("projectile_defaults: object key set changed across rows");
        for (size_t i = 0; i < a->nfields; i++) {
            if (strcmp(a->fields[i].key, b->fields[i].key) != 0)
                jdom_die("projectile_defaults: object key set changed across rows");
        }
        ptype_t *out = xcalloc(1, sizeof(ptype_t));
        out->kind = PK_OBJ;
        out->nullable = a->nullable || b->nullable;
        out->nfields = a->nfields;
        out->fields = xcalloc(out->nfields, sizeof(pfield_t));
        for (size_t i = 0; i < out->nfields; i++) {
            out->fields[i].key = xstrdup(a->fields[i].key);
            out->fields[i].cname = xstrdup(a->fields[i].cname);
            out->fields[i].type = pd_merge_kind(a->fields[i].type, b->fields[i].type);
            a->fields[i].type = NULL;
            b->fields[i].type = NULL;
        }
        ptype_free(a);
        ptype_free(b);
        return out;
    }
    if (a->kind == PK_STR && b->kind == PK_STR) {
        a->nullable = a->nullable || b->nullable;
        ptype_free(b);
        return a;
    }
    jdom_die("projectile_defaults: cannot merge kinds");
    return NULL;
}

static ptype_t *pd_infer_kind(const jval_t *v)
{
    ptype_t *t = xcalloc(1, sizeof(ptype_t));
    if (!v || v->type == J_NULL) { t->kind = PK_NULL; return t; }
    if (v->type == J_BOOL) { t->kind = PK_BOOL; return t; }
    if (v->type == J_INT) { t->kind = PK_I32; return t; }
    if (v->type == J_STR) { t->kind = PK_STR; return t; }
    if (pd_is_f32(v)) { t->kind = PK_F32; return t; }
    if (v->type == J_ARR) {
        t->kind = PK_LIST;
        ptype_t *elem = NULL;
        for (size_t i = 0; i < v->u.arr.n; i++) {
            ptype_t *ik = pd_infer_kind(v->u.arr.items[i]);
            elem = pd_merge_kind(elem, ik);
        }
        t->elem = elem;
        return t;
    }
    if (v->type == J_OBJ) {
        t->kind = PK_OBJ;
        t->nfields = v->u.obj.n;
        t->fields = xcalloc(t->nfields, sizeof(pfield_t));
        for (size_t i = 0; i < t->nfields; i++) {
            t->fields[i].key = xstrdup(v->u.obj.kvs[i].key);
            t->fields[i].cname = pd_c_ident(v->u.obj.kvs[i].key);
            t->fields[i].type = pd_infer_kind(v->u.obj.kvs[i].val);
        }
        return t;
    }
    jdom_die("projectile_defaults: unsupported json type");
    return NULL;
}

/* f32_json map */
typedef struct {
    uint32_t bits;
    char *val;
} pd_f32_entry_t;

static int cmp_pd_f32(const void *a, const void *b)
{
    uint32_t ba = ((const pd_f32_entry_t *)a)->bits;
    uint32_t bb = ((const pd_f32_entry_t *)b)->bits;
    return ba < bb ? -1 : (ba > bb ? 1 : 0);
}

static pd_f32_entry_t *pd_collect_f32_json(const char *raw, size_t *out_n)
{
    size_t cap = 64, n = 0;
    pd_f32_entry_t *arr = xmalloc(cap * sizeof(pd_f32_entry_t));
    const char *p = raw;
    const char *needle = "{\"bits\":\"";
    size_t nlen = strlen(needle);
    while ((p = strstr(p, needle)) != NULL) {
        const char *hex = p + nlen;
        int ok = 1;
        for (int i = 0; i < 8; i++) {
            char c = hex[i];
            if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'))) { ok = 0; break; }
        }
        if (!ok || strncmp(hex + 8, "\",\"value\":", 10) != 0) {
            p += 1;
            continue;
        }
        const char *vs = hex + 18;
        const char *ve = strchr(vs, '}');
        if (!ve || ve == vs) {
            p += 1;
            continue;
        }
        char hbuf[9];
        memcpy(hbuf, hex, 8);
        hbuf[8] = 0;
        uint32_t bits = (uint32_t)strtoul(hbuf, NULL, 16);
        size_t vlen = (size_t)(ve - vs);
        int found = 0;
        for (size_t i = 0; i < n; i++) {
            if (arr[i].bits == bits) {
                if (strlen(arr[i].val) != vlen || memcmp(arr[i].val, vs, vlen) != 0)
                    jdom_die("projectile_defaults: float bits has two json values");
                found = 1;
                break;
            }
        }
        if (!found) {
            if (n == cap) {
                cap *= 2;
                arr = xrealloc(arr, cap * sizeof(pd_f32_entry_t));
            }
            arr[n].bits = bits;
            arr[n].val = xmalloc(vlen + 1);
            memcpy(arr[n].val, vs, vlen);
            arr[n].val[vlen] = 0;
            n++;
        }
        p = ve + 1;
    }
    qsort(arr, n, sizeof(pd_f32_entry_t), cmp_pd_f32);
    *out_n = n;
    return arr;
}

/* Projectile StringTable (starts with NUL byte at offset 0 for "") */
typedef struct {
    unsigned char *blob;
    size_t len, cap;
    char **keys;
    uint16_t *offs;
    size_t nk, kcap;
} pd_strtab_t;

static void pd_strtab_init(pd_strtab_t *st)
{
    memset(st, 0, sizeof(*st));
    st->cap = 1024;
    st->blob = xmalloc(st->cap);
    st->blob[0] = 0;
    st->len = 1;
    st->kcap = 64;
    st->keys = xmalloc(st->kcap * sizeof(char *));
    st->offs = xmalloc(st->kcap * sizeof(uint16_t));
    st->keys[0] = xstrdup("");
    st->offs[0] = 0;
    st->nk = 1;
}

static uint16_t pd_strtab_add(pd_strtab_t *st, const char *s, size_t slen)
{
    for (size_t i = 0; i < slen; i++) {
        if (s[i] == 0) jdom_die("projectile_defaults: string contains nul");
    }
    for (size_t i = 0; i < st->nk; i++) {
        if (strcmp(st->keys[i], s) == 0) return st->offs[i];
    }
    size_t off = st->len;
    if (off > 65534) jdom_die("projectile_defaults: string table exceeds uint16");
    while (st->len + slen + 1 > st->cap) {
        st->cap *= 2;
        st->blob = xrealloc(st->blob, st->cap);
    }
    memcpy(st->blob + st->len, s, slen);
    st->blob[st->len + slen] = 0;
    st->len += slen + 1;
    if (st->nk == st->kcap) {
        st->kcap *= 2;
        st->keys = xrealloc(st->keys, st->kcap * sizeof(char *));
        st->offs = xrealloc(st->offs, st->kcap * sizeof(uint16_t));
    }
    st->keys[st->nk] = xstrdup(s);
    st->offs[st->nk] = (uint16_t)off;
    st->nk++;
    return (uint16_t)off;
}

static void pd_strtab_free(pd_strtab_t *st)
{
    free(st->blob);
    for (size_t i = 0; i < st->nk; i++) free(st->keys[i]);
    free(st->keys);
    free(st->offs);
}

/* Projectile IntPool (works for int32_t and uint32_t via uint32_t storage) */
typedef struct {
    uint32_t *items;
    size_t len, cap;
    uint32_t **seqs;
    size_t *slens;
    uint32_t *soffs;
    size_t nseq, scap;
} pd_intpool_t;

static void pd_intpool_add(pd_intpool_t *p, const uint32_t *seq, size_t n, uint32_t *out_off, uint16_t *out_cnt)
{
    for (size_t i = 0; i < p->nseq; i++) {
        if (p->slens[i] == n && (n == 0 || memcmp(p->seqs[i], seq, n * sizeof(uint32_t)) == 0)) {
            *out_off = p->soffs[i];
            *out_cnt = (uint16_t)n;
            return;
        }
    }
    uint32_t off = (uint32_t)p->len;
    while (p->len + n > p->cap) {
        p->cap = p->cap ? p->cap * 2 : 256;
        p->items = xrealloc(p->items, p->cap * sizeof(uint32_t));
    }
    if (n > 0) memcpy(p->items + p->len, seq, n * sizeof(uint32_t));
    p->len += n;
    if (p->nseq == p->scap) {
        p->scap = p->scap ? p->scap * 2 : 64;
        p->seqs = xrealloc(p->seqs, p->scap * sizeof(uint32_t *));
        p->slens = xrealloc(p->slens, p->scap * sizeof(size_t));
        p->soffs = xrealloc(p->soffs, p->scap * sizeof(uint32_t));
    }
    uint32_t *copy = n ? xmalloc(n * sizeof(uint32_t)) : NULL;
    if (n) memcpy(copy, seq, n * sizeof(uint32_t));
    p->seqs[p->nseq] = copy;
    p->slens[p->nseq] = n;
    p->soffs[p->nseq] = off;
    p->nseq++;
    *out_off = off;
    *out_cnt = (uint16_t)n;
}

static void pd_intpool_free(pd_intpool_t *p)
{
    free(p->items);
    for (size_t i = 0; i < p->nseq; i++) free(p->seqs[i]);
    free(p->seqs);
    free(p->slens);
    free(p->soffs);
}

/* Projectile PairPool */
typedef struct {
    uint32_t *xs, *ys;
    size_t len, cap;
    uint32_t **sxs, **sys;
    size_t *slens;
    uint32_t *soffs;
    size_t nseq, scap;
} pd_pairpool_t;

static void pd_pairpool_add(pd_pairpool_t *p, const uint32_t *xs, const uint32_t *ys, size_t n,
                            uint32_t *out_off, uint16_t *out_cnt)
{
    for (size_t i = 0; i < p->nseq; i++) {
        if (p->slens[i] == n &&
            (n == 0 || (memcmp(p->sxs[i], xs, n * sizeof(uint32_t)) == 0 &&
                        memcmp(p->sys[i], ys, n * sizeof(uint32_t)) == 0))) {
            *out_off = p->soffs[i];
            *out_cnt = (uint16_t)n;
            return;
        }
    }
    uint32_t off = (uint32_t)p->len;
    while (p->len + n > p->cap) {
        p->cap = p->cap ? p->cap * 2 : 256;
        p->xs = xrealloc(p->xs, p->cap * sizeof(uint32_t));
        p->ys = xrealloc(p->ys, p->cap * sizeof(uint32_t));
    }
    if (n > 0) {
        memcpy(p->xs + p->len, xs, n * sizeof(uint32_t));
        memcpy(p->ys + p->len, ys, n * sizeof(uint32_t));
    }
    p->len += n;
    if (p->nseq == p->scap) {
        p->scap = p->scap ? p->scap * 2 : 64;
        p->sxs = xrealloc(p->sxs, p->scap * sizeof(uint32_t *));
        p->sys = xrealloc(p->sys, p->scap * sizeof(uint32_t *));
        p->slens = xrealloc(p->slens, p->scap * sizeof(size_t));
        p->soffs = xrealloc(p->soffs, p->scap * sizeof(uint32_t));
    }
    uint32_t *cx = n ? xmalloc(n * sizeof(uint32_t)) : NULL;
    uint32_t *cy = n ? xmalloc(n * sizeof(uint32_t)) : NULL;
    if (n) {
        memcpy(cx, xs, n * sizeof(uint32_t));
        memcpy(cy, ys, n * sizeof(uint32_t));
    }
    p->sxs[p->nseq] = cx;
    p->sys[p->nseq] = cy;
    p->slens[p->nseq] = n;
    p->soffs[p->nseq] = off;
    p->nseq++;
    *out_off = off;
    *out_cnt = (uint16_t)n;
}

static void pd_pairpool_free(pd_pairpool_t *p)
{
    free(p->xs);
    free(p->ys);
    for (size_t i = 0; i < p->nseq; i++) {
        free(p->sxs[i]);
        free(p->sys[i]);
    }
    free(p->sxs);
    free(p->sys);
    free(p->slens);
    free(p->soffs);
}

/* Projectile column emission helpers */
static void pd_emit_i32_array(FILE *f, const char *ctype, const char *name, const int64_t *vals, size_t n)
{
    int all_zero = 1;
    for (size_t i = 0; i < n; i++) {
        if (vals[i] != 0) { all_zero = 0; break; }
    }
    fprintf(f, "static const %s %s[%zu] = {\n", ctype, name, n ? n : 1u);
    if (n == 0 || all_zero) {
        fputs("    0\n};\n\n", f);
        return;
    }
    for (size_t i = 0; i < n; i += 16) {
        if (i > 0) fputs(",\n", f);
        fputs("    ", f);
        for (size_t j = 0; j < 16 && i + j < n; j++) {
            if (j > 0) fputc(',', f);
            fprintf(f, "%lld", (long long)vals[i + j]);
        }
    }
    fputs("\n};\n\n", f);
}

static void pd_emit_u32_hex_array(FILE *f, const char *ctype, const char *name, const uint32_t *vals, size_t n)
{
    int all_zero = 1;
    for (size_t i = 0; i < n; i++) {
        if (vals[i] != 0) { all_zero = 0; break; }
    }
    fprintf(f, "static const %s %s[%zu] = {\n", ctype, name, n ? n : 1u);
    if (n == 0 || all_zero) {
        fputs("    0\n};\n\n", f);
        return;
    }
    for (size_t i = 0; i < n; i += 8) {
        if (i > 0) fputs(",\n", f);
        fputs("    ", f);
        for (size_t j = 0; j < 8 && i + j < n; j++) {
            if (j > 0) fputc(',', f);
            fprintf(f, "0x%08xu", vals[i + j]);
        }
    }
    fputs("\n};\n\n", f);
}

static void pd_write_header_decls(FILE *f, const char *prefix, const ptype_t *typ)
{
    switch (typ->kind) {
    case PK_BOOL:
        fprintf(f, "bool tr_projectile_defaults_%s(int32_t id);\n", prefix);
        break;
    case PK_I32:
        fprintf(f, "int32_t tr_projectile_defaults_%s(int32_t id);\n", prefix);
        break;
    case PK_F32:
        fprintf(f, "uint32_t tr_projectile_defaults_%s_bits(int32_t id);\n", prefix);
        fprintf(f, "float tr_projectile_defaults_%s(int32_t id);\n", prefix);
        break;
    case PK_STR:
    case PK_NULL:
        fprintf(f, "const char *tr_projectile_defaults_%s(int32_t id);\n", prefix);
        break;
    case PK_LIST:
        fprintf(f, "int32_t tr_projectile_defaults_%s_count(int32_t id);\n", prefix);
        if (typ->elem) {
            if (typ->elem->kind == PK_I32) {
                fprintf(f, "int32_t tr_projectile_defaults_%s_at(int32_t id, int32_t index);\n", prefix);
            } else if (typ->elem->kind == PK_F32) {
                fprintf(f, "uint32_t tr_projectile_defaults_%s_bits(int32_t id, int32_t index);\n", prefix);
                fprintf(f, "float tr_projectile_defaults_%s_at(int32_t id, int32_t index);\n", prefix);
            } else if (typ->elem->kind == PK_OBJ) {
                fprintf(f, "uint32_t tr_projectile_defaults_%s_x_bits(int32_t id, int32_t index);\n", prefix);
                fprintf(f, "uint32_t tr_projectile_defaults_%s_y_bits(int32_t id, int32_t index);\n", prefix);
                fprintf(f, "float tr_projectile_defaults_%s_x(int32_t id, int32_t index);\n", prefix);
                fprintf(f, "float tr_projectile_defaults_%s_y(int32_t id, int32_t index);\n", prefix);
            }
        }
        break;
    case PK_OBJ:
        if (typ->nullable) {
            fprintf(f, "bool tr_projectile_defaults_%s_is_null(int32_t id);\n", prefix);
        }
        for (size_t i = 0; i < typ->nfields; i++) {
            size_t len = strlen(prefix) + 1 + strlen(typ->fields[i].cname) + 1;
            char *cp = xmalloc(len);
            snprintf(cp, len, "%s_%s", prefix, typ->fields[i].cname);
            pd_write_header_decls(f, cp, typ->fields[i].type);
            free(cp);
        }
        break;
    }
}

/* Projectile column storage node (mirrors build_columns + emit_storage) */
typedef struct pd_col_node {
    char *prefix;
    const ptype_t *typ;
    int64_t *vals;          /* bool/i32/str_off/list_count/list_off/is_null */
    uint32_t *u32s;         /* f32 */
    int64_t *list_cnt;
    int64_t *list_off;
    int64_t *pool_i32;
    uint32_t *pool_u32;
    uint32_t *pool_x;
    uint32_t *pool_y;
    size_t pool_len;
    int list_ek;            /* 0=none, 1=i32, 2=f32, 3=vec2 */
    struct pd_col_node **children;
    size_t nchildren;
} pd_col_node_t;

static pd_col_node_t *pd_build_col(const char *prefix, const ptype_t *typ,
                                   const jval_t *const *vals, size_t nrows,
                                   pd_strtab_t *st)
{
    pd_col_node_t *node = xcalloc(1, sizeof(pd_col_node_t));
    node->prefix = xstrdup(prefix);
    node->typ = typ;

    switch (typ->kind) {
    case PK_BOOL:
        node->vals = xcalloc(nrows, sizeof(int64_t));
        for (size_t r = 0; r < nrows; r++) {
            node->vals[r] = (vals[r] && vals[r]->type == J_BOOL && vals[r]->u.b) ? 1 : 0;
        }
        break;
    case PK_I32:
        node->vals = xcalloc(nrows, sizeof(int64_t));
        for (size_t r = 0; r < nrows; r++) {
            node->vals[r] = vals[r] ? vals[r]->u.i : 0;
        }
        break;
    case PK_F32:
        node->u32s = xcalloc(nrows, sizeof(uint32_t));
        for (size_t r = 0; r < nrows; r++) {
            node->u32s[r] = vals[r] ? pd_f32_bits(vals[r]) : 0u;
        }
        break;
    case PK_STR:
        node->vals = xcalloc(nrows, sizeof(int64_t));
        for (size_t r = 0; r < nrows; r++) {
            if (!vals[r] || vals[r]->type == J_NULL) {
                node->vals[r] = 65535;
            } else {
                node->vals[r] = pd_strtab_add(st, vals[r]->u.str.s, vals[r]->u.str.len);
            }
        }
        break;
    case PK_NULL:
        break;
    case PK_LIST: {
        node->list_cnt = xcalloc(nrows, sizeof(int64_t));
        node->list_off = xcalloc(nrows, sizeof(int64_t));
        if (!typ->elem) {
            node->list_ek = 0;
            for (size_t r = 0; r < nrows; r++) {
                if (vals[r] && vals[r]->u.arr.n > 0)
                    jdom_die("projectile_defaults: empty-list schema saw items");
            }
        } else if (typ->elem->kind == PK_I32) {
            node->list_ek = 1;
            pd_intpool_t pool = {0};
            for (size_t r = 0; r < nrows; r++) {
                size_t m = vals[r]->u.arr.n;
                uint32_t *seq = m ? xmalloc(m * sizeof(uint32_t)) : NULL;
                for (size_t j = 0; j < m; j++)
                    seq[j] = (uint32_t)(int32_t)vals[r]->u.arr.items[j]->u.i;
                uint32_t off = 0;
                uint16_t cnt = 0;
                pd_intpool_add(&pool, seq, m, &off, &cnt);
                free(seq);
                node->list_off[r] = off;
                node->list_cnt[r] = cnt;
            }
            node->pool_len = pool.len;
            node->pool_i32 = xcalloc(pool.len ? pool.len : 1, sizeof(int64_t));
            for (size_t i = 0; i < pool.len; i++)
                node->pool_i32[i] = (int32_t)pool.items[i];
            pd_intpool_free(&pool);
        } else if (typ->elem->kind == PK_F32) {
            node->list_ek = 2;
            pd_intpool_t pool = {0};
            for (size_t r = 0; r < nrows; r++) {
                size_t m = vals[r]->u.arr.n;
                uint32_t *seq = m ? xmalloc(m * sizeof(uint32_t)) : NULL;
                for (size_t j = 0; j < m; j++)
                    seq[j] = pd_f32_bits(vals[r]->u.arr.items[j]);
                uint32_t off = 0;
                uint16_t cnt = 0;
                pd_intpool_add(&pool, seq, m, &off, &cnt);
                free(seq);
                node->list_off[r] = off;
                node->list_cnt[r] = cnt;
            }
            node->pool_len = pool.len;
            node->pool_u32 = xcalloc(pool.len ? pool.len : 1, sizeof(uint32_t));
            if (pool.len) memcpy(node->pool_u32, pool.items, pool.len * sizeof(uint32_t));
            pd_intpool_free(&pool);
        } else if (typ->elem->kind == PK_OBJ) {
            node->list_ek = 3;
            pd_pairpool_t pool = {0};
            for (size_t r = 0; r < nrows; r++) {
                size_t m = vals[r]->u.arr.n;
                uint32_t *xs = m ? xmalloc(m * sizeof(uint32_t)) : NULL;
                uint32_t *ys = m ? xmalloc(m * sizeof(uint32_t)) : NULL;
                for (size_t j = 0; j < m; j++) {
                    const jval_t *it = vals[r]->u.arr.items[j];
                    if (it->type != J_OBJ || it->u.obj.n != 2)
                        jdom_die("projectile_defaults: list object is not vec2");
                    const jval_t *vx = j_obj_get(it, "x");
                    const jval_t *vy = j_obj_get(it, "y");
                    if (!pd_is_f32(vx) || !pd_is_f32(vy))
                        jdom_die("projectile_defaults: list vec2 components are not f32");
                    xs[j] = pd_f32_bits(vx);
                    ys[j] = pd_f32_bits(vy);
                }
                uint32_t off = 0;
                uint16_t cnt = 0;
                pd_pairpool_add(&pool, xs, ys, m, &off, &cnt);
                free(xs);
                free(ys);
                node->list_off[r] = off;
                node->list_cnt[r] = cnt;
            }
            node->pool_len = pool.len;
            node->pool_x = xcalloc(pool.len ? pool.len : 1, sizeof(uint32_t));
            node->pool_y = xcalloc(pool.len ? pool.len : 1, sizeof(uint32_t));
            if (pool.len) {
                memcpy(node->pool_x, pool.xs, pool.len * sizeof(uint32_t));
                memcpy(node->pool_y, pool.ys, pool.len * sizeof(uint32_t));
            }
            pd_pairpool_free(&pool);
        } else {
            jdom_die("projectile_defaults: unsupported list elem kind");
        }
        break;
    }
    case PK_OBJ: {
        if (typ->nullable) {
            node->vals = xcalloc(nrows, sizeof(int64_t));
            for (size_t r = 0; r < nrows; r++)
                node->vals[r] = (!vals[r] || vals[r]->type == J_NULL) ? 1 : 0;
        }
        node->nchildren = typ->nfields;
        node->children = xcalloc(node->nchildren, sizeof(pd_col_node_t *));
        const jval_t **cvals = xmalloc(nrows * sizeof(jval_t *));
        for (size_t i = 0; i < typ->nfields; i++) {
            const char *ck = typ->fields[i].key;
            for (size_t r = 0; r < nrows; r++) {
                if (!vals[r] || vals[r]->type == J_NULL) {
                    pkind_t ck_kind = typ->fields[i].type->kind;
                    if (ck_kind != PK_STR && ck_kind != PK_I32 && ck_kind != PK_BOOL && ck_kind != PK_F32)
                        jdom_die("projectile_defaults: null parent for complex child");
                    cvals[r] = NULL;
                } else {
                    cvals[r] = j_obj_get(vals[r], ck);
                }
            }
            size_t len = strlen(prefix) + 1 + strlen(typ->fields[i].cname) + 1;
            char *cp = xmalloc(len);
            snprintf(cp, len, "%s_%s", prefix, typ->fields[i].cname);
            node->children[i] = pd_build_col(cp, typ->fields[i].type, cvals, nrows, st);
            free(cp);
        }
        free(cvals);
        break;
    }
    }
    return node;
}

static void pd_col_free(pd_col_node_t *node)
{
    if (!node) return;
    free(node->prefix);
    free(node->vals);
    free(node->u32s);
    free(node->list_cnt);
    free(node->list_off);
    free(node->pool_i32);
    free(node->pool_u32);
    free(node->pool_x);
    free(node->pool_y);
    for (size_t i = 0; i < node->nchildren; i++) pd_col_free(node->children[i]);
    free(node->children);
    free(node);
}

static void pd_emit_storage(FILE *f, const pd_col_node_t *node, size_t nrows)
{
    char nm[256];
    switch (node->typ->kind) {
    case PK_BOOL:
        snprintf(nm, sizeof(nm), "k_%s", node->prefix);
        pd_emit_i32_array(f, "uint8_t", nm, node->vals, nrows);
        break;
    case PK_I32:
        snprintf(nm, sizeof(nm), "k_%s", node->prefix);
        pd_emit_i32_array(f, "int32_t", nm, node->vals, nrows);
        break;
    case PK_F32:
        snprintf(nm, sizeof(nm), "k_%s", node->prefix);
        pd_emit_u32_hex_array(f, "uint32_t", nm, node->u32s, nrows);
        break;
    case PK_STR:
        snprintf(nm, sizeof(nm), "k_%s_off", node->prefix);
        pd_emit_i32_array(f, "uint16_t", nm, node->vals, nrows);
        break;
    case PK_NULL:
        break;
    case PK_LIST:
        snprintf(nm, sizeof(nm), "k_%s_count", node->prefix);
        pd_emit_i32_array(f, "uint16_t", nm, node->list_cnt, nrows);
        if (node->list_ek == 0) break;
        snprintf(nm, sizeof(nm), "k_%s_off", node->prefix);
        pd_emit_i32_array(f, "uint32_t", nm, node->list_off, nrows);
        if (node->list_ek == 1) {
            snprintf(nm, sizeof(nm), "k_%s_pool", node->prefix);
            pd_emit_i32_array(f, "int32_t", nm, node->pool_i32, node->pool_len ? node->pool_len : 1);
        } else if (node->list_ek == 2) {
            snprintf(nm, sizeof(nm), "k_%s_pool", node->prefix);
            pd_emit_u32_hex_array(f, "uint32_t", nm, node->pool_u32, node->pool_len ? node->pool_len : 1);
        } else if (node->list_ek == 3) {
            snprintf(nm, sizeof(nm), "k_%s_x", node->prefix);
            pd_emit_u32_hex_array(f, "uint32_t", nm, node->pool_x, node->pool_len ? node->pool_len : 1);
            snprintf(nm, sizeof(nm), "k_%s_y", node->prefix);
            pd_emit_u32_hex_array(f, "uint32_t", nm, node->pool_y, node->pool_len ? node->pool_len : 1);
        }
        break;
    case PK_OBJ:
        if (node->typ->nullable) {
            snprintf(nm, sizeof(nm), "k_%s_is_null", node->prefix);
            pd_emit_i32_array(f, "uint8_t", nm, node->vals, nrows);
        }
        for (size_t i = 0; i < node->nchildren; i++)
            pd_emit_storage(f, node->children[i], nrows);
        break;
    }
}

static void pd_emit_accessors(FILE *f, const pd_col_node_t *node)
{
    const char *p = node->prefix;
    switch (node->typ->kind) {
    case PK_BOOL:
        fprintf(f, "bool tr_projectile_defaults_%s(int32_t id)\n"
                   "{\n"
                   "    return k_%s[row_index(id)] != 0;\n"
                   "}\n\n", p, p);
        break;
    case PK_I32:
        fprintf(f, "int32_t tr_projectile_defaults_%s(int32_t id)\n"
                   "{\n"
                   "    return k_%s[row_index(id)];\n"
                   "}\n\n", p, p);
        break;
    case PK_F32:
        fprintf(f, "uint32_t tr_projectile_defaults_%s_bits(int32_t id)\n"
                   "{\n"
                   "    return k_%s[row_index(id)];\n"
                   "}\n\n"
                   "float tr_projectile_defaults_%s(int32_t id)\n"
                   "{\n"
                   "    return tr_projectile_defaults_f32_from_bits(tr_projectile_defaults_%s_bits(id));\n"
                   "}\n\n", p, p, p, p);
        break;
    case PK_STR:
        fprintf(f, "const char *tr_projectile_defaults_%s(int32_t id)\n"
                   "{\n"
                   "    uint16_t off;\n"
                   "    off = k_%s_off[row_index(id)];\n"
                   "    if (off == UINT16_MAX)\n"
                   "        return NULL;\n"
                   "    return k_strings + (size_t)off;\n"
                   "}\n\n", p, p);
        break;
    case PK_NULL:
        fprintf(f, "const char *tr_projectile_defaults_%s(int32_t id)\n"
                   "{\n"
                   "    (void)row_index(id);\n"
                   "    return NULL;\n"
                   "}\n\n", p);
        break;
    case PK_LIST:
        fprintf(f, "int32_t tr_projectile_defaults_%s_count(int32_t id)\n"
                   "{\n"
                   "    return (int32_t)k_%s_count[row_index(id)];\n"
                   "}\n\n", p, p);
        if (node->list_ek == 1) {
            fprintf(f, "int32_t tr_projectile_defaults_%s_at(int32_t id, int32_t index)\n"
                       "{\n"
                       "    size_t row;\n"
                       "    size_t idx;\n"
                       "    row = row_index(id);\n"
                       "    idx = elem_index(k_%s_count[row], index);\n"
                       "    return k_%s_pool[(size_t)k_%s_off[row] + idx];\n"
                       "}\n\n", p, p, p, p);
        } else if (node->list_ek == 2) {
            fprintf(f, "uint32_t tr_projectile_defaults_%s_bits(int32_t id, int32_t index)\n"
                       "{\n"
                       "    size_t row;\n"
                       "    size_t idx;\n"
                       "    row = row_index(id);\n"
                       "    idx = elem_index(k_%s_count[row], index);\n"
                       "    return k_%s_pool[(size_t)k_%s_off[row] + idx];\n"
                       "}\n\n"
                       "float tr_projectile_defaults_%s_at(int32_t id, int32_t index)\n"
                       "{\n"
                       "    return tr_projectile_defaults_f32_from_bits(tr_projectile_defaults_%s_bits(id, index));\n"
                       "}\n\n", p, p, p, p, p, p);
        } else if (node->list_ek == 3) {
            const char *axes[2] = { "x", "y" };
            for (int a = 0; a < 2; a++) {
                const char *ax = axes[a];
                fprintf(f, "uint32_t tr_projectile_defaults_%s_%s_bits(int32_t id, int32_t index)\n"
                           "{\n"
                           "    size_t row;\n"
                           "    size_t idx;\n"
                           "    row = row_index(id);\n"
                           "    idx = elem_index(k_%s_count[row], index);\n"
                           "    return k_%s_%s[(size_t)k_%s_off[row] + idx];\n"
                           "}\n\n"
                           "float tr_projectile_defaults_%s_%s(int32_t id, int32_t index)\n"
                           "{\n"
                           "    return tr_projectile_defaults_f32_from_bits(tr_projectile_defaults_%s_%s_bits(id, index));\n"
                           "}\n\n", p, ax, p, p, ax, p, p, ax, p, ax);
            }
        }
        break;
    case PK_OBJ:
        if (node->typ->nullable) {
            fprintf(f, "bool tr_projectile_defaults_%s_is_null(int32_t id)\n"
                       "{\n"
                       "    return k_%s_is_null[row_index(id)] != 0;\n"
                       "}\n\n", p, p);
        }
        for (size_t i = 0; i < node->nchildren; i++)
            pd_emit_accessors(f, node->children[i]);
        break;
    }
}

static void pd_emit_dump_value(FILE *f, const char *prefix, const ptype_t *typ)
{
    switch (typ->kind) {
    case PK_BOOL:
        fprintf(f, "    fputs(tr_projectile_defaults_%s(id) ? \"true\" : \"false\", stdout);\n", prefix);
        break;
    case PK_I32:
        fprintf(f, "    fprintf(stdout, \"%%d\", (int)tr_projectile_defaults_%s(id));\n", prefix);
        break;
    case PK_F32:
        fprintf(f, "    emit_f32(tr_projectile_defaults_%s_bits(id));\n", prefix);
        break;
    case PK_STR:
        fprintf(f, "    emit_str(tr_projectile_defaults_%s(id));\n", prefix);
        break;
    case PK_NULL:
        fprintf(f, "    (void)tr_projectile_defaults_%s(id);\n", prefix);
        fputs("    fputs(\"null\", stdout);\n", f);
        break;
    case PK_LIST:
        fprintf(f, "    n = tr_projectile_defaults_%s_count(id);\n", prefix);
        fputs("    fputc('[', stdout);\n", f);
        fputs("    for (i = 0; i < n; i++) {\n", f);
        fputs("        if (i != 0)\n", f);
        fputs("            fputc(',', stdout);\n", f);
        if (!typ->elem) {
            fputs("        fprintf(stderr, \"FAIL projectile_defaults nonempty empty-list\\n\");\n", f);
            fputs("        abort();\n", f);
        } else if (typ->elem->kind == PK_I32) {
            fprintf(f, "        fprintf(stdout, \"%%d\", (int)tr_projectile_defaults_%s_at(id, i));\n", prefix);
        } else if (typ->elem->kind == PK_F32) {
            fprintf(f, "        emit_f32(tr_projectile_defaults_%s_bits(id, i));\n", prefix);
        } else if (typ->elem->kind == PK_OBJ) {
            fputs("        fputs(\"{\\\"x\\\":\", stdout);\n", f);
            fprintf(f, "        emit_f32(tr_projectile_defaults_%s_x_bits(id, i));\n", prefix);
            fputs("        fputs(\",\\\"y\\\":\", stdout);\n", f);
            fprintf(f, "        emit_f32(tr_projectile_defaults_%s_y_bits(id, i));\n", prefix);
            fputs("        fputc('}', stdout);\n", f);
        }
        fputs("    }\n", f);
        fputs("    fputc(']', stdout);\n", f);
        break;
    case PK_OBJ:
        if (typ->nullable) {
            fprintf(f, "    if (tr_projectile_defaults_%s_is_null(id)) {\n", prefix);
            fputs("        fputs(\"null\", stdout);\n", f);
            fputs("    } else {\n", f);
            fputs("        fputc('{', stdout);\n", f);
            for (size_t i = 0; i < typ->nfields; i++) {
                if (i > 0) fputs("        fputc(',', stdout);\n", f);
                fputs("        fputs(\"\\\"", f);
                fputs_c_escaped(f, typ->fields[i].key);
                fputs("\\\":\", stdout);\n", f);
                size_t len = strlen(prefix) + 1 + strlen(typ->fields[i].cname) + 1;
                char *cp = xmalloc(len);
                snprintf(cp, len, "%s_%s", prefix, typ->fields[i].cname);
                pd_emit_dump_value(f, cp, typ->fields[i].type);
                free(cp);
            }
            fputs("        fputc('}', stdout);\n", f);
            fputs("    }\n", f);
        } else {
            fputs("    fputc('{', stdout);\n", f);
            for (size_t i = 0; i < typ->nfields; i++) {
                if (i > 0) fputs("    fputc(',', stdout);\n", f);
                fputs("    fputs(\"\\\"", f);
                fputs_c_escaped(f, typ->fields[i].key);
                fputs("\\\":\", stdout);\n", f);
                size_t len = strlen(prefix) + 1 + strlen(typ->fields[i].cname) + 1;
                char *cp = xmalloc(len);
                snprintf(cp, len, "%s_%s", prefix, typ->fields[i].cname);
                pd_emit_dump_value(f, cp, typ->fields[i].type);
                free(cp);
            }
            fputs("    fputc('}', stdout);\n", f);
        }
        break;
    }
}

static int cmd_projectile_defaults(int argc, char **argv)
{
    const char *dump_path = NULL, *manifest_path = NULL;
    const char *out_c = NULL, *out_h = NULL, *out_dump_c = NULL;
    for (int i = 0; i < argc; i++) {
        if (strcmp(argv[i], "--dump") == 0 && i + 1 < argc) dump_path = argv[++i];
        else if (strcmp(argv[i], "--manifest") == 0 && i + 1 < argc) manifest_path = argv[++i];
        else if (strcmp(argv[i], "--out-c") == 0 && i + 1 < argc) out_c = argv[++i];
        else if (strcmp(argv[i], "--out-h") == 0 && i + 1 < argc) out_h = argv[++i];
        else if (strcmp(argv[i], "--out-dump-c") == 0 && i + 1 < argc) out_dump_c = argv[++i];
        else {
            fprintf(stderr, "FAIL projectile-defaults: unknown arg %s\n", argv[i]);
            return 2;
        }
    }
    if (!dump_path || !manifest_path || !out_c || !out_h) {
        fprintf(stderr, "usage: gen_proj_item projectile-defaults --dump PATH --manifest PATH --out-c PATH --out-h PATH [--out-dump-c PATH]\n");
        return 2;
    }

    size_t raw_len = 0;
    char *raw = tg_read_file(dump_path, &raw_len);
    char sha[65];
    tg_sha256_hex(raw, raw_len, sha);

    size_t nf32 = 0;
    pd_f32_entry_t *f32_json = pd_collect_f32_json(raw, &nf32);
    if (nf32 == 0) jdom_die("projectile_defaults: no f32 values in dump");

    jarena_t arena = {0};
    size_t rcap = 1024, nrows = 0;
    jval_t **rows = xmalloc(rcap * sizeof(jval_t *));
    for (char *p = raw; *p; ) {
        char *nl = strchr(p, '\n');
        if (nl) *nl = 0;
        /* Strip trailing \r if present */
        size_t llen = strlen(p);
        if (llen > 0 && p[llen - 1] == '\r') p[--llen] = 0;
        if (llen > 0) {
            jval_t *r = j_parse(&arena, p);
            if (r->type != J_OBJ) jdom_die("projectile_defaults: row is not an object");
            for (size_t k = 1; k < r->u.obj.n; k++) {
                if (strcmp(r->u.obj.kvs[k - 1].key, r->u.obj.kvs[k].key) >= 0)
                    jdom_die("projectile_defaults: row keys are not sorted");
            }
            if (nrows == rcap) {
                rcap *= 2;
                rows = xrealloc(rows, rcap * sizeof(jval_t *));
            }
            rows[nrows++] = r;
        }
        if (!nl) break;
        p = nl + 1;
    }
    free(raw);

    if (nrows != PD_EXPECTED_ROWS)
        jdom_die("projectile_defaults: unexpected row count");
    for (size_t i = 0; i < nrows; i++) {
        const jval_t *idv = j_obj_get(rows[i], "id");
        if (!idv || idv->type != J_INT || (size_t)idv->u.i != i)
            jdom_die("projectile_defaults: row id mismatch");
    }

    /* Check manifest */
    tg_check_manifest(&arena, manifest_path, "projectile_defaults", sha, nrows);
    {
        size_t mlen = 0;
        char *mbuf = tg_read_file(manifest_path, &mlen);
        jval_t *m = j_parse(&arena, mbuf);
        free(mbuf);
        const jval_t *pc = j_obj_get(m, "projectile_id_count");
        if (!pc || pc->type != J_INT || pc->u.i != PD_EXPECTED_ROWS)
            jdom_die("projectile_defaults: manifest projectile_id_count mismatch");
    }

    /* Schema inference */
    size_t nfields = rows[0]->u.obj.n;
    pfield_t *fields = xcalloc(nfields, sizeof(pfield_t));
    for (size_t f = 0; f < nfields; f++) {
        const char *key = rows[0]->u.obj.kvs[f].key;
        ptype_t *kind = NULL;
        for (size_t r = 0; r < nrows; r++) {
            const jval_t *v = j_obj_get(rows[r], key);
            if (!v) jdom_die("projectile_defaults: row missing key");
            kind = pd_merge_kind(kind, pd_infer_kind(v));
        }
        if (!kind) jdom_die("projectile_defaults: no kind for key");
        fields[f].key = xstrdup(key);
        fields[f].cname = pd_c_ident(key);
        fields[f].type = kind;
    }

    /* Build columns */
    pd_strtab_t strings;
    pd_strtab_init(&strings);
    pd_col_node_t **cols = xcalloc(nfields, sizeof(pd_col_node_t *));
    const jval_t **col_vals = xmalloc(nrows * sizeof(jval_t *));
    for (size_t f = 0; f < nfields; f++) {
        for (size_t r = 0; r < nrows; r++)
            col_vals[r] = j_obj_get(rows[r], fields[f].key);
        cols[f] = pd_build_col(fields[f].cname, fields[f].type, col_vals, nrows, &strings);
    }
    free(col_vals);

    /* Emit header */
    char *hbuf = NULL;
    size_t hlen = 0;
    FILE *hf = open_memstream(&hbuf, &hlen);
    fputs("/* Generated by tools/tables/gen_projectile_defaults.py. Do not hand-edit. */\n\n"
          "#ifndef TERRARIA_TABLES_PROJECTILE_DEFAULTS_H\n"
          "#define TERRARIA_TABLES_PROJECTILE_DEFAULTS_H\n\n"
          "#include <stdbool.h>\n"
          "#include <stdint.h>\n\n"
          "enum {\n", hf);
    fprintf(hf, "    TR_PROJECTILE_DEFAULTS_COUNT = %zu\n", nrows);
    fputs("};\n\n"
          "#define TR_PROJECTILE_DEFAULTS_DUMP_SHA256 \\\n", hf);
    fprintf(hf, "    \"%s\"\n\n", sha);
    fputs("int32_t tr_projectile_defaults_count(void);\n"
          "const char *tr_projectile_defaults_dump_sha256(void);\n"
          "int tr_projectile_defaults_contains(int32_t id);\n"
          "float tr_projectile_defaults_f32_from_bits(uint32_t bits);\n"
          "const char *tr_projectile_defaults_f32_json_value(uint32_t bits);\n\n"
          "/* Unknown ids and out-of-range list indexes abort. */\n", hf);
    for (size_t f = 0; f < nfields; f++)
        pd_write_header_decls(hf, fields[f].cname, fields[f].type);
    fputs("\n#endif\n", hf);
    fclose(hf);

    /* Emit source */
    char *cbuf = NULL;
    size_t clen = 0;
    FILE *cf = open_memstream(&cbuf, &clen);
    fputs("/* Generated by tools/tables/gen_projectile_defaults.py. Do not hand-edit. */\n\n"
          "#include \"terraria/tables/projectile_defaults.h\"\n\n"
          "#include <stddef.h>\n"
          "#include <stdio.h>\n"
          "#include <stdlib.h>\n"
          "#include <string.h>\n\n"
          "static const char k_dump_sha256[] =\n", cf);
    fprintf(cf, "    \"%s\";\n\n", sha);
    fprintf(cf, "static const char k_strings[%zu] = {\n", strings.len);
    for (size_t i = 0; i < strings.len; i += 16) {
        if (i > 0) fputs(",\n", cf);
        fputs("    ", cf);
        for (size_t j = 0; j < 16 && i + j < strings.len; j++) {
            if (j > 0) fputc(',', cf);
            fprintf(cf, "%u", (unsigned)strings.blob[i + j]);
        }
    }
    fputs("\n};\n\n"
          "typedef struct {\n"
          "    uint32_t bits;\n"
          "    const char *json;\n"
          "} tr_pd_f32_json_t;\n\n", cf);
    fprintf(cf, "static const tr_pd_f32_json_t k_f32_json[%zu] = {\n", nf32);
    for (size_t i = 0; i < nf32; i++) {
        fprintf(cf, "    {0x%08xu, \"", f32_json[i].bits);
        fputs_c_escaped(cf, f32_json[i].val);
        fputs("\"},\n", cf);
    }
    fputs("};\n\n", cf);

    for (size_t f = 0; f < nfields; f++)
        pd_emit_storage(cf, cols[f], nrows);

    fputs("static size_t row_index(int32_t id)\n"
          "{\n"
          "    if (id < 0 || id >= TR_PROJECTILE_DEFAULTS_COUNT) {\n"
          "        fprintf(stderr, \"FAIL projectile_defaults unknown id %d\\n\", (int)id);\n"
          "        abort();\n"
          "    }\n"
          "    return (size_t)id;\n"
          "}\n\n"
          "static size_t elem_index(uint32_t count, int32_t index)\n"
          "{\n"
          "    if (index < 0 || (uint32_t)index >= count) {\n"
          "        fprintf(stderr, \"FAIL projectile_defaults index %d count %u\\n\",\n"
          "                (int)index, count);\n"
          "        abort();\n"
          "    }\n"
          "    return (size_t)index;\n"
          "}\n\n"
          "int32_t tr_projectile_defaults_count(void)\n"
          "{\n"
          "    return TR_PROJECTILE_DEFAULTS_COUNT;\n"
          "}\n\n"
          "const char *tr_projectile_defaults_dump_sha256(void)\n"
          "{\n"
          "    return k_dump_sha256;\n"
          "}\n\n"
          "int tr_projectile_defaults_contains(int32_t id)\n"
          "{\n"
          "    return id >= 0 && id < TR_PROJECTILE_DEFAULTS_COUNT;\n"
          "}\n\n"
          "float tr_projectile_defaults_f32_from_bits(uint32_t bits)\n"
          "{\n"
          "    float v;\n"
          "    memcpy(&v, &bits, sizeof(v));\n"
          "    return v;\n"
          "}\n\n"
          "const char *tr_projectile_defaults_f32_json_value(uint32_t bits)\n"
          "{\n"
          "    size_t lo;\n"
          "    size_t hi;\n"
          "    lo = 0;\n"
          "    hi = sizeof(k_f32_json) / sizeof(k_f32_json[0]);\n"
          "    while (lo < hi) {\n"
          "        size_t mid;\n"
          "        uint32_t found;\n"
          "        mid = lo + (hi - lo) / 2u;\n"
          "        found = k_f32_json[mid].bits;\n"
          "        if (found == bits)\n"
          "            return k_f32_json[mid].json;\n"
          "        if (found < bits)\n"
          "            lo = mid + 1u;\n"
          "        else\n"
          "            hi = mid;\n"
          "    }\n"
          "    fprintf(stderr, \"FAIL projectile_defaults unknown f32 bits 0x%08x\\n\", bits);\n"
          "    abort();\n"
          "    return NULL;\n"
          "}\n\n", cf);

    for (size_t f = 0; f < nfields; f++)
        pd_emit_accessors(cf, cols[f]);
    fclose(cf);
    /* Python write_source appends "\n" after each accessor and joins with "\n",
     * which leaves a single trailing newline (not two). Remove the extra '\n'
     * appended after the final accessor's closing brace if present. */
    if (clen >= 2 && cbuf[clen - 1] == '\n' && cbuf[clen - 2] == '\n') {
        clen--;
        cbuf[clen] = 0;
    }

    tg_write_if_changed(out_h, hbuf, hlen);
    tg_write_if_changed(out_c, cbuf, clen);

    if (out_dump_c) {
        char *dbuf = NULL;
        size_t dlen = 0;
        FILE *df = open_memstream(&dbuf, &dlen);
        fputs("/* Prints projectile default rows in the oracle dump json encoding.\n"
              " * Uses only public accessors from projectile_defaults.h. */\n\n"
              "#include <stdio.h>\n"
              "#include <stdint.h>\n"
              "#include <stdlib.h>\n"
              "#include \"terraria/tables/projectile_defaults.h\"\n\n"
              "static void emit_str(const char *s)\n"
              "{\n"
              "    const unsigned char *p;\n"
              "    if (s == NULL) {\n"
              "        fputs(\"null\", stdout);\n"
              "        return;\n"
              "    }\n"
              "    fputc('\"', stdout);\n"
              "    p = (const unsigned char *)s;\n"
              "    for (; *p != 0; p++) {\n"
              "        unsigned char c;\n"
              "        c = *p;\n"
              "        if (c == '\"' || c == '\\\\') {\n"
              "            fputc('\\\\', stdout);\n"
              "            fputc((int)c, stdout);\n"
              "        } else if (c == '\\n') {\n"
              "            fputs(\"\\\\n\", stdout);\n"
              "        } else if (c < 0x20u) {\n"
              "            fprintf(stdout, \"\\\\u%04x\", (unsigned)c);\n"
              "        } else {\n"
              "            fputc((int)c, stdout);\n"
              "        }\n"
              "    }\n"
              "    fputc('\"', stdout);\n"
              "}\n\n"
              "static void emit_f32(uint32_t bits)\n"
              "{\n"
              "    const char *val;\n"
              "    val = tr_projectile_defaults_f32_json_value(bits);\n"
              "    fprintf(stdout, \"{\\\"bits\\\":\\\"%08x\\\",\\\"value\\\":%s}\", bits, val);\n"
              "}\n\n"
              "static void emit_row(int32_t id)\n"
              "{\n"
              "    int32_t i;\n"
              "    int32_t n;\n"
              "    fputc('{', stdout);\n", df);
        for (size_t f = 0; f < nfields; f++) {
            if (f > 0) fputs("    fputc(',', stdout);\n", df);
            fputs("    fputs(\"\\\"", df);
            fputs_c_escaped(df, fields[f].key);
            fputs("\\\":\", stdout);\n", df);
            pd_emit_dump_value(df, fields[f].cname, fields[f].type);
        }
        fputs("    fputc('}', stdout);\n"
              "}\n\n"
              "int main(void)\n"
              "{\n"
              "    int32_t id;\n"
              "    int32_t count;\n"
              "    count = tr_projectile_defaults_count();\n"
              "    for (id = 0; id < count; id++) {\n"
              "        emit_row(id);\n"
              "        fputc('\\n', stdout);\n"
              "    }\n"
              "    return 0;\n"
              "}\n", df);
        fclose(df);
        tg_write_if_changed(out_dump_c, dbuf, dlen);
        free(dbuf);
    }

    printf("PASS gen_projectile_defaults rows=%zu sha256=%s hdr=%zu src=%zu fields=%zu skipped=0\n",
           nrows, sha, hlen, clen, nfields);

    free(hbuf);
    free(cbuf);
    for (size_t f = 0; f < nfields; f++) {
        pd_col_free(cols[f]);
        free(fields[f].key);
        free(fields[f].cname);
        ptype_free(fields[f].type);
    }
    free(cols);
    free(fields);
    pd_strtab_free(&strings);
    for (size_t i = 0; i < nf32; i++) free(f32_json[i].val);
    free(f32_json);
    free(rows);
    jarena_free(&arena);
    return 0;
}

/* =========================================================================
 * PART 2: item-defaults (port of gen_item_defaults.py)
 * ========================================================================= */

#define ID_NULL_U8  255u
#define ID_NULL_U16 65535u

typedef enum {
    IK_NULL = 0,
    IK_BOOL,
    IK_INT,
    IK_F32,
    IK_STR,
    IK_LIST,
    IK_OBJ
} ikind_t;

/* Hash-indexed string table (preserves insertion order) */
typedef struct {
    char **items;
    size_t *lens;
    size_t n, cap;
    int *buckets;   /* -1 = empty, else index into items */
    size_t nbuckets;
} id_strings_t;

static void id_strings_init(id_strings_t *st)
{
    memset(st, 0, sizeof(*st));
    st->nbuckets = 1024;
    st->buckets = xmalloc(st->nbuckets * sizeof(int));
    for (size_t i = 0; i < st->nbuckets; i++) st->buckets[i] = -1;
}

static void id_strings_rehash(id_strings_t *st, size_t new_nb)
{
    free(st->buckets);
    st->nbuckets = new_nb;
    st->buckets = xmalloc(new_nb * sizeof(int));
    for (size_t i = 0; i < new_nb; i++) st->buckets[i] = -1;
    for (size_t i = 0; i < st->n; i++) {
        uint64_t h = fnv1a_bytes(st->items[i], st->lens[i]);
        size_t slot = (size_t)(h & (new_nb - 1));
        while (st->buckets[slot] != -1) slot = (slot + 1) & (new_nb - 1);
        st->buckets[slot] = (int)i;
    }
}

static uint32_t id_strings_add(id_strings_t *st, const char *s, size_t len)
{
    if (st->n * 2 >= st->nbuckets) id_strings_rehash(st, st->nbuckets * 2);
    uint64_t h = fnv1a_bytes(s, len);
    size_t slot = (size_t)(h & (st->nbuckets - 1));
    while (st->buckets[slot] != -1) {
        int idx = st->buckets[slot];
        if (st->lens[idx] == len && memcmp(st->items[idx], s, len) == 0)
            return (uint32_t)idx;
        slot = (slot + 1) & (st->nbuckets - 1);
    }
    if (st->n == st->cap) {
        st->cap = st->cap ? st->cap * 2 : 256;
        st->items = xrealloc(st->items, st->cap * sizeof(char *));
        st->lens = xrealloc(st->lens, st->cap * sizeof(size_t));
    }
    char *cp = xmalloc(len + 1);
    memcpy(cp, s, len);
    cp[len] = 0;
    uint32_t idx = (uint32_t)st->n;
    st->items[idx] = cp;
    st->lens[idx] = len;
    st->buckets[slot] = (int)idx;
    st->n++;
    return idx;
}

static void id_strings_free(id_strings_t *st)
{
    for (size_t i = 0; i < st->n; i++) free(st->items[i]);
    free(st->items);
    free(st->lens);
    free(st->buckets);
}

static char *id_c_ident(const char *key)
{
    size_t n = strlen(key);
    const char *start = key;
    size_t len = n;
    if (n > 17 && key[0] == '<' && strncmp(key + n - 16, ">k__BackingField", 16) == 0) {
        start = key + 1;
        len = n - 17;
    }
    while (len > 0 && *start == '_') { start++; len--; }
    char *t = xmalloc(len * 3 + 8);
    size_t w = 0;
    for (size_t i = 0; i < len; i++) {
        unsigned char c = (unsigned char)start[i];
        if (i > 0 && (islower((unsigned char)start[i - 1]) || isdigit((unsigned char)start[i - 1])) && isupper(c)) {
            t[w++] = '_';
        } else if (i > 0 && isupper((unsigned char)start[i - 1]) && isupper(c) &&
                   i + 1 < len && islower((unsigned char)start[i + 1])) {
            t[w++] = '_';
        }
        t[w++] = (char)tolower(c);
    }
    t[w] = 0;
    if (w == 0) jdom_die("item_defaults: empty C identifier for key");
    if (isdigit((unsigned char)t[0])) {
        memmove(t + 2, t, w + 1);
        t[0] = 'n';
        t[1] = '_';
    }
    return t;
}

static int id_is_f32(const jval_t *v)
{
    if (!v || v->type != J_OBJ || v->u.obj.n != 2) return 0;
    return j_obj_get(v, "bits") != NULL && j_obj_get(v, "value") != NULL;
}

static uint32_t id_parse_bits32(const jval_t *v)
{
    const jval_t *b = j_obj_get(v, "bits");
    if (!b || b->type != J_STR || b->u.str.len != 8)
        jdom_die("item_defaults: bad f32 bits");
    return (uint32_t)strtoul(b->u.str.s, NULL, 16);
}

static int cmp_jkv_ptr(const void *a, const void *b)
{
    const jkv_t *ka = *(const jkv_t *const *)a;
    const jkv_t *kb = *(const jkv_t *const *)b;
    return strcmp(ka->key, kb->key);
}

static void id_json_canon_write(FILE *f, const jval_t *v)
{
    if (!v || v->type == J_NULL) { fputs("null", f); return; }
    switch (v->type) {
    case J_NULL: fputs("null", f); break;
    case J_BOOL: fputs(v->u.b ? "true" : "false", f); break;
    case J_INT:  fprintf(f, "%lld", (long long)v->u.i); break;
    case J_NUM:  fwrite(v->u.str.s, 1, v->u.str.len, f); break;
    case J_STR:
        fputc('"', f);
        for (size_t i = 0; i < v->u.str.len; i++) {
            unsigned char c = (unsigned char)v->u.str.s[i];
            switch (c) {
            case '"':  fputs("\\\"", f); break;
            case '\\': fputs("\\\\", f); break;
            case '\b': fputs("\\b", f); break;
            case '\f': fputs("\\f", f); break;
            case '\n': fputs("\\n", f); break;
            case '\r': fputs("\\r", f); break;
            case '\t': fputs("\\t", f); break;
            default:
                if (c < 0x20u) fprintf(f, "\\u%04x", (unsigned)c);
                else fputc((int)c, f);
                break;
            }
        }
        fputc('"', f);
        break;
    case J_ARR:
        fputc('[', f);
        for (size_t i = 0; i < v->u.arr.n; i++) {
            if (i > 0) fputc(',', f);
            id_json_canon_write(f, v->u.arr.items[i]);
        }
        fputc(']', f);
        break;
    case J_OBJ: {
        size_t n = v->u.obj.n;
        const jkv_t **sorted = n ? xmalloc(n * sizeof(jkv_t *)) : NULL;
        for (size_t i = 0; i < n; i++) sorted[i] = &v->u.obj.kvs[i];
        qsort(sorted, n, sizeof(jkv_t *), cmp_jkv_ptr);
        fputc('{', f);
        for (size_t i = 0; i < n; i++) {
            if (i > 0) fputc(',', f);
            fputc('"', f);
            fputs_c_escaped(f, sorted[i]->key);
            fputs("\":", f);
            id_json_canon_write(f, sorted[i]->val);
        }
        fputc('}', f);
        free(sorted);
        break;
    }
    }
}

static char *id_json_canon(const jval_t *v, size_t *out_len)
{
    char *buf = NULL;
    size_t len = 0;
    FILE *f = open_memstream(&buf, &len);
    id_json_canon_write(f, v);
    fclose(f);
    *out_len = len;
    return buf;
}

static const char *id_int_ctype(int64_t mn, int64_t mx, int *out_bytes)
{
    if (mn >= 0 && mx <= 255) { *out_bytes = 1; return "uint8_t"; }
    if (mn >= -128 && mx <= 127) { *out_bytes = 1; return "int8_t"; }
    if (mn >= 0 && mx <= 65535) { *out_bytes = 2; return "uint16_t"; }
    if (mn >= -32768 && mx <= 32767) { *out_bytes = 2; return "int16_t"; }
    if (mn >= 0 && mx <= (int64_t)0xFFFFFFFFLL) { *out_bytes = 4; return "uint32_t"; }
    if (mn >= -2147483648LL && mx <= 2147483647LL) { *out_bytes = 4; return "int32_t"; }
    jdom_die("item_defaults: int range does not fit C32");
    return "int32_t";
}

static int id_intern_worth(size_t n, size_t nunique, int value_bytes)
{
    if (nunique <= 1) return 0;
    size_t index_bytes = (nunique <= 255) ? 1 : 2;
    size_t intern_cost = nunique * (size_t)value_bytes + n * index_bytes;
    size_t raw_cost = n * (size_t)value_bytes;
    return intern_cost < raw_cost;
}

typedef struct id_col id_col_t;

struct id_col {
    char *key;
    char *ident;
    ikind_t kind;
    int nullable;
    int constant;
    int const_b;
    int64_t const_i;
    uint32_t const_u32;
    uint32_t const_str_idx;
    const char *storage;
    const char *ret;
    int unsigned_ret;
    int null_sent;          /* -1 if none, else 255 or 65535 */
    size_t nrows;           /* n for this column (or nunique for obj children) */

    /* Data arrays */
    uint8_t *bool_vals;     /* IK_BOOL non-const */
    int64_t *i_vals;        /* IK_INT non-interned */
    uint32_t *u32_vals;     /* IK_F32 non-interned */
    int64_t *uniq_i;        /* IK_INT interned (nullable or non-nullable) */
    uint8_t *uniq_null;     /* IK_INT nullable */
    uint32_t *uniq_u32;     /* IK_F32 interned */
    size_t nunique;
    uint32_t *index;        /* IK_INT interned, IK_F32 interned, IK_STR, IK_OBJ */

    /* IK_LIST */
    uint8_t *list_null;     /* NULL if not nullable */
    uint32_t *list_off;
    uint32_t *list_cnt;
    int32_t *list_pool;
    size_t list_pool_len;

    /* IK_OBJ */
    id_col_t **children;
    size_t nchildren;
};

static ikind_t id_classify_leaf(const jval_t *const *vals, size_t n, int *out_has_null)
{
    int has_null = 0;
    int seen_kind = -1;
    const jval_t *first_obj = NULL;
    for (size_t i = 0; i < n; i++) {
        const jval_t *v = vals[i];
        if (!v || v->type == J_NULL) { has_null = 1; continue; }
        ikind_t k;
        if (v->type == J_BOOL) k = IK_BOOL;
        else if (v->type == J_INT) k = IK_INT;
        else if (v->type == J_STR) k = IK_STR;
        else if (v->type == J_ARR) k = IK_LIST;
        else if (id_is_f32(v)) k = IK_F32;
        else if (v->type == J_OBJ) {
            k = IK_OBJ;
            if (!first_obj) first_obj = v;
            else {
                if (v->u.obj.n != first_obj->u.obj.n)
                    jdom_die("item_defaults: object key mismatch");
                for (size_t j = 0; j < v->u.obj.n; j++) {
                    if (strcmp(v->u.obj.kvs[j].key, first_obj->u.obj.kvs[j].key) != 0)
                        jdom_die("item_defaults: object key mismatch");
                }
            }
        } else {
            jdom_die("item_defaults: unsupported dump value type");
            return IK_NULL;
        }
        if (seen_kind == -1) seen_kind = (int)k;
        else if (seen_kind != (int)k) jdom_die("item_defaults: mixed dump types");
    }
    *out_has_null = has_null;
    return (seen_kind == -1) ? IK_NULL : (ikind_t)seen_kind;
}

static id_col_t *id_analyze_field(const char *key, const char *ident,
                                  const jval_t *const *vals, size_t n,
                                  id_strings_t *strings)
{
    id_col_t *col = xcalloc(1, sizeof(id_col_t));
    col->key = xstrdup(key);
    col->ident = xstrdup(ident);
    col->null_sent = -1;
    col->nrows = n;

    int has_null = 0;
    ikind_t kind = id_classify_leaf(vals, n, &has_null);
    col->kind = kind;
    col->nullable = has_null;

    if (kind == IK_NULL) {
        col->constant = 1;
        col->nullable = 1;
        return col;
    }

    if (kind == IK_BOOL) {
        if (has_null) jdom_die("item_defaults: nullable bool not supported");
        int first = vals[0]->u.b ? 1 : 0;
        int all_same = 1;
        for (size_t i = 1; i < n; i++) {
            if ((vals[i]->u.b ? 1 : 0) != first) { all_same = 0; break; }
        }
        if (all_same) {
            col->constant = 1;
            col->const_b = first;
        } else {
            col->bool_vals = xmalloc(n);
            for (size_t i = 0; i < n; i++) col->bool_vals[i] = vals[i]->u.b ? 1 : 0;
            col->storage = "bit";
        }
        col->ret = "bool";
        return col;
    }

    if (kind == IK_INT) {
        if (has_null) {
            size_t ucap = 16, nu = 0;
            int64_t *uniq_i = xmalloc(ucap * sizeof(int64_t));
            uint8_t *uniq_null = xmalloc(ucap);
            uint32_t *index = xmalloc(n * sizeof(uint32_t));
            for (size_t i = 0; i < n; i++) {
                int is_n = (!vals[i] || vals[i]->type == J_NULL);
                int64_t iv = is_n ? 0 : vals[i]->u.i;
                size_t found = nu;
                for (size_t u = 0; u < nu; u++) {
                    if (uniq_null[u] == is_n && (is_n || uniq_i[u] == iv)) { found = u; break; }
                }
                if (found == nu) {
                    if (nu == ucap) {
                        ucap *= 2;
                        uniq_i = xrealloc(uniq_i, ucap * sizeof(int64_t));
                        uniq_null = xrealloc(uniq_null, ucap);
                    }
                    uniq_i[nu] = iv;
                    uniq_null[nu] = (uint8_t)is_n;
                    nu++;
                }
                index[i] = (uint32_t)found;
            }
            col->uniq_i = uniq_i;
            col->uniq_null = uniq_null;
            col->nunique = nu;
            col->index = index;
            col->storage = (nu <= 255) ? "uint8_t" : "uint16_t";
            col->ret = "int32_t";
            col->nullable = 1;
            return col;
        }

        int64_t *ints = xmalloc(n * sizeof(int64_t));
        int64_t mn = vals[0]->u.i, mx = vals[0]->u.i;
        for (size_t i = 0; i < n; i++) {
            int64_t v = vals[i]->u.i;
            ints[i] = v;
            if (v < mn) mn = v;
            if (v > mx) mx = v;
        }
        int vbytes = 0;
        col->storage = id_int_ctype(mn, mx, &vbytes);
        col->ret = (strcmp(col->storage, "uint32_t") == 0) ? "uint32_t" : "int32_t";
        col->unsigned_ret = (strcmp(col->ret, "uint32_t") == 0);

        /* Collect unique values in first-seen order using hash table */
        size_t nb = 16;
        while (nb < n * 2) nb *= 2;
        int *buckets = xmalloc(nb * sizeof(int));
        for (size_t i = 0; i < nb; i++) buckets[i] = -1;
        size_t ucap = 32, nu = 0;
        int64_t *uniq = xmalloc(ucap * sizeof(int64_t));
        uint32_t *index = xmalloc(n * sizeof(uint32_t));
        for (size_t i = 0; i < n; i++) {
            int64_t v = ints[i];
            uint64_t h = fnv1a_bytes(&v, sizeof(v));
            size_t slot = (size_t)(h & (nb - 1));
            int hit = -1;
            while (buckets[slot] != -1) {
                if (uniq[buckets[slot]] == v) { hit = buckets[slot]; break; }
                slot = (slot + 1) & (nb - 1);
            }
            if (hit == -1) {
                if (nu == ucap) {
                    ucap *= 2;
                    uniq = xrealloc(uniq, ucap * sizeof(int64_t));
                }
                hit = (int)nu;
                uniq[nu++] = v;
                buckets[slot] = hit;
            }
            index[i] = (uint32_t)hit;
        }
        free(buckets);

        if (nu == 1) {
            col->constant = 1;
            col->const_i = ints[0];
            free(ints);
            free(uniq);
            free(index);
            return col;
        }
        if (id_intern_worth(n, nu, vbytes)) {
            col->uniq_i = uniq;
            col->nunique = nu;
            col->index = index;
            free(ints);
        } else {
            col->i_vals = ints;
            free(uniq);
            free(index);
        }
        return col;
    }

    if (kind == IK_F32) {
        if (has_null) jdom_die("item_defaults: nullable f32 not supported");
        uint32_t *bits = xmalloc(n * sizeof(uint32_t));
        for (size_t i = 0; i < n; i++) bits[i] = id_parse_bits32(vals[i]);
        col->storage = "uint32_t";
        col->ret = "uint32_t";

        size_t nb = 16;
        while (nb < n * 2) nb *= 2;
        int *buckets = xmalloc(nb * sizeof(int));
        for (size_t i = 0; i < nb; i++) buckets[i] = -1;
        size_t ucap = 32, nu = 0;
        uint32_t *uniq = xmalloc(ucap * sizeof(uint32_t));
        uint32_t *index = xmalloc(n * sizeof(uint32_t));
        for (size_t i = 0; i < n; i++) {
            uint32_t v = bits[i];
            uint64_t h = fnv1a_bytes(&v, sizeof(v));
            size_t slot = (size_t)(h & (nb - 1));
            int hit = -1;
            while (buckets[slot] != -1) {
                if (uniq[buckets[slot]] == v) { hit = buckets[slot]; break; }
                slot = (slot + 1) & (nb - 1);
            }
            if (hit == -1) {
                if (nu == ucap) {
                    ucap *= 2;
                    uniq = xrealloc(uniq, ucap * sizeof(uint32_t));
                }
                hit = (int)nu;
                uniq[nu++] = v;
                buckets[slot] = hit;
            }
            index[i] = (uint32_t)hit;
        }
        free(buckets);

        if (nu == 1) {
            col->constant = 1;
            col->const_u32 = bits[0];
            free(bits);
            free(uniq);
            free(index);
            return col;
        }
        if (id_intern_worth(n, nu, 4)) {
            col->uniq_u32 = uniq;
            col->nunique = nu;
            col->index = index;
            free(bits);
        } else {
            col->u32_vals = bits;
            free(uniq);
            free(index);
        }
        return col;
    }

    if (kind == IK_STR) {
        uint32_t *idxs = xmalloc(n * sizeof(uint32_t));
        for (size_t i = 0; i < n; i++) {
            if (!vals[i] || vals[i]->type == J_NULL) {
                idxs[i] = ID_NULL_U16;
            } else {
                idxs[i] = id_strings_add(strings, vals[i]->u.str.s, vals[i]->u.str.len);
            }
        }
        /* fix_str_constants_to_index lowers any constant str back into index = [idx] * n
         * with constant = 0, so keeping idxs directly produces identical state and string order. */
        col->index = idxs;
        col->storage = "uint16_t";
        col->ret = "const char *";
        col->nullable = has_null;
        return col;
    }

    if (kind == IK_LIST) {
        size_t pcap = 64, plen = 0;
        int32_t *pool = xmalloc(pcap * sizeof(int32_t));
        uint32_t *offs = xmalloc(n * sizeof(uint32_t));
        uint32_t *cnts = xmalloc(n * sizeof(uint32_t));
        uint8_t *is_null = xmalloc(n);
        int any_null = 0;
        int all_empty = 1;
        for (size_t i = 0; i < n; i++) {
            const jval_t *v = vals[i];
            if (!v || v->type == J_NULL) {
                any_null = 1;
                is_null[i] = 1;
                offs[i] = 0;
                cnts[i] = 0;
                continue;
            }
            is_null[i] = 0;
            size_t m = v->u.arr.n;
            if (m > 0) all_empty = 0;
            offs[i] = (uint32_t)plen;
            cnts[i] = (uint32_t)m;
            for (size_t j = 0; j < m; j++) {
                const jval_t *el = v->u.arr.items[j];
                if (el->type != J_INT) jdom_die("item_defaults: list elem not int");
                if (plen == pcap) {
                    pcap *= 2;
                    pool = xrealloc(pool, pcap * sizeof(int32_t));
                }
                pool[plen++] = (int32_t)el->u.i;
            }
        }
        col->nullable = any_null;
        if (any_null) col->list_null = is_null;
        else free(is_null);
        col->list_off = offs;
        col->list_cnt = cnts;
        col->list_pool = pool;
        col->list_pool_len = plen;
        col->ret = "list";
        if (!any_null && all_empty) col->constant = 1;
        return col;
    }

    if (kind == IK_OBJ) {
        size_t nb = 16;
        while (nb < n * 2) nb *= 2;
        int *buckets = xmalloc(nb * sizeof(int));
        for (size_t i = 0; i < nb; i++) buckets[i] = -1;
        size_t ucap = 32, nu = 0;
        char **canons = xmalloc(ucap * sizeof(char *));
        size_t *clens = xmalloc(ucap * sizeof(size_t));
        const jval_t **uniq_objs = xmalloc(ucap * sizeof(jval_t *));
        int *raw_idx = xmalloc(n * sizeof(int));

        for (size_t i = 0; i < n; i++) {
            const jval_t *v = vals[i];
            if (!v || v->type == J_NULL) {
                raw_idx[i] = -1;
                continue;
            }
            size_t clen = 0;
            char *cs = id_json_canon(v, &clen);
            uint64_t h = fnv1a_bytes(cs, clen);
            size_t slot = (size_t)(h & (nb - 1));
            int hit = -1;
            while (buckets[slot] != -1) {
                int idx = buckets[slot];
                if (clens[idx] == clen && memcmp(canons[idx], cs, clen) == 0) {
                    hit = idx;
                    break;
                }
                slot = (slot + 1) & (nb - 1);
            }
            if (hit == -1) {
                if (nu == ucap) {
                    ucap *= 2;
                    canons = xrealloc(canons, ucap * sizeof(char *));
                    clens = xrealloc(clens, ucap * sizeof(size_t));
                    uniq_objs = xrealloc(uniq_objs, ucap * sizeof(jval_t *));
                }
                hit = (int)nu;
                canons[nu] = cs;
                clens[nu] = clen;
                uniq_objs[nu] = v;
                buckets[slot] = hit;
                nu++;
            } else {
                free(cs);
            }
            raw_idx[i] = hit;
        }
        for (size_t i = 0; i < nu; i++) free(canons[i]);
        free(canons);
        free(clens);
        free(buckets);

        if (nu == 0) jdom_die("item_defaults: object field has no non-null value");
        const char *storage;
        int null_sent = -1;
        if (has_null) {
            storage = (nu <= 255) ? "uint8_t" : "uint16_t";
            null_sent = (strcmp(storage, "uint8_t") == 0) ? (int)ID_NULL_U8 : (int)ID_NULL_U16;
        } else {
            storage = (nu <= 256) ? "uint8_t" : "uint16_t";
        }
        uint32_t *index_out = xmalloc(n * sizeof(uint32_t));
        for (size_t i = 0; i < n; i++) {
            index_out[i] = (raw_idx[i] < 0) ? (uint32_t)null_sent : (uint32_t)raw_idx[i];
        }
        free(raw_idx);

        col->nunique = nu;
        col->index = index_out;
        col->nullable = has_null;
        col->storage = storage;
        col->null_sent = null_sent;
        if (nu == 1 && !has_null) col->constant = 1;

        const jval_t *sample = uniq_objs[0];
        col->nchildren = sample->u.obj.n;
        col->children = xcalloc(col->nchildren, sizeof(id_col_t *));
        const jval_t **cvals = xmalloc(nu * sizeof(jval_t *));
        for (size_t c = 0; c < col->nchildren; c++) {
            const char *ck = sample->u.obj.kvs[c].key;
            for (size_t u = 0; u < nu; u++) {
                const jval_t *cv = j_obj_get(uniq_objs[u], ck);
                if (!cv) jdom_die("item_defaults: missing child key");
                cvals[u] = cv;
            }
            char *ci = id_c_ident(ck);
            size_t ilen = strlen(ident) + 1 + strlen(ci) + 1;
            char *full_ident = xmalloc(ilen);
            snprintf(full_ident, ilen, "%s_%s", ident, ci);
            free(ci);
            col->children[c] = id_analyze_field(ck, full_ident, cvals, nu, strings);
            free(full_ident);
        }
        free(cvals);
        free(uniq_objs);
        return col;
    }

    jdom_die("item_defaults: unhandled kind");
    return NULL;
}

static void id_col_free(id_col_t *col)
{
    if (!col) return;
    free(col->key);
    free(col->ident);
    free(col->bool_vals);
    free(col->i_vals);
    free(col->u32_vals);
    free(col->uniq_i);
    free(col->uniq_null);
    free(col->uniq_u32);
    free(col->index);
    free(col->list_null);
    free(col->list_off);
    free(col->list_cnt);
    free(col->list_pool);
    for (size_t i = 0; i < col->nchildren; i++) id_col_free(col->children[i]);
    free(col->children);
    free(col);
}

/* Item array emitters (tabs, 32 per line, trailing comma on every line) */
static void id_emit_i64_array(FILE *f, const char *ctype, const char *name,
                              const int64_t *vals, size_t n, int as_u32)
{
    if (n == 0) {
        fprintf(f, "static const %s %s[1] = {0};\n", ctype, name);
        return;
    }
    fprintf(f, "static const %s %s[%zu] = {\n", ctype, name, n);
    for (size_t i = 0; i < n; i += 32) {
        fputc('\t', f);
        for (size_t j = 0; j < 32 && i + j < n; j++) {
            if (j > 0) fputc(',', f);
            if (as_u32) fprintf(f, "%lluu", (unsigned long long)(uint32_t)vals[i + j]);
            else fprintf(f, "%lld", (long long)vals[i + j]);
        }
        fputs(",\n", f);
    }
    fputs("};\n", f);
}

static void id_emit_u32_array(FILE *f, const char *ctype, const char *name,
                              const uint32_t *vals, size_t n, int with_u)
{
    if (n == 0) {
        fprintf(f, "static const %s %s[1] = {0};\n", ctype, name);
        return;
    }
    fprintf(f, "static const %s %s[%zu] = {\n", ctype, name, n);
    for (size_t i = 0; i < n; i += 32) {
        fputc('\t', f);
        for (size_t j = 0; j < 32 && i + j < n; j++) {
            if (j > 0) fputc(',', f);
            if (with_u) fprintf(f, "%uu", vals[i + j]);
            else fprintf(f, "%u", vals[i + j]);
        }
        fputs(",\n", f);
    }
    fputs("};\n", f);
}

static void id_emit_i32_array(FILE *f, const char *ctype, const char *name,
                              const int32_t *vals, size_t n)
{
    if (n == 0) {
        fprintf(f, "static const %s %s[1] = {0};\n", ctype, name);
        return;
    }
    fprintf(f, "static const %s %s[%zu] = {\n", ctype, name, n);
    for (size_t i = 0; i < n; i += 32) {
        fputc('\t', f);
        for (size_t j = 0; j < 32 && i + j < n; j++) {
            if (j > 0) fputc(',', f);
            fprintf(f, "%d", (int)vals[i + j]);
        }
        fputs(",\n", f);
    }
    fputs("};\n", f);
}

static void id_emit_u8_array(FILE *f, const char *name, const uint8_t *vals, size_t n)
{
    if (n == 0) {
        fprintf(f, "static const uint8_t %s[1] = {0};\n", name);
        return;
    }
    fprintf(f, "static const uint8_t %s[%zu] = {\n", name, n);
    for (size_t i = 0; i < n; i += 32) {
        fputc('\t', f);
        for (size_t j = 0; j < 32 && i + j < n; j++) {
            if (j > 0) fputc(',', f);
            fprintf(f, "%u", (unsigned)vals[i + j]);
        }
        fputs(",\n", f);
    }
    fputs("};\n", f);
}

static void id_emit_bits(FILE *f, const char *name, const uint8_t *bools, size_t n)
{
    size_t nbytes = (n + 7) / 8;
    uint8_t *blob = xcalloc(nbytes ? nbytes : 1, 1);
    for (size_t i = 0; i < n; i++) {
        if (bools[i]) blob[i >> 3] |= (uint8_t)(1u << (i & 7));
    }
    id_emit_u8_array(f, name, blob, nbytes);
    free(blob);
}

static void id_write_col_data(FILE *f, const id_col_t *col)
{
    char nm[256];
    if (col->kind == IK_NULL || (col->constant && col->kind != IK_OBJ && col->kind != IK_LIST))
        return;
    if (col->kind == IK_BOOL && !col->constant) {
        snprintf(nm, sizeof(nm), "k_%s_bits", col->ident);
        id_emit_bits(f, nm, col->bool_vals, col->nrows);
        return;
    }
    if (col->kind == IK_INT && col->nullable) {
        snprintf(nm, sizeof(nm), "k_%s_uniq", col->ident);
        id_emit_i64_array(f, "int32_t", nm, col->uniq_i, col->nunique, 0);
        snprintf(nm, sizeof(nm), "k_%s_null", col->ident);
        id_emit_u8_array(f, nm, col->uniq_null, col->nunique);
        snprintf(nm, sizeof(nm), "k_%s_idx", col->ident);
        id_emit_u32_array(f, col->storage, nm, col->index, col->nrows, 0);
        return;
    }
    if (col->kind == IK_INT && !col->constant) {
        if (col->uniq_i) {
            const char *uc = col->unsigned_ret ? "uint32_t" : "int32_t";
            snprintf(nm, sizeof(nm), "k_%s_uniq", col->ident);
            id_emit_i64_array(f, uc, nm, col->uniq_i, col->nunique, col->unsigned_ret);
            const char *idx_t = (col->nunique <= 255) ? "uint8_t" : "uint16_t";
            snprintf(nm, sizeof(nm), "k_%s_idx", col->ident);
            id_emit_u32_array(f, idx_t, nm, col->index, col->nrows, 0);
        } else {
            snprintf(nm, sizeof(nm), "k_%s", col->ident);
            int as_u32 = (strcmp(col->storage, "uint32_t") == 0);
            id_emit_i64_array(f, col->storage, nm, col->i_vals, col->nrows, as_u32);
        }
        return;
    }
    if (col->kind == IK_F32 && !col->constant) {
        if (col->uniq_u32) {
            snprintf(nm, sizeof(nm), "k_%s_uniq", col->ident);
            id_emit_u32_array(f, "uint32_t", nm, col->uniq_u32, col->nunique, 1);
            const char *idx_t = (col->nunique <= 255) ? "uint8_t" : "uint16_t";
            snprintf(nm, sizeof(nm), "k_%s_idx", col->ident);
            id_emit_u32_array(f, idx_t, nm, col->index, col->nrows, 0);
        } else {
            snprintf(nm, sizeof(nm), "k_%s", col->ident);
            id_emit_u32_array(f, "uint32_t", nm, col->u32_vals, col->nrows, 1);
        }
        return;
    }
    if (col->kind == IK_STR && !col->constant) {
        snprintf(nm, sizeof(nm), "k_%s_idx", col->ident);
        id_emit_u32_array(f, "uint16_t", nm, col->index, col->nrows, 0);
        return;
    }
    if (col->kind == IK_LIST) {
        if (col->list_null) {
            snprintf(nm, sizeof(nm), "k_%s_isnull", col->ident);
            id_emit_bits(f, nm, col->list_null, col->nrows);
        }
        if (!col->constant) {
            snprintf(nm, sizeof(nm), "k_%s_off", col->ident);
            id_emit_u32_array(f, "uint32_t", nm, col->list_off, col->nrows, 1);
            snprintf(nm, sizeof(nm), "k_%s_cnt", col->ident);
            id_emit_u32_array(f, "uint16_t", nm, col->list_cnt, col->nrows, 0);
        }
        snprintf(nm, sizeof(nm), "k_%s_pool", col->ident);
        if (col->list_pool_len > 0) {
            id_emit_i32_array(f, "int32_t", nm, col->list_pool, col->list_pool_len);
        } else {
            int32_t zero = 0;
            id_emit_i32_array(f, "int32_t", nm, &zero, 1);
        }
        return;
    }
    if (col->kind == IK_OBJ) {
        if (!col->constant) {
            snprintf(nm, sizeof(nm), "k_%s_idx", col->ident);
            id_emit_u32_array(f, col->storage, nm, col->index, col->nrows, 0);
        }
        for (size_t i = 0; i < col->nchildren; i++)
            id_write_col_data(f, col->children[i]);
        return;
    }
}

static void id_emit_row_index(FILE *f, const id_col_t *parent)
{
    fputs("\ttr_item_defaults_require(id);\n", f);
    if (!parent) {
        fputs("\tuint32_t u = id;\n", f);
        return;
    }
    if (parent->constant) {
        fputs("\tuint32_t u = 0u;\n", f);
        return;
    }
    fprintf(f, "\tuint32_t u = k_%s_idx[id];\n", parent->ident);
    if (parent->nullable && parent->null_sent >= 0) {
        fprintf(f, "\tif (u == %du)\n\t\tabort();\n", parent->null_sent);
    }
}

static void id_write_col_accessors(FILE *cf, FILE *hf, const id_col_t *col, const id_col_t *parent)
{
    const char *id = col->ident;

    if (col->kind == IK_NULL) {
        fprintf(hf, "bool tr_item_defaults_%s_is_null(uint32_t id);\n", id);
        fprintf(cf, "bool tr_item_defaults_%s_is_null(uint32_t id)\n"
                    "{\n"
                    "\ttr_item_defaults_require(id);\n"
                    "\treturn true;\n"
                    "}\n\n", id);
        return;
    }

    if (col->kind == IK_BOOL) {
        fprintf(hf, "bool tr_item_defaults_%s(uint32_t id);\n", id);
        fprintf(cf, "bool tr_item_defaults_%s(uint32_t id)\n{\n", id);
        id_emit_row_index(cf, parent);
        if (col->constant) {
            fprintf(cf, "\t(void)u;\n\treturn %s;\n}\n\n", col->const_b ? "true" : "false");
        } else {
            fprintf(cf, "\treturn (k_%s_bits[u >> 3] >> (u & 7u)) & 1u;\n}\n\n", id);
        }
        return;
    }

    if (col->kind == IK_INT && col->nullable) {
        fprintf(hf, "bool tr_item_defaults_%s_is_null(uint32_t id);\n", id);
        fprintf(hf, "int32_t tr_item_defaults_%s(uint32_t id);\n", id);
        fprintf(cf, "bool tr_item_defaults_%s_is_null(uint32_t id)\n{\n", id);
        id_emit_row_index(cf, parent);
        fprintf(cf, "\tuint32_t i = k_%s_idx[u];\n"
                    "\treturn k_%s_null[i] != 0;\n"
                    "}\n\n", id, id);
        fprintf(cf, "int32_t tr_item_defaults_%s(uint32_t id)\n{\n", id);
        id_emit_row_index(cf, parent);
        fprintf(cf, "\tuint32_t i = k_%s_idx[u];\n"
                    "\tif (k_%s_null[i] != 0)\n"
                    "\t\tabort();\n"
                    "\treturn k_%s_uniq[i];\n"
                    "}\n\n", id, id, id);
        return;
    }

    if (col->kind == IK_INT) {
        fprintf(hf, "%s tr_item_defaults_%s(uint32_t id);\n", col->ret, id);
        fprintf(cf, "%s tr_item_defaults_%s(uint32_t id)\n{\n", col->ret, id);
        id_emit_row_index(cf, parent);
        if (col->constant) {
            if (col->unsigned_ret)
                fprintf(cf, "\t(void)u;\n\treturn (%s)(%lluu);\n}\n\n", col->ret, (unsigned long long)(uint32_t)col->const_i);
            else
                fprintf(cf, "\t(void)u;\n\treturn (%s)(%lld);\n}\n\n", col->ret, (long long)col->const_i);
        } else if (col->uniq_i) {
            fprintf(cf, "\tuint32_t i = k_%s_idx[u];\n\treturn k_%s_uniq[i];\n}\n\n", id, id);
        } else {
            if (strcmp(col->ret, col->storage) != 0)
                fprintf(cf, "\treturn (%s)(k_%s[u]);\n}\n\n", col->ret, id);
            else
                fprintf(cf, "\treturn (k_%s[u]);\n}\n\n", id);
        }
        return;
    }

    if (col->kind == IK_F32) {
        fprintf(hf, "uint32_t tr_item_defaults_%s_bits(uint32_t id);\n", id);
        fprintf(cf, "uint32_t tr_item_defaults_%s_bits(uint32_t id)\n{\n", id);
        id_emit_row_index(cf, parent);
        if (col->constant) {
            fprintf(cf, "\t(void)u;\n\treturn %uu;\n}\n\n", col->const_u32);
        } else if (col->uniq_u32) {
            fprintf(cf, "\tuint32_t i = k_%s_idx[u];\n\treturn k_%s_uniq[i];\n}\n\n", id, id);
        } else {
            fprintf(cf, "\treturn k_%s[u];\n}\n\n", id);
        }
        return;
    }

    if (col->kind == IK_STR) {
        fprintf(hf, "const char *tr_item_defaults_%s(uint32_t id);\n", id);
        fprintf(cf, "const char *tr_item_defaults_%s(uint32_t id)\n{\n", id);
        id_emit_row_index(cf, parent);
        fprintf(cf, "\treturn tr_item_defaults_str_at(k_%s_idx[u]);\n}\n\n", id);
        if (col->nullable) {
            fprintf(hf, "bool tr_item_defaults_%s_is_null(uint32_t id);\n", id);
            fprintf(cf, "bool tr_item_defaults_%s_is_null(uint32_t id)\n{\n", id);
            id_emit_row_index(cf, parent);
            fprintf(cf, "\treturn k_%s_idx[u] == %uu;\n}\n\n", id, ID_NULL_U16);
        }
        return;
    }

    if (col->kind == IK_LIST) {
        fprintf(hf, "void tr_item_defaults_%s(uint32_t id, uint32_t *offset, uint32_t *count);\n", id);
        fprintf(hf, "const int32_t *tr_item_defaults_%s_pool(void);\n", id);
        if (col->nullable) {
            fprintf(hf, "bool tr_item_defaults_%s_is_null(uint32_t id);\n", id);
            fprintf(cf, "bool tr_item_defaults_%s_is_null(uint32_t id)\n{\n", id);
            id_emit_row_index(cf, parent);
            fprintf(cf, "\treturn (k_%s_isnull[u >> 3] >> (u & 7u)) & 1u;\n}\n\n", id);
        }
        fprintf(cf, "void tr_item_defaults_%s(uint32_t id, uint32_t *offset, uint32_t *count)\n{\n", id);
        id_emit_row_index(cf, parent);
        if (col->constant) {
            fputs("\t(void)u;\n"
                  "\tif (offset)\n\t\t*offset = 0u;\n"
                  "\tif (count)\n\t\t*count = 0u;\n"
                  "}\n\n", cf);
        } else {
            fprintf(cf, "\tif (offset)\n\t\t*offset = k_%s_off[u];\n"
                        "\tif (count)\n\t\t*count = k_%s_cnt[u];\n"
                        "}\n\n", id, id);
        }
        fprintf(cf, "const int32_t *tr_item_defaults_%s_pool(void)\n"
                    "{\n"
                    "\treturn k_%s_pool;\n"
                    "}\n\n", id, id);
        return;
    }

    if (col->kind == IK_OBJ) {
        if (col->nullable) {
            fprintf(hf, "bool tr_item_defaults_%s_is_null(uint32_t id);\n", id);
            if (col->constant) {
                fprintf(cf, "bool tr_item_defaults_%s_is_null(uint32_t id)\n"
                            "{\n"
                            "\ttr_item_defaults_require(id);\n"
                            "\treturn false;\n"
                            "}\n\n", id);
            } else {
                fprintf(cf, "bool tr_item_defaults_%s_is_null(uint32_t id)\n"
                            "{\n"
                            "\ttr_item_defaults_require(id);\n"
                            "\treturn k_%s_idx[id] == %du;\n"
                            "}\n\n", id, id, col->null_sent);
            }
        }
        for (size_t i = 0; i < col->nchildren; i++)
            id_write_col_accessors(cf, hf, col->children[i], col);
        return;
    }
}

static void id_emit_dump_col(FILE *f, const id_col_t *col, int depth, const char *first_var)
{
    char ind[32];
    int d = depth < 30 ? depth : 30;
    for (int i = 0; i < d; i++) ind[i] = '\t';
    ind[d] = 0;

    fprintf(f, "%scomma_key(&%s, \"", ind, first_var);
    fputs_c_escaped(f, col->key);
    fputs("\");\n", f);

    const char *id = col->ident;
    switch (col->kind) {
    case IK_NULL:
        fprintf(f, "%sfputs(\"null\", out);\n", ind);
        break;
    case IK_BOOL:
        fprintf(f, "%swrite_bool(out, tr_item_defaults_%s(id));\n", ind, id);
        break;
    case IK_INT:
        if (col->nullable) {
            fprintf(f, "%sif (tr_item_defaults_%s_is_null(id))\n"
                       "%s\tfputs(\"null\", out);\n"
                       "%selse\n"
                       "%s\twrite_i32(out, tr_item_defaults_%s(id));\n",
                       ind, id, ind, ind, ind, id);
        } else if (col->unsigned_ret) {
            fprintf(f, "%swrite_u32(out, tr_item_defaults_%s(id));\n", ind, id);
        } else {
            fprintf(f, "%swrite_i32(out, tr_item_defaults_%s(id));\n", ind, id);
        }
        break;
    case IK_F32:
        fprintf(f, "%swrite_f32(out, tr_item_defaults_%s_bits(id));\n", ind, id);
        break;
    case IK_STR:
        if (col->nullable) {
            fprintf(f, "%sif (tr_item_defaults_%s_is_null(id))\n"
                       "%s\tfputs(\"null\", out);\n"
                       "%selse\n"
                       "%s\twrite_str(out, tr_item_defaults_%s(id));\n",
                       ind, id, ind, ind, ind, id);
        } else {
            fprintf(f, "%swrite_str(out, tr_item_defaults_%s(id));\n", ind, id);
        }
        break;
    case IK_LIST:
        if (col->nullable) {
            fprintf(f, "%sif (tr_item_defaults_%s_is_null(id))\n"
                       "%s\tfputs(\"null\", out);\n"
                       "%selse\n", ind, id, ind, ind);
        }
        fprintf(f, "%s{\n"
                   "%s\tuint32_t off_%s = 0u;\n"
                   "%s\tuint32_t cnt_%s = 0u;\n"
                   "%s\tuint32_t li_%s;\n"
                   "%s\tconst int32_t *pool_%s = tr_item_defaults_%s_pool();\n"
                   "%s\ttr_item_defaults_%s(id, &off_%s, &cnt_%s);\n"
                   "%s\tfputc('[', out);\n"
                   "%s\tfor (li_%s = 0u; li_%s < cnt_%s; li_%s++) {\n"
                   "%s\t\tif (li_%s)\n"
                   "%s\t\t\tfputc(',', out);\n"
                   "%s\t\twrite_i32(out, pool_%s[off_%s + li_%s]);\n"
                   "%s\t}\n"
                   "%s\tfputc(']', out);\n"
                   "%s}\n",
                   ind,
                   ind, id,
                   ind, id,
                   ind, id,
                   ind, id, id,
                   ind, id, id, id,
                   ind,
                   ind, id, id, id, id,
                   ind, id,
                   ind,
                   ind, id, id, id,
                   ind,
                   ind,
                   ind);
        break;
    case IK_OBJ: {
        char inner_first[256];
        snprintf(inner_first, sizeof(inner_first), "first_%s", id);
        if (col->nullable) {
            fprintf(f, "%sif (tr_item_defaults_%s_is_null(id))\n"
                       "%s\tfputs(\"null\", out);\n"
                       "%selse\n", ind, id, ind, ind);
        }
        fprintf(f, "%s{\n"
                   "%s\tint %s = 1;\n"
                   "%s\tfputc('{', out);\n", ind, ind, inner_first, ind);
        for (size_t i = 0; i < col->nchildren; i++)
            id_emit_dump_col(f, col->children[i], depth + 1, inner_first);
        fprintf(f, "%s\tfputc('}', out);\n"
                   "%s}\n", ind, ind);
        break;
    }
    }
}

static int cmd_item_defaults(int argc, char **argv)
{
    const char *dump_path = NULL, *manifest_path = NULL;
    const char *out_c = NULL, *out_h = NULL, *out_dump_c = NULL;
    for (int i = 0; i < argc; i++) {
        if (strcmp(argv[i], "--dump") == 0 && i + 1 < argc) dump_path = argv[++i];
        else if (strcmp(argv[i], "--manifest") == 0 && i + 1 < argc) manifest_path = argv[++i];
        else if (strcmp(argv[i], "--out-c") == 0 && i + 1 < argc) out_c = argv[++i];
        else if (strcmp(argv[i], "--out-h") == 0 && i + 1 < argc) out_h = argv[++i];
        else if (strcmp(argv[i], "--out-dump-c") == 0 && i + 1 < argc) out_dump_c = argv[++i];
        else {
            fprintf(stderr, "FAIL item-defaults: unknown arg %s\n", argv[i]);
            return 2;
        }
    }
    if (!dump_path || !manifest_path || !out_c || !out_h) {
        fprintf(stderr, "usage: gen_proj_item item-defaults --dump PATH --manifest PATH --out-c PATH --out-h PATH [--out-dump-c PATH]\n");
        return 2;
    }

    jarena_t arena = {0};
    size_t nrows = 0;
    char sha[65];
    jval_t **rows = tg_load_jsonl(&arena, dump_path, &nrows, sha);
    if (nrows == 0) jdom_die("item_defaults: empty dump");

    /* Check sorted keys on row 0 and exact key match across all rows */
    size_t nkeys = rows[0]->u.obj.n;
    for (size_t k = 1; k < nkeys; k++) {
        if (strcmp(rows[0]->u.obj.kvs[k - 1].key, rows[0]->u.obj.kvs[k].key) >= 0)
            jdom_die("item_defaults: dump keys are not sorted");
    }
    for (size_t r = 1; r < nrows; r++) {
        if (rows[r]->u.obj.n != nkeys)
            jdom_die("item_defaults: dump key count mismatch");
        for (size_t k = 0; k < nkeys; k++) {
            if (strcmp(rows[r]->u.obj.kvs[k].key, rows[0]->u.obj.kvs[k].key) != 0)
                jdom_die("item_defaults: dump key mismatch");
        }
    }

    tg_check_manifest(&arena, manifest_path, "item_defaults", sha, nrows);

    id_strings_t strings;
    id_strings_init(&strings);
    id_col_t **cols = xcalloc(nkeys, sizeof(id_col_t *));
    const jval_t **col_vals = xmalloc(nrows * sizeof(jval_t *));
    for (size_t k = 0; k < nkeys; k++) {
        const char *key = rows[0]->u.obj.kvs[k].key;
        char *ident = id_c_ident(key);
        for (size_t r = 0; r < nrows; r++)
            col_vals[r] = rows[r]->u.obj.kvs[k].val;
        cols[k] = id_analyze_field(key, ident, col_vals, nrows, &strings);
        free(ident);
    }
    free(col_vals);

    /* Emit C source and collect header declarations simultaneously */
    char *cbuf = NULL, *dbuf_decls = NULL;
    size_t clen = 0, dlen_decls = 0;
    FILE *cf = open_memstream(&cbuf, &clen);
    FILE *df_decls = open_memstream(&dbuf_decls, &dlen_decls);

    fputs("/* Generated from item_defaults.jsonl. Do not hand-edit. */\n"
          "#include \"terraria/tables/item_defaults.h\"\n\n"
          "#include <stdlib.h>\n\n"
          "static void tr_item_defaults_require(uint32_t id)\n"
          "{\n"
          "\tif (id >= (uint32_t)TR_ITEM_DEFAULTS_COUNT)\n"
          "\t\tabort();\n"
          "}\n\n"
          "uint32_t tr_item_defaults_count(void)\n"
          "{\n"
          "\treturn (uint32_t)TR_ITEM_DEFAULTS_COUNT;\n"
          "}\n\n"
          "const char *tr_item_defaults_dump_sha256(void)\n"
          "{\n"
          "\treturn TR_ITEM_DEFAULTS_DUMP_SHA256;\n"
          "}\n\n", cf);

    /* String table */
    size_t sbytes_len = 0;
    for (size_t i = 0; i < strings.n; i++) sbytes_len += strings.lens[i] + 1;
    uint32_t *soffs = xmalloc((strings.n ? strings.n : 1) * sizeof(uint32_t));
    uint8_t *sbytes = xmalloc(sbytes_len ? sbytes_len : 1);
    size_t pos = 0;
    for (size_t i = 0; i < strings.n; i++) {
        soffs[i] = (uint32_t)pos;
        memcpy(sbytes + pos, strings.items[i], strings.lens[i]);
        pos += strings.lens[i];
        sbytes[pos++] = 0;
    }
    if (sbytes_len == 0) {
        sbytes[0] = 0;
        sbytes_len = 1;
        soffs[0] = 0;
    }
    fprintf(cf, "static const uint32_t tr_item_defaults_str_count = %zuu;\n", strings.n);
    id_emit_u32_array(cf, "uint32_t", "tr_item_defaults_str_off", soffs, strings.n ? strings.n : 1, 1);
    id_emit_u8_array(cf, "tr_item_defaults_str_bytes", sbytes, sbytes_len);
    free(soffs);
    free(sbytes);
    fprintf(cf, "static const char *tr_item_defaults_str_at(uint32_t idx)\n"
                "{\n"
                "\tif (idx == %uu)\n"
                "\t\treturn NULL;\n"
                "\tif (idx >= tr_item_defaults_str_count)\n"
                "\t\tabort();\n"
                "\treturn (const char *)(tr_item_defaults_str_bytes + tr_item_defaults_str_off[idx]);\n"
                "}\n\n", ID_NULL_U16);

    for (size_t k = 0; k < nkeys; k++) {
        id_write_col_data(cf, cols[k]);
        fputc('\n', cf);
    }
    for (size_t k = 0; k < nkeys; k++) {
        id_write_col_accessors(cf, df_decls, cols[k], NULL);
    }
    fclose(cf);
    fclose(df_decls);

    /* Emit header */
    char *hbuf = NULL;
    size_t hlen = 0;
    FILE *hf = open_memstream(&hbuf, &hlen);
    fputs("/* Generated from item_defaults.jsonl. Do not hand-edit. */\n"
          "#ifndef TERRARIA_TABLES_ITEM_DEFAULTS_H\n"
          "#define TERRARIA_TABLES_ITEM_DEFAULTS_H\n\n"
          "#include <stdbool.h>\n"
          "#include <stdint.h>\n\n"
          "enum {\n", hf);
    fprintf(hf, "\tTR_ITEM_DEFAULTS_COUNT = %zu\n", nrows);
    fputs("};\n\n", hf);
    fprintf(hf, "#define TR_ITEM_DEFAULTS_DUMP_SHA256 \"%s\"\n\n", sha);
    fputs("uint32_t tr_item_defaults_count(void);\n"
          "const char *tr_item_defaults_dump_sha256(void);\n"
          "/* Fail closed: id >= TR_ITEM_DEFAULTS_COUNT aborts. */\n\n", hf);
    if (dlen_decls > 0) fwrite(dbuf_decls, 1, dlen_decls, hf);
    fputs("\n#endif\n", hf);
    fclose(hf);

    tg_write_if_changed(out_c, cbuf, clen);
    tg_write_if_changed(out_h, hbuf, hlen);

    if (out_dump_c) {
        char *dump_buf = NULL;
        size_t dump_len = 0;
        FILE *df = open_memstream(&dump_buf, &dump_len);
        fputs("/* Prints item default rows as JSONL using public accessors. */\n"
              "#include \"terraria/tables/item_defaults.h\"\n\n"
              "#include <inttypes.h>\n"
              "#include <stdbool.h>\n"
              "#include <stdint.h>\n"
              "#include <stdio.h>\n"
              "#include <string.h>\n\n"
              "static void comma_key(int *first, const char *key)\n"
              "{\n"
              "\tif (!*first)\n"
              "\t\tfputc(',', stdout);\n"
              "\t*first = 0;\n"
              "\tfputc('\"', stdout);\n"
              "\tfputs(key, stdout);\n"
              "\tfputs(\"\\\":\", stdout);\n"
              "}\n\n"
              "static void write_bool(FILE *out, bool v)\n"
              "{\n"
              "\tfputs(v ? \"true\" : \"false\", out);\n"
              "}\n\n"
              "static void write_i32(FILE *out, int32_t v)\n"
              "{\n"
              "\tfprintf(out, \"%\" PRId32, v);\n"
              "}\n\n"
              "static void write_u32(FILE *out, uint32_t v)\n"
              "{\n"
              "\tfprintf(out, \"%\" PRIu32, v);\n"
              "}\n\n"
              "static void write_str(FILE *out, const char *s)\n"
              "{\n"
              "\tconst unsigned char *p;\n"
              "\tif (!s) {\n"
              "\t\tfputs(\"null\", out);\n"
              "\t\treturn;\n"
              "\t}\n"
              "\tfputc('\"', out);\n"
              "\tfor (p = (const unsigned char *)s; *p; p++) {\n"
              "\t\tunsigned char c = *p;\n"
              "\t\tswitch (c) {\n"
              "\t\tcase '\"':\n"
              "\t\t\tfputs(\"\\\\\\\"\", out);\n"
              "\t\t\tbreak;\n"
              "\t\tcase '\\\\':\n"
              "\t\t\tfputs(\"\\\\\\\\\", out);\n"
              "\t\t\tbreak;\n"
              "\t\tcase '\\n':\n"
              "\t\t\tfputs(\"\\\\n\", out);\n"
              "\t\t\tbreak;\n"
              "\t\tcase '\\r':\n"
              "\t\t\tfputs(\"\\\\r\", out);\n"
              "\t\t\tbreak;\n"
              "\t\tcase '\\t':\n"
              "\t\t\tfputs(\"\\\\t\", out);\n"
              "\t\t\tbreak;\n"
              "\t\tdefault:\n"
              "\t\t\tif (c < 0x20u)\n"
              "\t\t\t\tfprintf(out, \"\\\\u%04x\", c);\n"
              "\t\t\telse\n"
              "\t\t\t\tfputc((int)c, out);\n"
              "\t\t\tbreak;\n"
              "\t\t}\n"
              "\t}\n"
              "\tfputc('\"', out);\n"
              "}\n\n"
              "static void write_f32(FILE *out, uint32_t bits)\n"
              "{\n"
              "\tfloat f;\n"
              "\tchar buf[64];\n"
              "\tmemcpy(&f, &bits, sizeof(f));\n"
              "\tfprintf(out, \"{\\\"bits\\\":\\\"%08x\\\",\\\"value\\\":\", bits);\n"
              "\tif (f == 0.0f) {\n"
              "\t\tfputc('0', out);\n"
              "\t} else {\n"
              "\t\tsnprintf(buf, sizeof(buf), \"%.9g\", (double)f);\n"
              "\t\tfputs(buf, out);\n"
              "\t}\n"
              "\tfputc('}', out);\n"
              "}\n\n"
              "static void write_row(uint32_t id)\n"
              "{\n"
              "\tFILE *out = stdout;\n"
              "\tint first = 1;\n"
              "\tfputc('{', out);\n", df);
        for (size_t k = 0; k < nkeys; k++)
            id_emit_dump_col(df, cols[k], 1, "first");
        fputs("\tfputc('}', out);\n"
              "}\n\n"
              "int main(void)\n"
              "{\n"
              "\tuint32_t id;\n"
              "\tsetvbuf(stdout, NULL, _IOFBF, 1 << 20);\n"
              "\tfor (id = 0u; id < (uint32_t)TR_ITEM_DEFAULTS_COUNT; id++) {\n"
              "\t\twrite_row(id);\n"
              "\t\tfputc('\\n', stdout);\n"
              "\t}\n"
              "\treturn 0;\n"
              "}\n", df);
        fclose(df);
        tg_write_if_changed(out_dump_c, dump_buf, dump_len);
        free(dump_buf);
    }

    fprintf(stderr, "wrote %s %s rows=%zu sha256=%s strings=%zu fields=%zu skipped=0\n",
            out_c, out_h, nrows, sha, strings.n, nkeys);

    free(cbuf);
    free(dbuf_decls);
    free(hbuf);
    for (size_t k = 0; k < nkeys; k++) id_col_free(cols[k]);
    free(cols);
    id_strings_free(&strings);
    free(rows);
    jarena_free(&arena);
    return 0;
}

int main(int argc, char **argv)
{
    if (argc < 2) {
        fprintf(stderr, "usage: gen_proj_item <projectile-defaults|item-defaults> ...\n");
        return 2;
    }
    if (strcmp(argv[1], "projectile-defaults") == 0)
        return cmd_projectile_defaults(argc - 2, argv + 2);
    if (strcmp(argv[1], "item-defaults") == 0)
        return cmd_item_defaults(argc - 2, argv + 2);
    fprintf(stderr, "gen_proj_item: unknown command %s\n", argv[1]);
    return 2;
}
