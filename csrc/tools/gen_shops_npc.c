/* gen_shops_npc.c: Faithful C11 port of gen_shops.py and gen_npc_defaults.py.
 * Byte-identical outputs.
 *
 * Subcommands:
 *   shops        --dump PATH --manifest PATH --out-c PATH --out-h PATH --out-dump PATH
 *   npc-defaults --dump PATH --manifest PATH --out-c PATH --out-h PATH [--out-dump PATH]
 */
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif

#include "tg_util.h"
#include <inttypes.h>

/* =========================================================================
 * Common helpers
 * ========================================================================= */

static void *xmalloc(size_t n)
{
    void *p = malloc(n ? n : 1);
    if (!p) jdom_die("out of memory");
    return p;
}

static void *xcalloc(size_t nmemb, size_t sz)
{
    void *p = calloc(nmemb ? nmemb : 1, sz ? sz : 1);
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

static uint64_t fnv1a_bytes(const void *data, size_t len)
{
    const unsigned char *p = (const unsigned char *)data;
    uint64_t h = 14695981039346656037ULL;
    for (size_t i = 0; i < len; i++) {
        h ^= (uint64_t)p[i];
        h *= 1099511628211ULL;
    }
    return h;
}

static uint64_t fnv1a_str(const char *s)
{
    return fnv1a_bytes(s, strlen(s));
}

/* =========================================================================
 * 1. shops (port of gen_shops.py)
 * ========================================================================= */

typedef enum {
    PK_MISSING = 0,
    PK_NULL,
    PK_BOOL,
    PK_INT,
    PK_STR,
    PK_LIST,
    PK_FLOAT,
    PK_OBJ,
    PK_OTHER
} py_kind_t;

static int shops_is_float_token(const jval_t *v)
{
    if (!v || v->type != J_OBJ) return 0;
    if (v->u.obj.n != 2) return 0;
    return j_obj_get(v, "bits") != NULL && j_obj_get(v, "value") != NULL;
}

static py_kind_t shops_py_kind(const jval_t *v)
{
    if (!v) return PK_MISSING;
    switch (v->type) {
        case J_NULL: return PK_NULL;
        case J_BOOL: return PK_BOOL;
        case J_INT: return PK_INT;
        case J_STR: return PK_STR;
        case J_ARR: return PK_LIST;
        case J_OBJ: return shops_is_float_token(v) ? PK_FLOAT : PK_OBJ;
        default: return PK_OTHER;
    }
}

static char *shops_ident(const char *name)
{
    size_t n = strlen(name);
    char *out = xmalloc(n + 4);
    size_t w = 0;
    for (size_t i = 0; i < n; i++) {
        unsigned char c = (unsigned char)name[i];
        out[w++] = (isalnum(c) || c == '_') ? (char)c : '_';
    }
    out[w] = 0;
    if (w == 0 || isdigit((unsigned char)out[0])) {
        memmove(out + 2, out, w + 1);
        out[0] = 'f';
        out[1] = '_';
    }
    return out;
}

static const char *shops_field_origin(const char *k)
{
    if (strcmp(k, "condition_fields") == 0)
        return "union of ConditionFieldName(entry.Conditions) over ActiveEntries; "
               "TravellingMerchantShop also adds Main.travelShop";
    if (strcmp(k, "condition_names") == 0)
        return "union of ConditionLabel(entry.Conditions) over ActiveEntries";
    if (strcmp(k, "entries") == 0)
        return "AbstractNPCShop.ActiveEntries: type from entry.Item.type, "
               "condition_names from Conditions; NPCShop.Entry also dumps "
               "disabled, slot_reserved, conditions_met";
    if (strcmp(k, "full_name") == 0)
        return "AbstractNPCShop.FullName";
    if (strcmp(k, "items") == 0)
        return "Chest.SetupShop(FullName, npc) then chest.item[slot] "
               "{shopCustomPrice, shopSpecialCurrency, slot, stack, type}";
    if (strcmp(k, "npc_type") == 0)
        return "AbstractNPCShop.NpcType";
    if (strcmp(k, "shop_name") == 0)
        return "AbstractNPCShop.Name";
    return "dump key";
}

typedef enum {
    SC_BOOL = 0,
    SC_INT,
    SC_STR,
    SC_LIST_INT,
    SC_LIST_STR,
    SC_LIST_OBJ
} shops_col_kind_t;

typedef enum {
    SSC_BOOL = 0,
    SSC_OBOOL,
    SSC_INT,
    SSC_OINT,
    SSC_NINT,
    SSC_STR,
    SSC_LIST_STR
} shops_sub_kind_t;

typedef struct {
    const char **items;
    size_t n;
} str_list_t;

typedef struct {
    int64_t *items;
    size_t n;
} int_list_t;

typedef struct {
    char *key;
    shops_sub_kind_t kind;
    int optional;
    int nullable;
    uint8_t *present;
    uint8_t *is_null;
    int64_t *ivalues;
    const char **svalues;
    str_list_t *slists;
    size_t n;
} shops_subcol_t;

typedef struct {
    char *key;
    shops_col_kind_t kind;
    int64_t *ivalues;
    const char **svalues;
    str_list_t *slists;
    int_list_t *ilists;
    /* list_obj */
    shops_subcol_t *subs;
    size_t n_subs;
    uint32_t *offsets;
    uint32_t *counts;
    size_t n_items;
} shops_col_t;

typedef struct {
    const char **order;
    size_t n, cap;
    int *ht; /* stores index+1, 0 = empty */
    size_t ht_cap;
} shops_intern_t;

static void shops_intern_grow(shops_intern_t *st)
{
    size_t ncap = st->ht_cap ? st->ht_cap * 2 : 1024;
    int *nht = xcalloc(ncap, sizeof(int));
    for (size_t i = 0; i < st->n; i++) {
        uint64_t h = fnv1a_str(st->order[i]) & (ncap - 1);
        while (nht[h]) h = (h + 1) & (ncap - 1);
        nht[h] = (int)(i + 1);
    }
    free(st->ht);
    st->ht = nht;
    st->ht_cap = ncap;
}

static uint32_t shops_intern_add(shops_intern_t *st, const char *s)
{
    if (!st->ht || st->n * 2 >= st->ht_cap) shops_intern_grow(st);
    uint64_t h = fnv1a_str(s) & (st->ht_cap - 1);
    while (st->ht[h]) {
        int idx = st->ht[h] - 1;
        if (strcmp(st->order[idx], s) == 0) return (uint32_t)idx;
        h = (h + 1) & (st->ht_cap - 1);
    }
    if (st->n == st->cap) {
        st->cap = st->cap ? st->cap * 2 : 256;
        st->order = xrealloc(st->order, st->cap * sizeof(*st->order));
    }
    uint32_t idx = (uint32_t)st->n;
    st->order[st->n++] = s;
    st->ht[h] = (int)(idx + 1);
    return idx;
}

static uint32_t shops_intern_get(const shops_intern_t *st, const char *s)
{
    uint64_t h = fnv1a_str(s) & (st->ht_cap - 1);
    while (st->ht[h]) {
        int idx = st->ht[h] - 1;
        if (strcmp(st->order[idx], s) == 0) return (uint32_t)idx;
        h = (h + 1) & (st->ht_cap - 1);
    }
    jdom_die("shops_intern_get missing string");
    return 0;
}

static void shops_emit_i64_arr(FILE *f, const char *ctype, const char *name,
                               const int64_t *vals, size_t n, size_t per_line)
{
    if (n == 0) {
        fprintf(f, "static const %s %s[1] = {0};\n", ctype, name);
        return;
    }
    fprintf(f, "static const %s %s[%zu] = {\n", ctype, name, n);
    for (size_t i = 0; i < n; i += per_line) {
        fputs("    ", f);
        for (size_t j = 0; j < per_line && i + j < n; j++) {
            if (j) fputc(',', f);
            fprintf(f, "%lld", (long long)vals[i + j]);
        }
        fputs(",\n", f);
    }
    fputs("};\n", f);
}

static void shops_emit_u32_arr(FILE *f, const char *ctype, const char *name,
                               const uint32_t *vals, size_t n, size_t per_line)
{
    if (n == 0) {
        fprintf(f, "static const %s %s[1] = {0};\n", ctype, name);
        return;
    }
    fprintf(f, "static const %s %s[%zu] = {\n", ctype, name, n);
    for (size_t i = 0; i < n; i += per_line) {
        fputs("    ", f);
        for (size_t j = 0; j < per_line && i + j < n; j++) {
            if (j) fputc(',', f);
            fprintf(f, "%u", vals[i + j]);
        }
        fputs(",\n", f);
    }
    fputs("};\n", f);
}

static void shops_emit_u8_arr(FILE *f, const char *ctype, const char *name,
                              const uint8_t *vals, size_t n, size_t per_line)
{
    if (n == 0) {
        fprintf(f, "static const %s %s[1] = {0};\n", ctype, name);
        return;
    }
    fprintf(f, "static const %s %s[%zu] = {\n", ctype, name, n);
    for (size_t i = 0; i < n; i += per_line) {
        fputs("    ", f);
        for (size_t j = 0; j < per_line && i + j < n; j++) {
            if (j) fputc(',', f);
            fprintf(f, "%u", (unsigned)vals[i + j]);
        }
        fputs(",\n", f);
    }
    fputs("};\n", f);
}

static void shops_classify_sub(shops_subcol_t *sc, const jval_t **objs, size_t n_items)
{
    sc->n = n_items;
    int has_missing = 0, has_null = 0;
    unsigned type_mask = 0;
    for (size_t i = 0; i < n_items; i++) {
        const jval_t *v = j_obj_get(objs[i], sc->key);
        py_kind_t pk = shops_py_kind(v);
        if (pk == PK_MISSING) has_missing = 1;
        else if (pk == PK_NULL) has_null = 1;
        else type_mask |= (1u << pk);
    }
    if (type_mask == 0) jdom_die("shops sub field always null or missing");
    if (type_mask == (1u << PK_BOOL) && !has_null) {
        sc->kind = has_missing ? SSC_OBOOL : SSC_BOOL;
        sc->optional = has_missing;
        sc->nullable = 0;
        sc->present = xcalloc(n_items, 1);
        sc->ivalues = xcalloc(n_items, sizeof(int64_t));
        for (size_t i = 0; i < n_items; i++) {
            const jval_t *v = j_obj_get(objs[i], sc->key);
            if (v) {
                sc->present[i] = 1;
                sc->ivalues[i] = v->u.b ? 1 : 0;
            }
        }
        return;
    }
    if (type_mask == (1u << PK_INT)) {
        if (has_missing && has_null) jdom_die("shops sub field mixes missing and null");
        sc->kind = has_missing ? SSC_OINT : (has_null ? SSC_NINT : SSC_INT);
        sc->optional = has_missing;
        sc->nullable = has_null;
        sc->present = xcalloc(n_items, 1);
        sc->is_null = xcalloc(n_items, 1);
        sc->ivalues = xcalloc(n_items, sizeof(int64_t));
        for (size_t i = 0; i < n_items; i++) {
            const jval_t *v = j_obj_get(objs[i], sc->key);
            if (!v) {
                sc->present[i] = 0;
                sc->is_null[i] = 1;
                sc->ivalues[i] = 0;
            } else if (v->type == J_NULL) {
                sc->present[i] = 1;
                sc->is_null[i] = 1;
                sc->ivalues[i] = 0;
            } else {
                sc->present[i] = 1;
                sc->is_null[i] = 0;
                sc->ivalues[i] = v->u.i;
            }
        }
        return;
    }
    if (type_mask == (1u << PK_STR) && !has_null && !has_missing) {
        sc->kind = SSC_STR;
        sc->svalues = xcalloc(n_items, sizeof(const char *));
        for (size_t i = 0; i < n_items; i++)
            sc->svalues[i] = j_obj_get(objs[i], sc->key)->u.str.s;
        return;
    }
    if (type_mask == (1u << PK_LIST) && !has_null && !has_missing) {
        sc->kind = SSC_LIST_STR;
        sc->slists = xcalloc(n_items, sizeof(str_list_t));
        for (size_t i = 0; i < n_items; i++) {
            const jval_t *arr = j_obj_get(objs[i], sc->key);
            sc->slists[i].n = arr->u.arr.n;
            if (arr->u.arr.n) {
                sc->slists[i].items = xmalloc(arr->u.arr.n * sizeof(const char *));
                for (size_t j = 0; j < arr->u.arr.n; j++) {
                    if (arr->u.arr.items[j]->type != J_STR)
                        jdom_die("shops sub list element not str");
                    sc->slists[i].items[j] = arr->u.arr.items[j]->u.str.s;
                }
            }
        }
        return;
    }
    jdom_die("shops sub field has unrepresentable types");
}

static void shops_classify_col(shops_col_t *col, const char *key, jval_t **rows, size_t nrows)
{
    memset(col, 0, sizeof(*col));
    col->key = xstrdup(key);
    unsigned tmask = 0;
    for (size_t i = 0; i < nrows; i++) {
        const jval_t *v = j_obj_get(rows[i], key);
        tmask |= (1u << shops_py_kind(v));
    }
    if (tmask == (1u << PK_BOOL)) {
        col->kind = SC_BOOL;
        col->ivalues = xcalloc(nrows, sizeof(int64_t));
        for (size_t i = 0; i < nrows; i++)
            col->ivalues[i] = j_obj_get(rows[i], key)->u.b ? 1 : 0;
        return;
    }
    if (tmask == (1u << PK_INT)) {
        col->kind = SC_INT;
        col->ivalues = xcalloc(nrows, sizeof(int64_t));
        for (size_t i = 0; i < nrows; i++)
            col->ivalues[i] = j_obj_get(rows[i], key)->u.i;
        return;
    }
    if (tmask == (1u << PK_STR)) {
        col->kind = SC_STR;
        col->svalues = xcalloc(nrows, sizeof(const char *));
        for (size_t i = 0; i < nrows; i++)
            col->svalues[i] = j_obj_get(rows[i], key)->u.str.s;
        return;
    }
    if (tmask != (1u << PK_LIST)) jdom_die("shops column has unrepresentable type");

    unsigned emask = 0;
    size_t total_items = 0;
    for (size_t i = 0; i < nrows; i++) {
        const jval_t *arr = j_obj_get(rows[i], key);
        total_items += arr->u.arr.n;
        for (size_t j = 0; j < arr->u.arr.n; j++)
            emask |= (1u << shops_py_kind(arr->u.arr.items[j]));
    }
    if (emask == 0 || emask == (1u << PK_STR)) {
        col->kind = SC_LIST_STR;
        col->slists = xcalloc(nrows, sizeof(str_list_t));
        for (size_t i = 0; i < nrows; i++) {
            const jval_t *arr = j_obj_get(rows[i], key);
            col->slists[i].n = arr->u.arr.n;
            if (arr->u.arr.n) {
                col->slists[i].items = xmalloc(arr->u.arr.n * sizeof(const char *));
                for (size_t j = 0; j < arr->u.arr.n; j++)
                    col->slists[i].items[j] = arr->u.arr.items[j]->u.str.s;
            }
        }
        return;
    }
    if (emask == (1u << PK_INT)) {
        col->kind = SC_LIST_INT;
        col->ilists = xcalloc(nrows, sizeof(int_list_t));
        for (size_t i = 0; i < nrows; i++) {
            const jval_t *arr = j_obj_get(rows[i], key);
            col->ilists[i].n = arr->u.arr.n;
            if (arr->u.arr.n) {
                col->ilists[i].items = xmalloc(arr->u.arr.n * sizeof(int64_t));
                for (size_t j = 0; j < arr->u.arr.n; j++)
                    col->ilists[i].items[j] = arr->u.arr.items[j]->u.i;
            }
        }
        return;
    }
    if (emask == (1u << PK_OBJ)) {
        col->kind = SC_LIST_OBJ;
        col->offsets = xcalloc(nrows, sizeof(uint32_t));
        col->counts = xcalloc(nrows, sizeof(uint32_t));
        col->n_items = total_items;
        const jval_t **objs = xmalloc(total_items * sizeof(const jval_t *));
        /* Collect union of keys */
        const char **subkeys = NULL;
        size_t n_subkeys = 0, cap_subkeys = 0;
        size_t pos = 0;
        for (size_t i = 0; i < nrows; i++) {
            const jval_t *arr = j_obj_get(rows[i], key);
            col->offsets[i] = (uint32_t)pos;
            col->counts[i] = (uint32_t)arr->u.arr.n;
            for (size_t j = 0; j < arr->u.arr.n; j++) {
                const jval_t *item = arr->u.arr.items[j];
                objs[pos++] = item;
                for (size_t k = 0; k < item->u.obj.n; k++) {
                    const char *sk = item->u.obj.kvs[k].key;
                    int found = 0;
                    for (size_t m = 0; m < n_subkeys; m++) {
                        if (strcmp(subkeys[m], sk) == 0) { found = 1; break; }
                    }
                    if (!found) {
                        if (n_subkeys == cap_subkeys) {
                            cap_subkeys = cap_subkeys ? cap_subkeys * 2 : 16;
                            subkeys = xrealloc(subkeys, cap_subkeys * sizeof(*subkeys));
                        }
                        subkeys[n_subkeys++] = sk;
                    }
                }
            }
        }
        qsort(subkeys, n_subkeys, sizeof(*subkeys), tg_cmp_str);
        col->n_subs = n_subkeys;
        col->subs = xcalloc(n_subkeys, sizeof(shops_subcol_t));
        for (size_t m = 0; m < n_subkeys; m++) {
            col->subs[m].key = xstrdup(subkeys[m]);
            shops_classify_sub(&col->subs[m], objs, total_items);
        }
        free(subkeys);
        free(objs);
        return;
    }
    jdom_die("shops list has unrepresentable element types");
}

static void shops_flatten_str_lists(const str_list_t *lists, size_t n,
                                    const shops_intern_t *st,
                                    uint32_t **out_pool, size_t *out_plen,
                                    uint32_t **out_off, uint32_t **out_cnt)
{
    size_t total = 0;
    for (size_t i = 0; i < n; i++) total += lists[i].n;
    uint32_t *pool = total ? xmalloc(total * sizeof(uint32_t)) : NULL;
    uint32_t *offs = xmalloc(n * sizeof(uint32_t));
    uint32_t *cnts = xmalloc(n * sizeof(uint32_t));
    size_t pos = 0;
    for (size_t i = 0; i < n; i++) {
        offs[i] = (uint32_t)pos;
        cnts[i] = (uint32_t)lists[i].n;
        for (size_t j = 0; j < lists[i].n; j++)
            pool[pos++] = shops_intern_get(st, lists[i].items[j]);
    }
    *out_pool = pool;
    *out_plen = pos;
    *out_off = offs;
    *out_cnt = cnts;
}

static void shops_flatten_int_lists(const int_list_t *lists, size_t n,
                                    int64_t **out_pool, size_t *out_plen,
                                    uint32_t **out_off, uint32_t **out_cnt)
{
    size_t total = 0;
    for (size_t i = 0; i < n; i++) total += lists[i].n;
    int64_t *pool = total ? xmalloc(total * sizeof(int64_t)) : NULL;
    uint32_t *offs = xmalloc(n * sizeof(uint32_t));
    uint32_t *cnts = xmalloc(n * sizeof(uint32_t));
    size_t pos = 0;
    for (size_t i = 0; i < n; i++) {
        offs[i] = (uint32_t)pos;
        cnts[i] = (uint32_t)lists[i].n;
        for (size_t j = 0; j < lists[i].n; j++)
            pool[pos++] = lists[i].items[j];
    }
    *out_pool = pool;
    *out_plen = pos;
    *out_off = offs;
    *out_cnt = cnts;
}

static int cmd_shops(int argc, char **argv)
{
    const char *dump_path = NULL;
    const char *man_path = NULL;
    const char *out_c = NULL;
    const char *out_h = NULL;
    const char *out_dump = NULL;

    for (int i = 0; i < argc; i++) {
        if (strcmp(argv[i], "--dump") == 0 && i + 1 < argc) dump_path = argv[++i];
        else if (strcmp(argv[i], "--manifest") == 0 && i + 1 < argc) man_path = argv[++i];
        else if ((strcmp(argv[i], "--out-c") == 0 || strcmp(argv[i], "--source") == 0) && i + 1 < argc) out_c = argv[++i];
        else if ((strcmp(argv[i], "--out-h") == 0 || strcmp(argv[i], "--header") == 0) && i + 1 < argc) out_h = argv[++i];
        else if ((strcmp(argv[i], "--out-dump") == 0 || strcmp(argv[i], "--dump-c") == 0) && i + 1 < argc) out_dump = argv[++i];
        else {
            fprintf(stderr, "FAIL gen_shops: unknown argument %s\n", argv[i]);
            return 2;
        }
    }
    if (!dump_path || !man_path || !out_c || !out_h || !out_dump) {
        fprintf(stderr, "usage: gen_shops_npc shops --dump PATH --manifest PATH --out-c PATH --out-h PATH --out-dump PATH\n");
        return 2;
    }

    jarena_t arena = {0};
    size_t nrows = 0;
    char sha[65];
    jval_t **rows = tg_load_jsonl(&arena, dump_path, &nrows, sha);
    if (nrows == 0) jdom_die("shops dump is empty");
    tg_check_manifest(&arena, man_path, "shops", sha, nrows);

    /* Validate sorted identical key order */
    size_t nkeys = rows[0]->u.obj.n;
    const char **key_order = xmalloc(nkeys * sizeof(const char *));
    for (size_t k = 0; k < nkeys; k++) {
        key_order[k] = rows[0]->u.obj.kvs[k].key;
        if (k > 0 && strcmp(key_order[k - 1], key_order[k]) > 0)
            jdom_die("shops dump keys are not sorted");
    }
    for (size_t i = 1; i < nrows; i++) {
        if (rows[i]->u.obj.n != nkeys) jdom_die("shops row key count differs");
        for (size_t k = 0; k < nkeys; k++) {
            if (strcmp(rows[i]->u.obj.kvs[k].key, key_order[k]) != 0)
                jdom_die("shops row key order differs");
        }
    }

    shops_col_t *cols = xcalloc(nkeys, sizeof(shops_col_t));
    for (size_t k = 0; k < nkeys; k++)
        shops_classify_col(&cols[k], key_order[k], rows, nrows);

    /* Intern strings in exact gen_shops.py order */
    shops_intern_t st = {0};
    for (size_t k = 0; k < nkeys; k++) {
        shops_col_t *c = &cols[k];
        if (c->kind == SC_STR) {
            for (size_t i = 0; i < nrows; i++) shops_intern_add(&st, c->svalues[i]);
        } else if (c->kind == SC_LIST_STR) {
            for (size_t i = 0; i < nrows; i++)
                for (size_t j = 0; j < c->slists[i].n; j++)
                    shops_intern_add(&st, c->slists[i].items[j]);
        } else if (c->kind == SC_LIST_OBJ) {
            for (size_t s = 0; s < c->n_subs; s++) {
                shops_subcol_t *sc = &c->subs[s];
                if (sc->kind == SSC_STR) {
                    for (size_t i = 0; i < sc->n; i++) shops_intern_add(&st, sc->svalues[i]);
                } else if (sc->kind == SSC_LIST_STR) {
                    for (size_t i = 0; i < sc->n; i++)
                        for (size_t j = 0; j < sc->slists[i].n; j++)
                            shops_intern_add(&st, sc->slists[i].items[j]);
                }
            }
        }
    }

    /* Build string blob */
    size_t blob_cap = 1024, blob_len = 0;
    uint8_t *blob = xmalloc(blob_cap);
    uint32_t *str_off = NULL;
    size_t str_off_n = 0;
    if (st.n == 0) {
        blob[blob_len++] = 0;
        str_off = xcalloc(1, sizeof(uint32_t));
        str_off_n = 1;
    } else {
        str_off = xmalloc(st.n * sizeof(uint32_t));
        str_off_n = st.n;
        for (size_t i = 0; i < st.n; i++) {
            const char *s = st.order[i];
            size_t slen = strlen(s);
            str_off[i] = (uint32_t)blob_len;
            while (blob_len + slen + 1 > blob_cap) {
                blob_cap *= 2;
                blob = xrealloc(blob, blob_cap);
            }
            memcpy(blob + blob_len, s, slen);
            blob_len += slen;
            blob[blob_len++] = 0;
        }
    }

    /* ---- Emit header ---- */
    char *hbuf = NULL;
    size_t hlen = 0;
    FILE *hf = open_memstream(&hbuf, &hlen);
    fprintf(hf, "/* Generated by hellstone/tools/tables/gen_shops.py. Do not hand-edit.\n");
    fprintf(hf, " * dump sha256 %s\n", sha);
    fprintf(hf, " * rows %zu\n", nrows);
    fprintf(hf, " *\n");
    fprintf(hf, " * Field origins (LuminiteDumpWorld.DumpShops):\n");
    for (size_t k = 0; k < nkeys; k++)
        fprintf(hf, " *   %s <- %s\n", key_order[k], shops_field_origin(key_order[k]));
    fprintf(hf, " */\n");
    fprintf(hf, "#ifndef TERRARIA_TABLES_SHOPS_H\n");
    fprintf(hf, "#define TERRARIA_TABLES_SHOPS_H\n\n");
    fprintf(hf, "#include <stdint.h>\n\n");
    fprintf(hf, "enum { TR_SHOPS_COUNT = %zu };\n\n", nrows);
    fprintf(hf, "#define TR_SHOPS_DUMP_SHA256 \"%s\"\n\n", sha);
    fprintf(hf, "int tr_shops_count(void);\n");
    fprintf(hf, "const char *tr_shops_dump_sha256(void);\n");
    fprintf(hf, "int tr_shops_row_ok(int row);\n\n");

    for (size_t k = 0; k < nkeys; k++) {
        shops_col_t *c = &cols[k];
        char *fn = shops_ident(c->key);
        if (c->kind == SC_BOOL) {
            fprintf(hf, "int tr_shops_%s(int row);\n", fn);
        } else if (c->kind == SC_INT) {
            fprintf(hf, "int32_t tr_shops_%s(int row);\n", fn);
        } else if (c->kind == SC_STR) {
            fprintf(hf, "const char *tr_shops_%s(int row);\n", fn);
        } else if (c->kind == SC_LIST_INT) {
            fprintf(hf, "int tr_shops_%s_count(int row);\n", fn);
            fprintf(hf, "int32_t tr_shops_%s_at(int row, int i);\n", fn);
        } else if (c->kind == SC_LIST_STR) {
            fprintf(hf, "int tr_shops_%s_count(int row);\n", fn);
            fprintf(hf, "const char *tr_shops_%s_at(int row, int i);\n", fn);
        } else if (c->kind == SC_LIST_OBJ) {
            fprintf(hf, "int tr_shops_%s_count(int row);\n", fn);
            for (size_t s = 0; s < c->n_subs; s++) {
                shops_subcol_t *sc = &c->subs[s];
                char *sf = shops_ident(sc->key);
                if (sc->optional)
                    fprintf(hf, "int tr_shops_%s_%s_is_present(int row, int i);\n", fn, sf);
                if (sc->kind == SSC_NINT) {
                    fprintf(hf, "int tr_shops_%s_%s_is_null(int row, int i);\n", fn, sf);
                    fprintf(hf, "int32_t tr_shops_%s_%s(int row, int i);\n", fn, sf);
                } else if (sc->kind == SSC_BOOL || sc->kind == SSC_OBOOL) {
                    fprintf(hf, "int tr_shops_%s_%s(int row, int i);\n", fn, sf);
                } else if (sc->kind == SSC_INT || sc->kind == SSC_OINT) {
                    fprintf(hf, "int32_t tr_shops_%s_%s(int row, int i);\n", fn, sf);
                } else if (sc->kind == SSC_STR) {
                    fprintf(hf, "const char *tr_shops_%s_%s(int row, int i);\n", fn, sf);
                } else if (sc->kind == SSC_LIST_STR) {
                    fprintf(hf, "int tr_shops_%s_%s_count(int row, int i);\n", fn, sf);
                    fprintf(hf, "const char *tr_shops_%s_%s_at(int row, int i, int j);\n", fn, sf);
                }
                free(sf);
            }
        }
        fputc('\n', hf);
        free(fn);
    }
    fprintf(hf, "#endif\n");
    fclose(hf);

    /* ---- Emit source ---- */
    char *cbuf = NULL;
    size_t clen = 0;
    FILE *cf = open_memstream(&cbuf, &clen);
    fprintf(cf, "/* Generated by hellstone/tools/tables/gen_shops.py. Do not hand-edit. */\n");
    fprintf(cf, "#include \"terraria/tables/shops.h\"\n\n");
    fprintf(cf, "#include <stddef.h>\n");
    fprintf(cf, "#include <stdint.h>\n\n");

    shops_emit_u8_arr(cf, "uint8_t", "k_str", blob, blob_len, 16);
    fputc('\n', cf);
    shops_emit_u32_arr(cf, "uint32_t", "k_str_off", str_off, str_off_n, 16);
    fputc('\n', cf);

    char aname[256];
    for (size_t k = 0; k < nkeys; k++) {
        shops_col_t *c = &cols[k];
        char *fn = shops_ident(c->key);
        if (c->kind == SC_BOOL) {
            snprintf(aname, sizeof(aname), "k_%s", fn);
            shops_emit_i64_arr(cf, "uint8_t", aname, c->ivalues, nrows, 32);
            fputc('\n', cf);
        } else if (c->kind == SC_INT) {
            snprintf(aname, sizeof(aname), "k_%s", fn);
            shops_emit_i64_arr(cf, "int32_t", aname, c->ivalues, nrows, 16);
            fputc('\n', cf);
        } else if (c->kind == SC_STR) {
            uint32_t *ids = xmalloc(nrows * sizeof(uint32_t));
            for (size_t i = 0; i < nrows; i++) ids[i] = shops_intern_get(&st, c->svalues[i]);
            snprintf(aname, sizeof(aname), "k_%s_id", fn);
            shops_emit_u32_arr(cf, "uint32_t", aname, ids, nrows, 16);
            fputc('\n', cf);
            free(ids);
        } else if (c->kind == SC_LIST_INT) {
            int64_t *pool = NULL;
            size_t plen = 0;
            uint32_t *offs = NULL, *cnts = NULL;
            shops_flatten_int_lists(c->ilists, nrows, &pool, &plen, &offs, &cnts);
            snprintf(aname, sizeof(aname), "k_%s_pool", fn);
            shops_emit_i64_arr(cf, "int32_t", aname, pool, plen, 16);
            snprintf(aname, sizeof(aname), "k_%s_off", fn);
            shops_emit_u32_arr(cf, "uint32_t", aname, offs, nrows, 16);
            snprintf(aname, sizeof(aname), "k_%s_count", fn);
            shops_emit_u32_arr(cf, "uint32_t", aname, cnts, nrows, 16);
            fputc('\n', cf);
            free(pool); free(offs); free(cnts);
        } else if (c->kind == SC_LIST_STR) {
            uint32_t *pool = NULL, *offs = NULL, *cnts = NULL;
            size_t plen = 0;
            shops_flatten_str_lists(c->slists, nrows, &st, &pool, &plen, &offs, &cnts);
            snprintf(aname, sizeof(aname), "k_%s_pool", fn);
            shops_emit_u32_arr(cf, "uint32_t", aname, pool, plen, 16);
            snprintf(aname, sizeof(aname), "k_%s_off", fn);
            shops_emit_u32_arr(cf, "uint32_t", aname, offs, nrows, 16);
            snprintf(aname, sizeof(aname), "k_%s_count", fn);
            shops_emit_u32_arr(cf, "uint32_t", aname, cnts, nrows, 16);
            fputc('\n', cf);
            free(pool); free(offs); free(cnts);
        } else if (c->kind == SC_LIST_OBJ) {
            for (size_t s = 0; s < c->n_subs; s++) {
                shops_subcol_t *sc = &c->subs[s];
                char *sf = shops_ident(sc->key);
                if (sc->optional) {
                    snprintf(aname, sizeof(aname), "k_%s_%s_present", fn, sf);
                    shops_emit_u8_arr(cf, "uint8_t", aname, sc->present, sc->n, 32);
                }
                if (sc->kind == SSC_NINT) {
                    snprintf(aname, sizeof(aname), "k_%s_%s_null", fn, sf);
                    shops_emit_u8_arr(cf, "uint8_t", aname, sc->is_null, sc->n, 32);
                    snprintf(aname, sizeof(aname), "k_%s_%s", fn, sf);
                    shops_emit_i64_arr(cf, "int32_t", aname, sc->ivalues, sc->n, 16);
                } else if (sc->kind == SSC_BOOL || sc->kind == SSC_OBOOL) {
                    snprintf(aname, sizeof(aname), "k_%s_%s", fn, sf);
                    shops_emit_i64_arr(cf, "uint8_t", aname, sc->ivalues, sc->n, 32);
                } else if (sc->kind == SSC_INT || sc->kind == SSC_OINT) {
                    snprintf(aname, sizeof(aname), "k_%s_%s", fn, sf);
                    shops_emit_i64_arr(cf, "int32_t", aname, sc->ivalues, sc->n, 16);
                } else if (sc->kind == SSC_STR) {
                    uint32_t *ids = xmalloc(sc->n * sizeof(uint32_t));
                    for (size_t i = 0; i < sc->n; i++) ids[i] = shops_intern_get(&st, sc->svalues[i]);
                    snprintf(aname, sizeof(aname), "k_%s_%s_id", fn, sf);
                    shops_emit_u32_arr(cf, "uint32_t", aname, ids, sc->n, 16);
                    free(ids);
                } else if (sc->kind == SSC_LIST_STR) {
                    uint32_t *pool = NULL, *offs = NULL, *cnts = NULL;
                    size_t plen = 0;
                    shops_flatten_str_lists(sc->slists, sc->n, &st, &pool, &plen, &offs, &cnts);
                    snprintf(aname, sizeof(aname), "k_%s_%s_pool", fn, sf);
                    shops_emit_u32_arr(cf, "uint32_t", aname, pool, plen, 16);
                    snprintf(aname, sizeof(aname), "k_%s_%s_off", fn, sf);
                    shops_emit_u32_arr(cf, "uint32_t", aname, offs, sc->n, 16);
                    snprintf(aname, sizeof(aname), "k_%s_%s_count", fn, sf);
                    shops_emit_u32_arr(cf, "uint32_t", aname, cnts, sc->n, 16);
                    free(pool); free(offs); free(cnts);
                }
                free(sf);
            }
            snprintf(aname, sizeof(aname), "k_%s_off", fn);
            shops_emit_u32_arr(cf, "uint32_t", aname, c->offsets, nrows, 16);
            snprintf(aname, sizeof(aname), "k_%s_count", fn);
            shops_emit_u32_arr(cf, "uint32_t", aname, c->counts, nrows, 16);
            fputc('\n', cf);
        }
        free(fn);
    }

    fputs(
        "int tr_shops_count(void)\n"
        "{\n"
        "    return TR_SHOPS_COUNT;\n"
        "}\n\n"
        "const char *tr_shops_dump_sha256(void)\n"
        "{\n"
        "    return TR_SHOPS_DUMP_SHA256;\n"
        "}\n\n"
        "int tr_shops_row_ok(int row)\n"
        "{\n"
        "    return row >= 0 && row < TR_SHOPS_COUNT;\n"
        "}\n\n"
        "static int shops_slot_ok(int row, int i, const uint32_t *counts)\n"
        "{\n"
        "    if (!tr_shops_row_ok(row) || i < 0)\n"
        "        return 0;\n"
        "    return (uint32_t)i < counts[row];\n"
        "}\n\n"
        "static uint32_t shops_pool_index(int row, int i, const uint32_t *offs)\n"
        "{\n"
        "    return offs[row] + (uint32_t)i;\n"
        "}\n\n",
        cf);

    for (size_t k = 0; k < nkeys; k++) {
        shops_col_t *c = &cols[k];
        char *fn = shops_ident(c->key);
        if (c->kind == SC_BOOL) {
            fprintf(cf,
                "int tr_shops_%s(int row)\n"
                "{\n"
                "    if (!tr_shops_row_ok(row))\n"
                "        return 0;\n"
                "    return (int)k_%s[row];\n"
                "}\n\n", fn, fn);
        } else if (c->kind == SC_INT) {
            fprintf(cf,
                "int32_t tr_shops_%s(int row)\n"
                "{\n"
                "    if (!tr_shops_row_ok(row))\n"
                "        return 0;\n"
                "    return k_%s[row];\n"
                "}\n\n", fn, fn);
        } else if (c->kind == SC_STR) {
            fprintf(cf,
                "const char *tr_shops_%s(int row)\n"
                "{\n"
                "    if (!tr_shops_row_ok(row))\n"
                "        return NULL;\n"
                "    return (const char *)k_str + k_str_off[k_%s_id[row]];\n"
                "}\n\n", fn, fn);
        } else if (c->kind == SC_LIST_INT) {
            fprintf(cf,
                "int tr_shops_%s_count(int row)\n"
                "{\n"
                "    if (!tr_shops_row_ok(row))\n"
                "        return 0;\n"
                "    return (int)k_%s_count[row];\n"
                "}\n\n"
                "int32_t tr_shops_%s_at(int row, int i)\n"
                "{\n"
                "    if (!shops_slot_ok(row, i, k_%s_count))\n"
                "        return 0;\n"
                "    return k_%s_pool[k_%s_off[row] + (uint32_t)i];\n"
                "}\n\n", fn, fn, fn, fn, fn, fn);
        } else if (c->kind == SC_LIST_STR) {
            fprintf(cf,
                "int tr_shops_%s_count(int row)\n"
                "{\n"
                "    if (!tr_shops_row_ok(row))\n"
                "        return 0;\n"
                "    return (int)k_%s_count[row];\n"
                "}\n\n"
                "const char *tr_shops_%s_at(int row, int i)\n"
                "{\n"
                "    uint32_t sid;\n"
                "    if (!shops_slot_ok(row, i, k_%s_count))\n"
                "        return NULL;\n"
                "    sid = k_%s_pool[k_%s_off[row] + (uint32_t)i];\n"
                "    return (const char *)k_str + k_str_off[sid];\n"
                "}\n\n", fn, fn, fn, fn, fn, fn);
        } else if (c->kind == SC_LIST_OBJ) {
            fprintf(cf,
                "int tr_shops_%s_count(int row)\n"
                "{\n"
                "    if (!tr_shops_row_ok(row))\n"
                "        return 0;\n"
                "    return (int)k_%s_count[row];\n"
                "}\n\n", fn, fn);
            for (size_t s = 0; s < c->n_subs; s++) {
                shops_subcol_t *sc = &c->subs[s];
                char *sf = shops_ident(sc->key);
                if (sc->optional) {
                    fprintf(cf,
                        "int tr_shops_%s_%s_is_present(int row, int i)\n"
                        "{\n"
                        "    uint32_t p;\n"
                        "    if (!shops_slot_ok(row, i, k_%s_count))\n"
                        "        return 0;\n"
                        "    p = shops_pool_index(row, i, k_%s_off);\n"
                        "    return (int)k_%s_%s_present[p];\n"
                        "}\n\n", fn, sf, fn, fn, fn, sf);
                }
                if (sc->kind == SSC_NINT) {
                    fprintf(cf,
                        "int tr_shops_%s_%s_is_null(int row, int i)\n"
                        "{\n"
                        "    uint32_t p;\n"
                        "    if (!shops_slot_ok(row, i, k_%s_count))\n"
                        "        return 1;\n"
                        "    p = shops_pool_index(row, i, k_%s_off);\n"
                        "    return (int)k_%s_%s_null[p];\n"
                        "}\n\n"
                        "int32_t tr_shops_%s_%s(int row, int i)\n"
                        "{\n"
                        "    uint32_t p;\n"
                        "    if (!shops_slot_ok(row, i, k_%s_count))\n"
                        "        return 0;\n"
                        "    p = shops_pool_index(row, i, k_%s_off);\n"
                        "    if (k_%s_%s_null[p])\n"
                        "        return 0;\n"
                        "    return k_%s_%s[p];\n"
                        "}\n\n", fn, sf, fn, fn, fn, sf, fn, sf, fn, fn, fn, sf, fn, sf);
                } else if (sc->kind == SSC_BOOL || sc->kind == SSC_OBOOL) {
                    fprintf(cf,
                        "int tr_shops_%s_%s(int row, int i)\n"
                        "{\n"
                        "    uint32_t p;\n"
                        "    if (!shops_slot_ok(row, i, k_%s_count))\n"
                        "        return 0;\n"
                        "    p = shops_pool_index(row, i, k_%s_off);\n", fn, sf, fn, fn);
                    if (sc->optional)
                        fprintf(cf, "    if (!k_%s_%s_present[p])\n        return 0;\n", fn, sf);
                    fprintf(cf, "    return (int)k_%s_%s[p];\n}\n\n", fn, sf);
                } else if (sc->kind == SSC_INT || sc->kind == SSC_OINT) {
                    fprintf(cf,
                        "int32_t tr_shops_%s_%s(int row, int i)\n"
                        "{\n"
                        "    uint32_t p;\n"
                        "    if (!shops_slot_ok(row, i, k_%s_count))\n"
                        "        return 0;\n"
                        "    p = shops_pool_index(row, i, k_%s_off);\n", fn, sf, fn, fn);
                    if (sc->optional)
                        fprintf(cf, "    if (!k_%s_%s_present[p])\n        return 0;\n", fn, sf);
                    fprintf(cf, "    return k_%s_%s[p];\n}\n\n", fn, sf);
                } else if (sc->kind == SSC_STR) {
                    fprintf(cf,
                        "const char *tr_shops_%s_%s(int row, int i)\n"
                        "{\n"
                        "    uint32_t p;\n"
                        "    if (!shops_slot_ok(row, i, k_%s_count))\n"
                        "        return NULL;\n"
                        "    p = shops_pool_index(row, i, k_%s_off);\n"
                        "    return (const char *)k_str + k_str_off[k_%s_%s_id[p]];\n"
                        "}\n\n", fn, sf, fn, fn, fn, sf);
                } else if (sc->kind == SSC_LIST_STR) {
                    fprintf(cf,
                        "int tr_shops_%s_%s_count(int row, int i)\n"
                        "{\n"
                        "    uint32_t p;\n"
                        "    if (!shops_slot_ok(row, i, k_%s_count))\n"
                        "        return 0;\n"
                        "    p = shops_pool_index(row, i, k_%s_off);\n"
                        "    return (int)k_%s_%s_count[p];\n"
                        "}\n\n"
                        "const char *tr_shops_%s_%s_at(int row, int i, int j)\n"
                        "{\n"
                        "    uint32_t p;\n"
                        "    uint32_t sid;\n"
                        "    if (!shops_slot_ok(row, i, k_%s_count))\n"
                        "        return NULL;\n"
                        "    if (j < 0)\n"
                        "        return NULL;\n"
                        "    p = shops_pool_index(row, i, k_%s_off);\n"
                        "    if ((uint32_t)j >= k_%s_%s_count[p])\n"
                        "        return NULL;\n"
                        "    sid = k_%s_%s_pool[k_%s_%s_off[p] + (uint32_t)j];\n"
                        "    return (const char *)k_str + k_str_off[sid];\n"
                        "}\n\n", fn, sf, fn, fn, fn, sf, fn, sf, fn, fn, fn, sf, fn, sf, fn, sf);
                }
                free(sf);
            }
        }
        free(fn);
    }
    fprintf(cf, "_Static_assert(TR_SHOPS_COUNT == %zu, \"TR_SHOPS_COUNT\");\n", nrows);
    fclose(cf);

    /* ---- Emit dump C ---- */
    char *dbuf = NULL;
    size_t dlen = 0;
    FILE *df = open_memstream(&dbuf, &dlen);
    fputs(
        "/* Generated by hellstone/tools/tables/gen_shops.py. Do not hand-edit. */\n"
        "#include \"terraria/tables/shops.h\"\n\n"
        "#include <inttypes.h>\n"
        "#include <stdio.h>\n\n"
        "static void json_string(const char *s)\n"
        "{\n"
        "    const unsigned char *p;\n\n"
        "    putchar('\"');\n"
        "    if (s == NULL) {\n"
        "        putchar('\"');\n"
        "        return;\n"
        "    }\n"
        "    for (p = (const unsigned char *)s; *p != 0; p++) {\n"
        "        unsigned char c = *p;\n"
        "        if (c == '\"' || c == '\\\\') {\n"
        "            putchar('\\\\');\n"
        "            putchar((char)c);\n"
        "        } else if (c == '\\n') {\n"
        "            fputs(\"\\\\n\", stdout);\n"
        "        } else if (c == '\\r') {\n"
        "            fputs(\"\\\\r\", stdout);\n"
        "        } else if (c == '\\t') {\n"
        "            fputs(\"\\\\t\", stdout);\n"
        "        } else if (c < 0x20) {\n"
        "            printf(\"\\\\u%04x\", (unsigned)c);\n"
        "        } else {\n"
        "            putchar((char)c);\n"
        "        }\n"
        "    }\n"
        "    putchar('\"');\n"
        "}\n\n"
        "static void json_bool(int v)\n"
        "{\n"
        "    fputs(v ? \"true\" : \"false\", stdout);\n"
        "}\n\n"
        "static void json_i32(int32_t v)\n"
        "{\n"
        "    printf(\"%\" PRId32, v);\n"
        "}\n\n"
        "static void json_str_list(int n, const char *(*at)(int row, int i), int row)\n"
        "{\n"
        "    int i;\n\n"
        "    putchar('[');\n"
        "    for (i = 0; i < n; i++) {\n"
        "        if (i > 0)\n"
        "            putchar(',');\n"
        "        json_string(at(row, i));\n"
        "    }\n"
        "    putchar(']');\n"
        "}\n\n",
        df);

    for (size_t k = 0; k < nkeys; k++) {
        if (strcmp(cols[k].key, "entries") == 0 && cols[k].kind == SC_LIST_OBJ) {
            shops_col_t *ec = &cols[k];
            fputs(
                "static void print_entry(int row, int i)\n"
                "{\n"
                "    int first = 1;\n"
                "    int j;\n"
                "    int n;\n\n"
                "    putchar('{');\n",
                df);
            for (size_t s = 0; s < ec->n_subs; s++) {
                shops_subcol_t *sc = &ec->subs[s];
                char *sf = shops_ident(sc->key);
                const char *ind = sc->optional ? "        " : "    ";
                if (sc->optional)
                    fprintf(df, "    if (tr_shops_entries_%s_is_present(row, i)) {\n", sf);
                fprintf(df, "%sif (!first)\n%s    putchar(',');\n%sfirst = 0;\n%sfputs(\"\\\"%s\\\":\", stdout);\n",
                        ind, ind, ind, ind, sc->key);
                if (sc->kind == SSC_LIST_STR) {
                    fprintf(df,
                        "%sputchar('[');\n"
                        "%sn = tr_shops_entries_%s_count(row, i);\n"
                        "%sfor (j = 0; j < n; j++) {\n"
                        "%s    if (j > 0)\n"
                        "%s        putchar(',');\n"
                        "%s    json_string(tr_shops_entries_%s_at(row, i, j));\n"
                        "%s}\n"
                        "%sputchar(']');\n",
                        ind, ind, sf, ind, ind, ind, ind, sf, ind, ind);
                } else if (sc->kind == SSC_BOOL || sc->kind == SSC_OBOOL) {
                    fprintf(df, "%sjson_bool(tr_shops_entries_%s(row, i));\n", ind, sf);
                } else if (sc->kind == SSC_NINT) {
                    fprintf(df,
                        "%sif (tr_shops_entries_%s_is_null(row, i))\n"
                        "%s    fputs(\"null\", stdout);\n"
                        "%selse\n"
                        "%s    json_i32(tr_shops_entries_%s(row, i));\n",
                        ind, sf, ind, ind, ind, sf);
                } else if (sc->kind == SSC_INT || sc->kind == SSC_OINT) {
                    fprintf(df, "%sjson_i32(tr_shops_entries_%s(row, i));\n", ind, sf);
                } else if (sc->kind == SSC_STR) {
                    fprintf(df, "%sjson_string(tr_shops_entries_%s(row, i));\n", ind, sf);
                }
                if (sc->optional) fputs("    }\n", df);
                free(sf);
            }
            fputs("    putchar('}');\n}\n\n", df);
        }
    }

    for (size_t k = 0; k < nkeys; k++) {
        if (strcmp(cols[k].key, "items") == 0 && cols[k].kind == SC_LIST_OBJ) {
            shops_col_t *ic = &cols[k];
            fputs(
                "static void print_item(int row, int i)\n"
                "{\n"
                "    int first = 1;\n\n"
                "    putchar('{');\n",
                df);
            for (size_t s = 0; s < ic->n_subs; s++) {
                shops_subcol_t *sc = &ic->subs[s];
                char *sf = shops_ident(sc->key);
                const char *ind = sc->optional ? "        " : "    ";
                if (sc->optional)
                    fprintf(df, "    if (tr_shops_items_%s_is_present(row, i)) {\n", sf);
                fprintf(df, "%sif (!first)\n%s    putchar(',');\n%sfirst = 0;\n%sfputs(\"\\\"%s\\\":\", stdout);\n",
                        ind, ind, ind, ind, sc->key);
                if (sc->kind == SSC_NINT) {
                    fprintf(df,
                        "%sif (tr_shops_items_%s_is_null(row, i))\n"
                        "%s    fputs(\"null\", stdout);\n"
                        "%selse\n"
                        "%s    json_i32(tr_shops_items_%s(row, i));\n",
                        ind, sf, ind, ind, ind, sf);
                } else if (sc->kind == SSC_INT || sc->kind == SSC_OINT) {
                    fprintf(df, "%sjson_i32(tr_shops_items_%s(row, i));\n", ind, sf);
                } else if (sc->kind == SSC_BOOL || sc->kind == SSC_OBOOL) {
                    fprintf(df, "%sjson_bool(tr_shops_items_%s(row, i));\n", ind, sf);
                } else if (sc->kind == SSC_STR) {
                    fprintf(df, "%sjson_string(tr_shops_items_%s(row, i));\n", ind, sf);
                }
                if (sc->optional) fputs("    }\n", df);
                free(sf);
            }
            fputs("    putchar('}');\n}\n\n", df);
        }
    }

    fputs(
        "static void print_row(int row)\n"
        "{\n"
        "    int i;\n"
        "    int n;\n"
        "    int first = 1;\n\n"
        "    putchar('{');\n",
        df);
    for (size_t k = 0; k < nkeys; k++) {
        shops_col_t *c = &cols[k];
        char *fn = shops_ident(c->key);
        fprintf(df,
            "    if (!first)\n"
            "        putchar(',');\n"
            "    first = 0;\n"
            "    fputs(\"\\\"%s\\\":\", stdout);\n", c->key);
        if (c->kind == SC_BOOL) {
            fprintf(df, "    json_bool(tr_shops_%s(row));\n", fn);
        } else if (c->kind == SC_INT) {
            fprintf(df, "    json_i32(tr_shops_%s(row));\n", fn);
        } else if (c->kind == SC_STR) {
            fprintf(df, "    json_string(tr_shops_%s(row));\n", fn);
        } else if (c->kind == SC_LIST_STR) {
            fprintf(df, "    n = tr_shops_%s_count(row);\n    json_str_list(n, tr_shops_%s_at, row);\n", fn, fn);
        } else if (c->kind == SC_LIST_INT) {
            fprintf(df,
                "    n = tr_shops_%s_count(row);\n"
                "    putchar('[');\n"
                "    for (i = 0; i < n; i++) {\n"
                "        if (i > 0)\n"
                "            putchar(',');\n"
                "        json_i32(tr_shops_%s_at(row, i));\n"
                "    }\n"
                "    putchar(']');\n", fn, fn);
        } else if (c->kind == SC_LIST_OBJ) {
            const char *printer = strcmp(c->key, "entries") == 0 ? "print_entry" : "print_item";
            fprintf(df,
                "    n = tr_shops_%s_count(row);\n"
                "    putchar('[');\n"
                "    for (i = 0; i < n; i++) {\n"
                "        if (i > 0)\n"
                "            putchar(',');\n"
                "        %s(row, i);\n"
                "    }\n"
                "    putchar(']');\n", fn, printer);
        }
        free(fn);
    }
    fputs(
        "    putchar('}');\n"
        "}\n\n"
        "int main(void)\n"
        "{\n"
        "    int n;\n"
        "    int i;\n\n"
        "    n = tr_shops_count();\n"
        "    if (n != TR_SHOPS_COUNT || n < 0) {\n"
        "        fprintf(stderr, \"FAIL tables_shops_dump count=%d\\n\", n);\n"
        "        return 1;\n"
        "    }\n"
        "    for (i = 0; i < n; i++) {\n"
        "        if (!tr_shops_row_ok(i)) {\n"
        "            fprintf(stderr, \"FAIL tables_shops_dump row_ok %d\\n\", i);\n"
        "            return 1;\n"
        "        }\n"
        "        print_row(i);\n"
        "        putchar('\\n');\n"
        "    }\n"
        "    if (fflush(stdout) != 0)\n"
        "        return 1;\n"
        "    return 0;\n"
        "}\n",
        df);
    fclose(df);

    tg_write_if_changed(out_h, hbuf, hlen);
    tg_write_if_changed(out_c, cbuf, clen);
    tg_write_if_changed(out_dump, dbuf, dlen);
    printf("PASS gen_shops rows=%zu sha256=%s header=%s source=%s dump_c=%s\n",
           nrows, sha, out_h, out_c, out_dump);

    free(hbuf); free(cbuf); free(dbuf);
    free(blob); free(str_off);
    free(st.order); free(st.ht);
    for (size_t k = 0; k < nkeys; k++) {
        free(cols[k].key);
        free(cols[k].ivalues);
        free(cols[k].svalues);
        if (cols[k].slists) {
            for (size_t i = 0; i < nrows; i++) free(cols[k].slists[i].items);
            free(cols[k].slists);
        }
        if (cols[k].ilists) {
            for (size_t i = 0; i < nrows; i++) free(cols[k].ilists[i].items);
            free(cols[k].ilists);
        }
        if (cols[k].subs) {
            for (size_t s = 0; s < cols[k].n_subs; s++) {
                free(cols[k].subs[s].key);
                free(cols[k].subs[s].present);
                free(cols[k].subs[s].is_null);
                free(cols[k].subs[s].ivalues);
                free(cols[k].subs[s].svalues);
                if (cols[k].subs[s].slists) {
                    for (size_t i = 0; i < cols[k].subs[s].n; i++)
                        free(cols[k].subs[s].slists[i].items);
                    free(cols[k].subs[s].slists);
                }
            }
            free(cols[k].subs);
        }
        free(cols[k].offsets);
        free(cols[k].counts);
    }
    free(cols);
    free(key_order);
    free(rows);
    jarena_free(&arena);
    return 0;
}

/* =========================================================================
 * 2. npc-defaults (port of gen_npc_defaults.py)
 * ========================================================================= */

#define NPC_ID_MIN (-65)
#define NPC_ID_MAX 687
#define NPC_ROW_COUNT (NPC_ID_MAX - NPC_ID_MIN + 1)
#define NPC_INDEX_BIAS (-NPC_ID_MIN)

static const char *const k_sound_keys[15] = {
    "identifier", "is_looped", "limits_are_per_variant", "max_instances",
    "pause_behavior", "pitch", "pitch_variance", "play_only_if_focused",
    "reroll_attempts", "sound_limit_behavior", "sound_path", "type",
    "variants", "variants_weights", "volume"
};
static const char *const k_color_keys[5] = {"a", "b", "g", "packed", "r"};
static const char *const k_rect_keys[4] = {"height", "width", "x", "y"};
static const char *const k_vec2_keys[2] = {"x", "y"};

static int obj_keys_match_exact(const jval_t *v, const char *const *keys, size_t n)
{
    if (!v || v->type != J_OBJ || v->u.obj.n != n) return 0;
    for (size_t i = 0; i < n; i++) {
        if (strcmp(v->u.obj.kvs[i].key, keys[i]) != 0) return 0;
    }
    return 1;
}

static int npc_is_f32(const jval_t *v)
{
    if (!v || v->type != J_OBJ || v->u.obj.n != 2) return 0;
    const jval_t *b = j_obj_get(v, "bits");
    const jval_t *val = j_obj_get(v, "value");
    return b && val && b->type == J_STR && b->u.str.len == 8;
}

static int npc_is_f64(const jval_t *v)
{
    if (!v || v->type != J_OBJ || v->u.obj.n != 2) return 0;
    const jval_t *b = j_obj_get(v, "bits");
    const jval_t *val = j_obj_get(v, "value");
    return b && val && b->type == J_STR && b->u.str.len == 16;
}

static char *npc_c_ident(const char *key)
{
    size_t len = strlen(key);
    const char *start = key;
    size_t use_len = len;
    const char *suffix = ">k__BackingField";
    size_t slen = strlen(suffix);
    if (len > slen + 1 && key[0] == '<' && memcmp(key + len - slen, suffix, slen) == 0) {
        start = key + 1;
        use_len = len - slen - 1;
    }
    char *out = xmalloc(use_len + 4);
    size_t w = 0;
    for (size_t i = 0; i < use_len; i++) {
        unsigned char c = (unsigned char)start[i];
        out[w++] = (isalnum(c) || c == '_') ? (char)c : '_';
    }
    out[w] = 0;
    if (w == 0 || isdigit((unsigned char)out[0])) {
        memmove(out + 2, out, w + 1);
        out[0] = 'f';
        out[1] = '_';
    }
    return out;
}

/* Line-wrapping number array emitter matching gen_npc_defaults.py emit_numbers() */
typedef enum {
    FMT_DEC = 0,
    FMT_UINT,
    FMT_HEX32,
    FMT_HEX64,
    FMT_C_INT /* %du if ctype starts with "uint", else %lld */
} npc_fmt_t;

static void npc_emit_wrap_start(FILE *f, const char *ctype, const char *name, size_t n)
{
    fprintf(f, "static const %s %s[%zu] = {\n", ctype, name, n);
}

static void npc_emit_numbers_i64(FILE *f, const char *ctype, const char *name,
                                 const int64_t *items, size_t n, npc_fmt_t fmt)
{
    npc_emit_wrap_start(f, ctype, name, n);
    int is_u = (strncmp(ctype, "uint", 4) == 0);
    char row[256];
    strcpy(row, "    ");
    size_t rlen = 4;
    for (size_t i = 0; i < n; i++) {
        char tok[64];
        int tlen = 0;
        if (fmt == FMT_DEC || (fmt == FMT_C_INT && !is_u))
            tlen = snprintf(tok, sizeof(tok), "%lld%s", (long long)items[i], (i + 1 != n) ? "," : "");
        else if (fmt == FMT_UINT || (fmt == FMT_C_INT && is_u))
            tlen = snprintf(tok, sizeof(tok), "%lldu%s", (long long)items[i], (i + 1 != n) ? "," : "");
        else if (fmt == FMT_HEX32)
            tlen = snprintf(tok, sizeof(tok), "0x%08xu%s", (uint32_t)items[i], (i + 1 != n) ? "," : "");
        else
            tlen = snprintf(tok, sizeof(tok), "0x%016llxull%s", (unsigned long long)items[i], (i + 1 != n) ? "," : "");
        if (rlen + (size_t)tlen + 1 > 100) {
            fprintf(f, "%s\n", row);
            snprintf(row, sizeof(row), "    %s", tok);
            rlen = 4 + (size_t)tlen;
        } else {
            if (rlen != 4) row[rlen++] = ' ';
            memcpy(row + rlen, tok, (size_t)tlen + 1);
            rlen += (size_t)tlen;
        }
    }
    if (rlen > 4) fprintf(f, "%s\n", row);
    fputs("};\n\n", f);
}

static void npc_emit_numbers_u32(FILE *f, const char *ctype, const char *name,
                                 const uint32_t *items, size_t n, npc_fmt_t fmt)
{
    npc_emit_wrap_start(f, ctype, name, n);
    int is_u = (strncmp(ctype, "uint", 4) == 0);
    char row[256];
    strcpy(row, "    ");
    size_t rlen = 4;
    for (size_t i = 0; i < n; i++) {
        char tok[64];
        int tlen = 0;
        if (fmt == FMT_HEX32)
            tlen = snprintf(tok, sizeof(tok), "0x%08xu%s", items[i], (i + 1 != n) ? "," : "");
        else if (fmt == FMT_UINT || (fmt == FMT_C_INT && is_u))
            tlen = snprintf(tok, sizeof(tok), "%uu%s", items[i], (i + 1 != n) ? "," : "");
        else
            tlen = snprintf(tok, sizeof(tok), "%u%s", items[i], (i + 1 != n) ? "," : "");
        if (rlen + (size_t)tlen + 1 > 100) {
            fprintf(f, "%s\n", row);
            snprintf(row, sizeof(row), "    %s", tok);
            rlen = 4 + (size_t)tlen;
        } else {
            if (rlen != 4) row[rlen++] = ' ';
            memcpy(row + rlen, tok, (size_t)tlen + 1);
            rlen += (size_t)tlen;
        }
    }
    if (rlen > 4) fprintf(f, "%s\n", row);
    fputs("};\n\n", f);
}

static void npc_emit_numbers_u64(FILE *f, const char *ctype, const char *name,
                                 const uint64_t *items, size_t n, npc_fmt_t fmt)
{
    npc_emit_wrap_start(f, ctype, name, n);
    char row[256];
    strcpy(row, "    ");
    size_t rlen = 4;
    for (size_t i = 0; i < n; i++) {
        char tok[64];
        int tlen = 0;
        if (fmt == FMT_HEX64)
            tlen = snprintf(tok, sizeof(tok), "0x%016llxull%s", (unsigned long long)items[i], (i + 1 != n) ? "," : "");
        else
            tlen = snprintf(tok, sizeof(tok), "%llu%s", (unsigned long long)items[i], (i + 1 != n) ? "," : "");
        if (rlen + (size_t)tlen + 1 > 100) {
            fprintf(f, "%s\n", row);
            snprintf(row, sizeof(row), "    %s", tok);
            rlen = 4 + (size_t)tlen;
        } else {
            if (rlen != 4) row[rlen++] = ' ';
            memcpy(row + rlen, tok, (size_t)tlen + 1);
            rlen += (size_t)tlen;
        }
    }
    if (rlen > 4) fprintf(f, "%s\n", row);
    fputs("};\n\n", f);
}

static const char *npc_int_store_type(const int64_t *vals, size_t n)
{
    if (n == 0) return "int32_t";
    int64_t mn = vals[0], mx = vals[0];
    for (size_t i = 1; i < n; i++) {
        if (vals[i] < mn) mn = vals[i];
        if (vals[i] > mx) mx = vals[i];
    }
    if (0 <= mn && mx <= 255) return "uint8_t";
    if (-128 <= mn && mx <= 127) return "int8_t";
    if (0 <= mn && mx <= 65535) return "uint16_t";
    if (-32768 <= mn && mx <= 32767) return "int16_t";
    if (0 <= mn && mx <= 4294967295LL) return "uint32_t";
    if (-2147483648LL <= mn && mx <= 2147483647LL) return "int32_t";
    return "int64_t";
}

static const char *npc_index_ctype(size_t nuniq)
{
    if (nuniq <= 256) return "uint8_t";
    if (nuniq <= 65536) return "uint16_t";
    jdom_die("npc_defaults: too many unique values");
    return "uint32_t";
}

/* StringTab matching gen_npc_defaults.py */
typedef struct {
    unsigned char *buf;
    size_t len, cap;
    /* hash table of string offsets in buf; 0 = empty, stored as (slot_idx + 1) */
    uint32_t *offs;
    size_t n_strs, str_cap;
    int *ht;
    size_t ht_cap;
} npc_strtab_t;

static void npc_strtab_grow_ht(npc_strtab_t *st)
{
    size_t ncap = st->ht_cap ? st->ht_cap * 2 : 1024;
    int *nht = xcalloc(ncap, sizeof(int));
    for (size_t i = 0; i < st->n_strs; i++) {
        const char *s = (const char *)(st->buf + st->offs[i]);
        uint64_t h = fnv1a_str(s) & (ncap - 1);
        while (nht[h]) h = (h + 1) & (ncap - 1);
        nht[h] = (int)(i + 1);
    }
    free(st->ht);
    st->ht = nht;
    st->ht_cap = ncap;
}

static void npc_strtab_init(npc_strtab_t *st)
{
    memset(st, 0, sizeof(*st));
    st->cap = 4096;
    st->buf = xmalloc(st->cap);
    st->buf[0] = 0;
    st->len = 1;
    st->str_cap = 256;
    st->offs = xmalloc(st->str_cap * sizeof(uint32_t));
    st->offs[0] = 0;
    st->n_strs = 1;
    npc_strtab_grow_ht(st);
}

static uint32_t npc_strtab_add(npc_strtab_t *st, const char *s)
{
    if (st->n_strs * 2 >= st->ht_cap) npc_strtab_grow_ht(st);
    uint64_t h = fnv1a_str(s) & (st->ht_cap - 1);
    while (st->ht[h]) {
        uint32_t off = st->offs[st->ht[h] - 1];
        if (strcmp((const char *)(st->buf + off), s) == 0) return off;
        h = (h + 1) & (st->ht_cap - 1);
    }
    size_t slen = strlen(s);
    uint32_t off = (uint32_t)st->len;
    while (st->len + slen + 1 > st->cap) {
        st->cap *= 2;
        st->buf = xrealloc(st->buf, st->cap);
    }
    memcpy(st->buf + st->len, s, slen + 1);
    st->len += slen + 1;
    if (st->n_strs == st->str_cap) {
        st->str_cap *= 2;
        st->offs = xrealloc(st->offs, st->str_cap * sizeof(uint32_t));
    }
    size_t idx = st->n_strs++;
    st->offs[idx] = off;
    st->ht[h] = (int)(idx + 1);
    return off;
}

static void npc_strtab_emit(const npc_strtab_t *st, FILE *f, const char *name)
{
    fprintf(f, "static const char %s[%zu] = {\n", name, st->len);
    char row[256];
    strcpy(row, "    ");
    size_t rlen = 4;
    for (size_t i = 0; i < st->len; i++) {
        char tok[16];
        int tlen = snprintf(tok, sizeof(tok), "%u%s", (unsigned)st->buf[i], (i + 1 != st->len) ? "," : "");
        if (rlen + (size_t)tlen + 1 > 100) {
            fprintf(f, "%s\n", row);
            snprintf(row, sizeof(row), "    %s", tok);
            rlen = 4 + (size_t)tlen;
        } else {
            if (rlen != 4) row[rlen++] = ' ';
            memcpy(row + rlen, tok, (size_t)tlen + 1);
            rlen += (size_t)tlen;
        }
    }
    if (rlen > 4) fprintf(f, "%s\n", row);
    fputs("};\n\n", f);
}

/* Float token map (bits -> raw JSON token) */
typedef struct {
    uint64_t *keys;
    char **vals;
    size_t n, cap;
    int *ht;
    size_t ht_cap;
} ftok_map_t;

static void ftok_grow(ftok_map_t *m)
{
    size_t ncap = m->ht_cap ? m->ht_cap * 2 : 1024;
    int *nht = xcalloc(ncap, sizeof(int));
    for (size_t i = 0; i < m->n; i++) {
        uint64_t h = (m->keys[i] * 11400714819323198485ULL) & (ncap - 1);
        while (nht[h]) h = (h + 1) & (ncap - 1);
        nht[h] = (int)(i + 1);
    }
    free(m->ht);
    m->ht = nht;
    m->ht_cap = ncap;
}

static void ftok_put(ftok_map_t *m, uint64_t bits, const char *tok, size_t tlen)
{
    if (!m->ht || m->n * 2 >= m->ht_cap) ftok_grow(m);
    uint64_t h = (bits * 11400714819323198485ULL) & (m->ht_cap - 1);
    while (m->ht[h]) {
        int idx = m->ht[h] - 1;
        if (m->keys[idx] == bits) {
            if (strlen(m->vals[idx]) != tlen || memcmp(m->vals[idx], tok, tlen) != 0)
                jdom_die("conflicting dump value for float bits");
            return;
        }
        h = (h + 1) & (m->ht_cap - 1);
    }
    if (m->n == m->cap) {
        m->cap = m->cap ? m->cap * 2 : 256;
        m->keys = xrealloc(m->keys, m->cap * sizeof(uint64_t));
        m->vals = xrealloc(m->vals, m->cap * sizeof(char *));
    }
    size_t idx = m->n++;
    m->keys[idx] = bits;
    m->vals[idx] = xmalloc(tlen + 1);
    memcpy(m->vals[idx], tok, tlen);
    m->vals[idx][tlen] = 0;
    m->ht[h] = (int)(idx + 1);
}

static const char *ftok_get(const ftok_map_t *m, uint64_t bits)
{
    if (!m->ht) jdom_die("missing float token");
    uint64_t h = (bits * 11400714819323198485ULL) & (m->ht_cap - 1);
    while (m->ht[h]) {
        int idx = m->ht[h] - 1;
        if (m->keys[idx] == bits) return m->vals[idx];
        h = (h + 1) & (m->ht_cap - 1);
    }
    jdom_die("missing float token for bits");
    return NULL;
}

static void ftok_free(ftok_map_t *m)
{
    for (size_t i = 0; i < m->n; i++) free(m->vals[i]);
    free(m->keys);
    free(m->vals);
    free(m->ht);
}

/* Scan raw JSONL for {"bits":"([0-9a-f]+)","value":([^}]+)} */
static void scan_float_tokens(const char *raw, size_t len, ftok_map_t *f32_map, ftok_map_t *f64_map)
{
    const char *needle = "{\"bits\":\"";
    const size_t nlen = 9;
    const char *mid = "\",\"value\":";
    const size_t mlen = 10;
    const char *p = raw;
    const char *end = raw + len;
    while (p < end) {
        const char *hit = strstr(p, needle);
        if (!hit) break;
        const char *bstart = hit + nlen;
        const char *q = bstart;
        while (q < end && ((*q >= '0' && *q <= '9') || (*q >= 'a' && *q <= 'f'))) q++;
        size_t blen = (size_t)(q - bstart);
        if (blen > 0 && q + mlen <= end && memcmp(q, mid, mlen) == 0) {
            const char *vstart = q + mlen;
            const char *vend = vstart;
            while (vend < end && *vend != '}') vend++;
            if (vend < end && vend > vstart) {
                char bbuf[32];
                if (blen < sizeof(bbuf)) {
                    memcpy(bbuf, bstart, blen);
                    bbuf[blen] = 0;
                    uint64_t bits = strtoull(bbuf, NULL, 16);
                    if (blen == 8) ftok_put(f32_map, bits, vstart, (size_t)(vend - vstart));
                    else ftok_put(f64_map, bits, vstart, (size_t)(vend - vstart));
                }
                p = vend + 1;
                continue;
            }
        }
        p = hit + 1;
    }
}

/* u64 set for f32_bits_used / f64_bits_used */
typedef struct {
    uint64_t *items;
    size_t n, cap;
    int *ht;
    size_t ht_cap;
} u64_set_t;

static void u64_set_grow(u64_set_t *s)
{
    size_t ncap = s->ht_cap ? s->ht_cap * 2 : 1024;
    int *nht = xcalloc(ncap, sizeof(int));
    for (size_t i = 0; i < s->n; i++) {
        uint64_t h = (s->items[i] * 11400714819323198485ULL) & (ncap - 1);
        while (nht[h]) h = (h + 1) & (ncap - 1);
        nht[h] = (int)(i + 1);
    }
    free(s->ht);
    s->ht = nht;
    s->ht_cap = ncap;
}

static void u64_set_add(u64_set_t *s, uint64_t v)
{
    if (!s->ht || s->n * 2 >= s->ht_cap) u64_set_grow(s);
    uint64_t h = (v * 11400714819323198485ULL) & (s->ht_cap - 1);
    while (s->ht[h]) {
        if (s->items[s->ht[h] - 1] == v) return;
        h = (h + 1) & (s->ht_cap - 1);
    }
    if (s->n == s->cap) {
        s->cap = s->cap ? s->cap * 2 : 256;
        s->items = xrealloc(s->items, s->cap * sizeof(uint64_t));
    }
    s->items[s->n++] = v;
    s->ht[h] = (int)s->n;
}

static int cmp_u64(const void *a, const void *b)
{
    uint64_t va = *(const uint64_t *)a, vb = *(const uint64_t *)b;
    return va < vb ? -1 : (va > vb ? 1 : 0);
}

typedef enum {
    NK_NONE = 0,
    NK_NULL,
    NK_BOOL,
    NK_INT,
    NK_STR,
    NK_F32,
    NK_F64,
    NK_LIST,
    NK_SOUND,
    NK_SOUND_OPT,
    NK_COLOR,
    NK_RECT,
    NK_VEC2,
    NK_MULTF32,
    NK_GLOBALS,
    NK_GLOBALS_OPT,
    NK_ENTITY_SOURCE
} npc_kind_t;

static npc_kind_t npc_classify_top(const jval_t *v)
{
    if (!v || v->type == J_NULL) return NK_NULL;
    if (v->type == J_BOOL) return NK_BOOL;
    if (v->type == J_INT) return NK_INT;
    if (v->type == J_STR) return NK_STR;
    if (npc_is_f32(v)) return NK_F32;
    if (npc_is_f64(v)) return NK_F64;
    if (v->type == J_ARR) return NK_LIST;
    if (v->type == J_OBJ) {
        if (obj_keys_match_exact(v, k_sound_keys, 15)) return NK_SOUND;
        if (obj_keys_match_exact(v, k_color_keys, 5)) return NK_COLOR;
        if (obj_keys_match_exact(v, k_rect_keys, 4)) return NK_RECT;
        if (obj_keys_match_exact(v, k_vec2_keys, 2) &&
            npc_is_f32(j_obj_get(v, "x")) && npc_is_f32(j_obj_get(v, "y")))
            return NK_VEC2;
        if (v->u.obj.n == 1 && strcmp(v->u.obj.kvs[0].key, "value") == 0 &&
            npc_is_f32(v->u.obj.kvs[0].val))
            return NK_MULTF32;
        if (v->u.obj.n == 1 && strcmp(v->u.obj.kvs[0].key, "clr_type") == 0)
            return NK_GLOBALS;
        if (v->u.obj.n == 2 && strcmp(v->u.obj.kvs[0].key, "clr_type") == 0 &&
            strcmp(v->u.obj.kvs[1].key, "context") == 0)
            return NK_ENTITY_SOURCE;
        jdom_die("npc_defaults: unsupported object keys");
    }
    jdom_die("npc_defaults: unsupported value type");
    return NK_NONE;
}

static npc_kind_t npc_merge_kind(npc_kind_t a, npc_kind_t b)
{
    if (a == b) return a;
    if (a == NK_NULL) {
        if (b == NK_SOUND || b == NK_SOUND_OPT) return NK_SOUND_OPT;
        if (b == NK_GLOBALS || b == NK_GLOBALS_OPT) return NK_GLOBALS_OPT;
        jdom_die("npc_defaults: unsupported nullable kind");
    }
    if (b == NK_NULL) {
        if (a == NK_SOUND || a == NK_SOUND_OPT) return NK_SOUND_OPT;
        if (a == NK_GLOBALS || a == NK_GLOBALS_OPT) return NK_GLOBALS_OPT;
        jdom_die("npc_defaults: unsupported nullable kind");
    }
    if (a == NK_SOUND_OPT && b == NK_SOUND) return NK_SOUND_OPT;
    if (b == NK_SOUND_OPT && a == NK_SOUND) return NK_SOUND_OPT;
    if (a == NK_GLOBALS_OPT && b == NK_GLOBALS) return NK_GLOBALS_OPT;
    if (b == NK_GLOBALS_OPT && a == NK_GLOBALS) return NK_GLOBALS_OPT;
    jdom_die("npc_defaults: kind conflict");
    return a;
}

typedef struct {
    jval_t **rows;
    size_t n;
    ftok_map_t f32_tok;
    ftok_map_t f64_tok;
    npc_strtab_t strtab;
    u64_set_t f32_used;
    u64_set_t f64_used;
    FILE *src_body;
    FILE *acc_decls;
    FILE *acc_defs;
    FILE *print_stmts;
} npc_gen_t;

static void npc_note_f32(npc_gen_t *g, uint32_t bits)
{
    u64_set_add(&g->f32_used, (uint64_t)bits);
    const char *tok = ftok_get(&g->f32_tok, (uint64_t)bits);
    npc_strtab_add(&g->strtab, tok);
}

static void npc_note_f64(npc_gen_t *g, uint64_t bits)
{
    u64_set_add(&g->f64_used, bits);
    const char *tok = ftok_get(&g->f64_tok, bits);
    npc_strtab_add(&g->strtab, tok);
}

/* Generic intern_unique for fixed-size value records */
static size_t intern_unique_i64(const int64_t *vals, size_t n, int64_t *uniq, uint32_t *idxs)
{
    size_t nu = 0;
    for (size_t i = 0; i < n; i++) {
        size_t found = nu;
        for (size_t j = 0; j < nu; j++) {
            if (uniq[j] == vals[i]) { found = j; break; }
        }
        if (found == nu) uniq[nu++] = vals[i];
        idxs[i] = (uint32_t)found;
    }
    return nu;
}

static size_t intern_unique_u32(const uint32_t *vals, size_t n, uint32_t *uniq, uint32_t *idxs)
{
    size_t nu = 0;
    for (size_t i = 0; i < n; i++) {
        size_t found = nu;
        for (size_t j = 0; j < nu; j++) {
            if (uniq[j] == vals[i]) { found = j; break; }
        }
        if (found == nu) uniq[nu++] = vals[i];
        idxs[i] = (uint32_t)found;
    }
    return nu;
}

static size_t intern_unique_u64(const uint64_t *vals, size_t n, uint64_t *uniq, uint32_t *idxs)
{
    size_t nu = 0;
    for (size_t i = 0; i < n; i++) {
        size_t found = nu;
        for (size_t j = 0; j < nu; j++) {
            if (uniq[j] == vals[i]) { found = j; break; }
        }
        if (found == nu) uniq[nu++] = vals[i];
        idxs[i] = (uint32_t)found;
    }
    return nu;
}

static void npc_emit_scalar_bool(npc_gen_t *g, const char *key, const char *name)
{
    int64_t vals[NPC_ROW_COUNT] = {0};
    int64_t uniq[NPC_ROW_COUNT] = {0};
    uint32_t idxs[NPC_ROW_COUNT] = {0};
    for (size_t i = 0; i < g->n; i++) vals[i] = j_obj_get(g->rows[i], key)->u.b ? 1 : 0;
    size_t nu = intern_unique_i64(vals, g->n, uniq, idxs);
    fprintf(g->acc_decls, "int tr_npc_defaults_%s(int32_t id);\n", name);
    if (nu == 1) {
        fprintf(g->acc_defs,
            "int tr_npc_defaults_%s(int32_t id)\n"
            "{\n"
            "    (void)row_index(id);\n"
            "    return %lld;\n"
            "}\n\n", name, (long long)uniq[0]);
    } else {
        char aname[256];
        snprintf(aname, sizeof(aname), "k_%s", name);
        npc_emit_numbers_i64(g->src_body, "uint8_t", aname, vals, g->n, FMT_DEC);
        fprintf(g->acc_defs,
            "int tr_npc_defaults_%s(int32_t id)\n"
            "{\n"
            "    return (int)k_%s[row_index(id)];\n"
            "}\n\n", name, name);
    }
    fprintf(g->print_stmts,
            "    write_key(\"%s\"); fputs(tr_npc_defaults_%s(id) ? \"true\" : \"false\", stdout);\n",
            key, name);
}

static void npc_emit_scalar_int(npc_gen_t *g, const char *key, const char *name)
{
    int64_t vals[NPC_ROW_COUNT] = {0};
    int64_t uniq[NPC_ROW_COUNT] = {0};
    uint32_t idxs[NPC_ROW_COUNT] = {0};
    for (size_t i = 0; i < g->n; i++) vals[i] = j_obj_get(g->rows[i], key)->u.i;
    size_t nu = intern_unique_i64(vals, g->n, uniq, idxs);
    fprintf(g->acc_decls, "int64_t tr_npc_defaults_%s(int32_t id);\n", name);
    if (nu == 1) {
        fprintf(g->acc_defs,
            "int64_t tr_npc_defaults_%s(int32_t id)\n"
            "{\n"
            "    (void)row_index(id);\n"
            "    return %lld;\n"
            "}\n\n", name, (long long)uniq[0]);
    } else if (nu <= 256 && nu * 8 + g->n < g->n * 8) {
        const char *st = npc_int_store_type(uniq, nu);
        const char *it = npc_index_ctype(nu);
        char a1[256], a2[256];
        snprintf(a1, sizeof(a1), "k_%s_uniq", name);
        snprintf(a2, sizeof(a2), "k_%s_idx", name);
        npc_emit_numbers_i64(g->src_body, st, a1, uniq, nu, FMT_C_INT);
        npc_emit_numbers_u32(g->src_body, it, a2, idxs, g->n, FMT_C_INT);
        fprintf(g->acc_defs,
            "int64_t tr_npc_defaults_%s(int32_t id)\n"
            "{\n"
            "    return (int64_t)k_%s_uniq[k_%s_idx[row_index(id)]];\n"
            "}\n\n", name, name, name);
    } else {
        const char *st = npc_int_store_type(vals, g->n);
        char a1[256];
        snprintf(a1, sizeof(a1), "k_%s", name);
        npc_emit_numbers_i64(g->src_body, st, a1, vals, g->n, FMT_C_INT);
        fprintf(g->acc_defs,
            "int64_t tr_npc_defaults_%s(int32_t id)\n"
            "{\n"
            "    return (int64_t)k_%s[row_index(id)];\n"
            "}\n\n", name, name);
    }
    fprintf(g->print_stmts,
            "    write_key(\"%s\"); fprintf(stdout, \"%%lld\", (long long)tr_npc_defaults_%s(id));\n",
            key, name);
}

static void npc_emit_scalar_f32(npc_gen_t *g, const char *key, const char *name)
{
    uint32_t bits[NPC_ROW_COUNT] = {0};
    uint32_t uniq[NPC_ROW_COUNT] = {0};
    uint32_t idxs[NPC_ROW_COUNT] = {0};
    for (size_t i = 0; i < g->n; i++) {
        bits[i] = tg_parse_f32_bits(j_obj_get(g->rows[i], key));
        npc_note_f32(g, bits[i]);
    }
    size_t nu = intern_unique_u32(bits, g->n, uniq, idxs);
    fprintf(g->acc_decls, "uint32_t tr_npc_defaults_%s_bits(int32_t id);\n", name);
    fprintf(g->acc_decls, "float tr_npc_defaults_%s(int32_t id);\n", name);
    if (nu == 1) {
        fprintf(g->acc_defs,
            "uint32_t tr_npc_defaults_%s_bits(int32_t id)\n"
            "{\n"
            "    (void)row_index(id);\n"
            "    return 0x%08xu;\n"
            "}\n\n", name, uniq[0]);
    } else {
        char a1[256], a2[256];
        snprintf(a1, sizeof(a1), "k_%s_uniq", name);
        snprintf(a2, sizeof(a2), "k_%s_idx", name);
        npc_emit_numbers_u32(g->src_body, "uint32_t", a1, uniq, nu, FMT_HEX32);
        npc_emit_numbers_u32(g->src_body, npc_index_ctype(nu), a2, idxs, g->n, FMT_DEC);
        fprintf(g->acc_defs,
            "uint32_t tr_npc_defaults_%s_bits(int32_t id)\n"
            "{\n"
            "    return k_%s_uniq[k_%s_idx[row_index(id)]];\n"
            "}\n\n", name, name, name);
    }
    fprintf(g->acc_defs,
        "float tr_npc_defaults_%s(int32_t id)\n"
        "{\n"
        "    return tr_npc_f32_from_bits(tr_npc_defaults_%s_bits(id));\n"
        "}\n\n", name, name);
    fprintf(g->print_stmts,
            "    write_key(\"%s\"); write_f32_bits(tr_npc_defaults_%s_bits(id));\n",
            key, name);
}

static void npc_emit_scalar_f64(npc_gen_t *g, const char *key, const char *name)
{
    uint64_t bits[NPC_ROW_COUNT] = {0};
    uint64_t uniq[NPC_ROW_COUNT] = {0};
    uint32_t idxs[NPC_ROW_COUNT] = {0};
    for (size_t i = 0; i < g->n; i++) {
        bits[i] = tg_parse_f64_bits(j_obj_get(g->rows[i], key));
        npc_note_f64(g, bits[i]);
    }
    size_t nu = intern_unique_u64(bits, g->n, uniq, idxs);
    fprintf(g->acc_decls, "uint64_t tr_npc_defaults_%s_bits(int32_t id);\n", name);
    fprintf(g->acc_decls, "double tr_npc_defaults_%s(int32_t id);\n", name);
    if (nu == 1) {
        fprintf(g->acc_defs,
            "uint64_t tr_npc_defaults_%s_bits(int32_t id)\n"
            "{\n"
            "    (void)row_index(id);\n"
            "    return 0x%016llxull;\n"
            "}\n\n", name, (unsigned long long)uniq[0]);
    } else {
        char a1[256], a2[256];
        snprintf(a1, sizeof(a1), "k_%s_uniq", name);
        snprintf(a2, sizeof(a2), "k_%s_idx", name);
        npc_emit_numbers_u64(g->src_body, "uint64_t", a1, uniq, nu, FMT_HEX64);
        npc_emit_numbers_u32(g->src_body, npc_index_ctype(nu), a2, idxs, g->n, FMT_DEC);
        fprintf(g->acc_defs,
            "uint64_t tr_npc_defaults_%s_bits(int32_t id)\n"
            "{\n"
            "    return k_%s_uniq[k_%s_idx[row_index(id)]];\n"
            "}\n\n", name, name, name);
    }
    fprintf(g->acc_defs,
        "double tr_npc_defaults_%s(int32_t id)\n"
        "{\n"
        "    return tr_npc_f64_from_bits(tr_npc_defaults_%s_bits(id));\n"
        "}\n\n", name, name);
    fprintf(g->print_stmts,
            "    write_key(\"%s\"); write_f64_bits(tr_npc_defaults_%s_bits(id));\n",
            key, name);
}

static void npc_emit_scalar_str(npc_gen_t *g, const char *key, const char *name)
{
    uint32_t offs[NPC_ROW_COUNT] = {0};
    uint32_t uniq[NPC_ROW_COUNT] = {0};
    uint32_t idxs[NPC_ROW_COUNT] = {0};
    for (size_t i = 0; i < g->n; i++) {
        const jval_t *v = j_obj_get(g->rows[i], key);
        if (!v || v->type != J_STR) jdom_die("npc_defaults: expected non-null string");
        offs[i] = npc_strtab_add(&g->strtab, v->u.str.s);
    }
    size_t nu = intern_unique_u32(offs, g->n, uniq, idxs);
    fprintf(g->acc_decls, "const char *tr_npc_defaults_%s(int32_t id);\n", name);
    if (nu == 1) {
        fprintf(g->acc_defs,
            "const char *tr_npc_defaults_%s(int32_t id)\n"
            "{\n"
            "    (void)row_index(id);\n"
            "    return k_str + %uu;\n"
            "}\n\n", name, uniq[0]);
    } else {
        char a1[256], a2[256];
        snprintf(a1, sizeof(a1), "k_%s_off_uniq", name);
        snprintf(a2, sizeof(a2), "k_%s_idx", name);
        npc_emit_numbers_u32(g->src_body, "uint32_t", a1, uniq, nu, FMT_UINT);
        npc_emit_numbers_u32(g->src_body, npc_index_ctype(nu), a2, idxs, g->n, FMT_DEC);
        fprintf(g->acc_defs,
            "const char *tr_npc_defaults_%s(int32_t id)\n"
            "{\n"
            "    return k_str + k_%s_off_uniq[k_%s_idx[row_index(id)]];\n"
            "}\n\n", name, name, name);
    }
    fprintf(g->print_stmts,
            "    write_key(\"%s\"); write_json_string(tr_npc_defaults_%s(id));\n",
            key, name);
}

static void npc_emit_null_only(npc_gen_t *g, const char *key, const char *name)
{
    for (size_t i = 0; i < g->n; i++) {
        if (j_obj_get(g->rows[i], key)->type != J_NULL) jdom_die("expected null-only field");
    }
    fprintf(g->acc_decls, "int tr_npc_defaults_%s_is_null(int32_t id);\n", name);
    fprintf(g->acc_defs,
        "int tr_npc_defaults_%s_is_null(int32_t id)\n"
        "{\n"
        "    (void)row_index(id);\n"
        "    return 1;\n"
        "}\n\n", name);
    fprintf(g->print_stmts, "    write_key(\"%s\"); fputs(\"null\", stdout);\n", key);
}

typedef struct {
    const char *identifier;
    int is_looped;
    int limits_are_per_variant;
    int64_t max_instances;
    int64_t pause_behavior;
    uint32_t pitch;
    uint32_t pitch_variance;
    int play_only_if_focused;
    int64_t reroll_attempts;
    int64_t sound_limit_behavior;
    const char *sound_path;
    int64_t type;
    int var_null;
    int32_t *vars;
    size_t n_vars;
    int wt_null;
    uint32_t *wts;
    size_t n_wts;
    uint32_t volume;
} npc_sound_t;

static int str_eq_opt(const char *a, const char *b)
{
    if (!a && !b) return 1;
    if (!a || !b) return 0;
    return strcmp(a, b) == 0;
}

static int npc_sound_eq(const npc_sound_t *a, const npc_sound_t *b)
{
    if (!str_eq_opt(a->identifier, b->identifier)) return 0;
    if (a->is_looped != b->is_looped) return 0;
    if (a->limits_are_per_variant != b->limits_are_per_variant) return 0;
    if (a->max_instances != b->max_instances) return 0;
    if (a->pause_behavior != b->pause_behavior) return 0;
    if (a->pitch != b->pitch || a->pitch_variance != b->pitch_variance) return 0;
    if (a->play_only_if_focused != b->play_only_if_focused) return 0;
    if (a->reroll_attempts != b->reroll_attempts) return 0;
    if (a->sound_limit_behavior != b->sound_limit_behavior) return 0;
    if (!str_eq_opt(a->sound_path, b->sound_path)) return 0;
    if (a->type != b->type || a->volume != b->volume) return 0;
    if (a->var_null != b->var_null || a->n_vars != b->n_vars) return 0;
    if (!a->var_null && a->n_vars > 0 && memcmp(a->vars, b->vars, a->n_vars * sizeof(int32_t)) != 0) return 0;
    if (a->wt_null != b->wt_null || a->n_wts != b->n_wts) return 0;
    if (!a->wt_null && a->n_wts > 0 && memcmp(a->wts, b->wts, a->n_wts * sizeof(uint32_t)) != 0) return 0;
    return 1;
}

static void npc_emit_sound(npc_gen_t *g, const char *key, const char *name)
{
    npc_sound_t uniq[NPC_ROW_COUNT];
    size_t nu = 0;
    uint32_t row_idx[NPC_ROW_COUNT] = {0};

    int32_t *var_pool = NULL;
    size_t var_len = 0, var_cap = 0;
    uint32_t var_off[NPC_ROW_COUNT] = {0}, var_cnt[NPC_ROW_COUNT] = {0};
    int64_t var_null[NPC_ROW_COUNT] = {0};

    uint32_t *wt_pool = NULL;
    size_t wt_len = 0, wt_cap = 0;
    uint32_t wt_off[NPC_ROW_COUNT] = {0}, wt_cnt[NPC_ROW_COUNT] = {0};
    int64_t wt_null[NPC_ROW_COUNT] = {0};

    for (size_t i = 0; i < g->n; i++) {
        const jval_t *v = j_obj_get(g->rows[i], key);
        if (!v || v->type == J_NULL) {
            row_idx[i] = 0;
            continue;
        }
        npc_sound_t s;
        memset(&s, 0, sizeof(s));
        const jval_t *idv = j_obj_get(v, "identifier");
        s.identifier = (idv->type == J_NULL) ? NULL : idv->u.str.s;
        s.is_looped = j_obj_get(v, "is_looped")->u.b ? 1 : 0;
        s.limits_are_per_variant = j_obj_get(v, "limits_are_per_variant")->u.b ? 1 : 0;
        s.max_instances = j_obj_get(v, "max_instances")->u.i;
        s.pause_behavior = j_obj_get(v, "pause_behavior")->u.i;
        s.pitch = tg_parse_f32_bits(j_obj_get(v, "pitch"));
        s.pitch_variance = tg_parse_f32_bits(j_obj_get(v, "pitch_variance"));
        s.play_only_if_focused = j_obj_get(v, "play_only_if_focused")->u.b ? 1 : 0;
        s.reroll_attempts = j_obj_get(v, "reroll_attempts")->u.i;
        s.sound_limit_behavior = j_obj_get(v, "sound_limit_behavior")->u.i;
        const jval_t *spv = j_obj_get(v, "sound_path");
        s.sound_path = (spv->type == J_NULL) ? NULL : spv->u.str.s;
        s.type = j_obj_get(v, "type")->u.i;
        s.volume = tg_parse_f32_bits(j_obj_get(v, "volume"));
        const jval_t *vv = j_obj_get(v, "variants");
        if (vv->type == J_NULL) {
            s.var_null = 1;
        } else {
            s.n_vars = vv->u.arr.n;
            if (s.n_vars) {
                s.vars = xmalloc(s.n_vars * sizeof(int32_t));
                for (size_t j = 0; j < s.n_vars; j++) s.vars[j] = (int32_t)vv->u.arr.items[j]->u.i;
            }
        }
        const jval_t *wv = j_obj_get(v, "variants_weights");
        if (wv->type == J_NULL) {
            s.wt_null = 1;
        } else {
            s.n_wts = wv->u.arr.n;
            if (s.n_wts) {
                s.wts = xmalloc(s.n_wts * sizeof(uint32_t));
                for (size_t j = 0; j < s.n_wts; j++) s.wts[j] = tg_parse_f32_bits(wv->u.arr.items[j]);
            }
        }

        size_t found = nu;
        for (size_t j = 0; j < nu; j++) {
            if (npc_sound_eq(&uniq[j], &s)) { found = j; break; }
        }
        if (found == nu) {
            uniq[nu] = s;
            if (s.var_null) {
                var_null[nu] = 1;
                var_off[nu] = 0;
                var_cnt[nu] = 0;
            } else {
                var_null[nu] = 0;
                var_off[nu] = (uint32_t)var_len;
                var_cnt[nu] = (uint32_t)s.n_vars;
                while (var_len + s.n_vars > var_cap) {
                    var_cap = var_cap ? var_cap * 2 : 64;
                    var_pool = xrealloc(var_pool, var_cap * sizeof(int32_t));
                }
                if (s.n_vars) memcpy(var_pool + var_len, s.vars, s.n_vars * sizeof(int32_t));
                var_len += s.n_vars;
            }
            if (s.wt_null) {
                wt_null[nu] = 1;
                wt_off[nu] = 0;
                wt_cnt[nu] = 0;
            } else {
                wt_null[nu] = 0;
                wt_off[nu] = (uint32_t)wt_len;
                wt_cnt[nu] = (uint32_t)s.n_wts;
                while (wt_len + s.n_wts > wt_cap) {
                    wt_cap = wt_cap ? wt_cap * 2 : 64;
                    wt_pool = xrealloc(wt_pool, wt_cap * sizeof(uint32_t));
                }
                if (s.n_wts) memcpy(wt_pool + wt_len, s.wts, s.n_wts * sizeof(uint32_t));
                wt_len += s.n_wts;
            }
            nu++;
        } else {
            free(s.vars);
            free(s.wts);
        }
        row_idx[i] = (uint32_t)(found + 1);
    }

    if (nu == 0) jdom_die("sound field has no present values");

    /* Exact strtab / note_f32 order matching gen_npc_defaults.py */
    for (size_t i = 0; i < nu; i++) {
        npc_note_f32(g, uniq[i].pitch);
        npc_note_f32(g, uniq[i].pitch_variance);
        npc_note_f32(g, uniq[i].volume);
        if (uniq[i].sound_path) npc_strtab_add(&g->strtab, uniq[i].sound_path);
        if (uniq[i].identifier) npc_strtab_add(&g->strtab, uniq[i].identifier);
    }
    for (size_t i = 0; i < wt_len; i++) npc_note_f32(g, wt_pool[i]);

    char aname[256];
    snprintf(aname, sizeof(aname), "k_%s_idx", name);
    npc_emit_numbers_u32(g->src_body, npc_index_ctype(nu + 1), aname, row_idx, g->n, FMT_DEC);

    int64_t ident_null[NPC_ROW_COUNT] = {0}, looped[NPC_ROW_COUNT] = {0}, lim[NPC_ROW_COUNT] = {0};
    int64_t maxinst[NPC_ROW_COUNT] = {0}, pause[NPC_ROW_COUNT] = {0}, focus[NPC_ROW_COUNT] = {0};
    int64_t reroll[NPC_ROW_COUNT] = {0}, slb[NPC_ROW_COUNT] = {0}, typ[NPC_ROW_COUNT] = {0};
    uint32_t ident_off[NPC_ROW_COUNT] = {0}, pitch[NPC_ROW_COUNT] = {0}, pvar[NPC_ROW_COUNT] = {0};
    uint32_t path_off[NPC_ROW_COUNT] = {0}, vol[NPC_ROW_COUNT] = {0};

    for (size_t i = 0; i < nu; i++) {
        if (!uniq[i].identifier) { ident_off[i] = 0; ident_null[i] = 1; }
        else { ident_off[i] = npc_strtab_add(&g->strtab, uniq[i].identifier); ident_null[i] = 0; }
        looped[i] = uniq[i].is_looped;
        lim[i] = uniq[i].limits_are_per_variant;
        maxinst[i] = uniq[i].max_instances;
        pause[i] = uniq[i].pause_behavior;
        pitch[i] = uniq[i].pitch;
        pvar[i] = uniq[i].pitch_variance;
        focus[i] = uniq[i].play_only_if_focused;
        reroll[i] = uniq[i].reroll_attempts;
        slb[i] = uniq[i].sound_limit_behavior;
        path_off[i] = uniq[i].sound_path ? npc_strtab_add(&g->strtab, uniq[i].sound_path) : 0;
        typ[i] = uniq[i].type;
        vol[i] = uniq[i].volume;
    }

    snprintf(aname, sizeof(aname), "k_%s_ident_null", name);
    npc_emit_numbers_i64(g->src_body, "uint8_t", aname, ident_null, nu, FMT_DEC);
    snprintf(aname, sizeof(aname), "k_%s_ident_off", name);
    npc_emit_numbers_u32(g->src_body, "uint32_t", aname, ident_off, nu, FMT_UINT);
    snprintf(aname, sizeof(aname), "k_%s_looped", name);
    npc_emit_numbers_i64(g->src_body, "uint8_t", aname, looped, nu, FMT_DEC);
    snprintf(aname, sizeof(aname), "k_%s_lim", name);
    npc_emit_numbers_i64(g->src_body, "uint8_t", aname, lim, nu, FMT_DEC);
    snprintf(aname, sizeof(aname), "k_%s_maxinst", name);
    npc_emit_numbers_i64(g->src_body, npc_int_store_type(maxinst, nu), aname, maxinst, nu, FMT_DEC);
    snprintf(aname, sizeof(aname), "k_%s_pause", name);
    npc_emit_numbers_i64(g->src_body, npc_int_store_type(pause, nu), aname, pause, nu, FMT_DEC);
    snprintf(aname, sizeof(aname), "k_%s_pitch", name);
    npc_emit_numbers_u32(g->src_body, "uint32_t", aname, pitch, nu, FMT_HEX32);
    snprintf(aname, sizeof(aname), "k_%s_pvar", name);
    npc_emit_numbers_u32(g->src_body, "uint32_t", aname, pvar, nu, FMT_HEX32);
    snprintf(aname, sizeof(aname), "k_%s_focus", name);
    npc_emit_numbers_i64(g->src_body, "uint8_t", aname, focus, nu, FMT_DEC);
    snprintf(aname, sizeof(aname), "k_%s_reroll", name);
    npc_emit_numbers_i64(g->src_body, npc_int_store_type(reroll, nu), aname, reroll, nu, FMT_DEC);
    snprintf(aname, sizeof(aname), "k_%s_slb", name);
    npc_emit_numbers_i64(g->src_body, npc_int_store_type(slb, nu), aname, slb, nu, FMT_DEC);
    snprintf(aname, sizeof(aname), "k_%s_path_off", name);
    npc_emit_numbers_u32(g->src_body, "uint32_t", aname, path_off, nu, FMT_UINT);
    snprintf(aname, sizeof(aname), "k_%s_type", name);
    npc_emit_numbers_i64(g->src_body, npc_int_store_type(typ, nu), aname, typ, nu, FMT_DEC);
    snprintf(aname, sizeof(aname), "k_%s_vol", name);
    npc_emit_numbers_u32(g->src_body, "uint32_t", aname, vol, nu, FMT_HEX32);
    snprintf(aname, sizeof(aname), "k_%s_var_null", name);
    npc_emit_numbers_i64(g->src_body, "uint8_t", aname, var_null, nu, FMT_DEC);
    snprintf(aname, sizeof(aname), "k_%s_var_off", name);
    npc_emit_numbers_u32(g->src_body, "uint32_t", aname, var_off, nu, FMT_UINT);
    snprintf(aname, sizeof(aname), "k_%s_var_cnt", name);
    npc_emit_numbers_u32(g->src_body, "uint32_t", aname, var_cnt, nu, FMT_UINT);
    if (var_len > 0) {
        int64_t *vp64 = xmalloc(var_len * sizeof(int64_t));
        for (size_t i = 0; i < var_len; i++) vp64[i] = var_pool[i];
        snprintf(aname, sizeof(aname), "k_%s_var_pool", name);
        npc_emit_numbers_i64(g->src_body, "int32_t", aname, vp64, var_len, FMT_DEC);
        free(vp64);
    } else {
        fprintf(g->src_body, "static const int32_t k_%s_var_pool[1] = { 0 };\n\n", name);
    }
    snprintf(aname, sizeof(aname), "k_%s_wt_null", name);
    npc_emit_numbers_i64(g->src_body, "uint8_t", aname, wt_null, nu, FMT_DEC);
    snprintf(aname, sizeof(aname), "k_%s_wt_off", name);
    npc_emit_numbers_u32(g->src_body, "uint32_t", aname, wt_off, nu, FMT_UINT);
    snprintf(aname, sizeof(aname), "k_%s_wt_cnt", name);
    npc_emit_numbers_u32(g->src_body, "uint32_t", aname, wt_cnt, nu, FMT_UINT);
    if (wt_len > 0) {
        snprintf(aname, sizeof(aname), "k_%s_wt_pool", name);
        npc_emit_numbers_u32(g->src_body, "uint32_t", aname, wt_pool, wt_len, FMT_HEX32);
    } else {
        fprintf(g->src_body, "static const uint32_t k_%s_wt_pool[1] = { 0u };\n\n", name);
    }

    fprintf(g->acc_decls, "tr_npc_sound_style_t tr_npc_defaults_%s(int32_t id);\n", name);
    fprintf(g->acc_defs,
        "tr_npc_sound_style_t tr_npc_defaults_%s(int32_t id)\n"
        "{\n"
        "    tr_npc_sound_style_t s;\n"
        "    uint32_t u;\n"
        "    uint32_t ui;\n"
        "    memset(&s, 0, sizeof(s));\n"
        "    u = (uint32_t)k_%s_idx[row_index(id)];\n"
        "    if (u == 0u) {\n"
        "        s.is_null = 1;\n"
        "        s.variants_is_null = 1;\n"
        "        s.variants_weights_is_null = 1;\n"
        "        return s;\n"
        "    }\n"
        "    ui = u - 1u;\n"
        "    s.is_null = 0;\n"
        "    s.identifier = k_%s_ident_null[ui] ? NULL : (k_str + k_%s_ident_off[ui]);\n"
        "    s.is_looped = (int)k_%s_looped[ui];\n"
        "    s.limits_are_per_variant = (int)k_%s_lim[ui];\n"
        "    s.max_instances = (int64_t)k_%s_maxinst[ui];\n"
        "    s.pause_behavior = (int64_t)k_%s_pause[ui];\n"
        "    s.pitch = tr_npc_f32_pack(k_%s_pitch[ui]);\n"
        "    s.pitch_variance = tr_npc_f32_pack(k_%s_pvar[ui]);\n"
        "    s.play_only_if_focused = (int)k_%s_focus[ui];\n"
        "    s.reroll_attempts = (int64_t)k_%s_reroll[ui];\n"
        "    s.sound_limit_behavior = (int64_t)k_%s_slb[ui];\n"
        "    s.sound_path = k_str + k_%s_path_off[ui];\n"
        "    s.type = (int64_t)k_%s_type[ui];\n"
        "    s.variants_is_null = (int)k_%s_var_null[ui];\n"
        "    s.variants_count = k_%s_var_cnt[ui];\n"
        "    s.variants = s.variants_is_null ? NULL : (k_%s_var_pool + k_%s_var_off[ui]);\n"
        "    s.variants_weights_is_null = (int)k_%s_wt_null[ui];\n"
        "    s.variants_weights_count = k_%s_wt_cnt[ui];\n"
        "    s.variants_weights_bits = s.variants_weights_is_null ? NULL : (k_%s_wt_pool + k_%s_wt_off[ui]);\n"
        "    s.volume = tr_npc_f32_pack(k_%s_vol[ui]);\n"
        "    return s;\n"
        "}\n\n",
        name, name, name, name, name, name, name, name, name, name, name, name,
        name, name, name, name, name, name, name, name, name, name, name, name);
    fprintf(g->print_stmts, "    write_key(\"%s\"); write_sound(tr_npc_defaults_%s(id));\n", key, name);

    for (size_t i = 0; i < nu; i++) { free(uniq[i].vars); free(uniq[i].wts); }
    free(var_pool);
    free(wt_pool);
}

static void npc_emit_color(npc_gen_t *g, const char *key, const char *name)
{
    int64_t ua[NPC_ROW_COUNT] = {0}, ub[NPC_ROW_COUNT] = {0}, ug[NPC_ROW_COUNT] = {0}, up[NPC_ROW_COUNT] = {0}, ur[NPC_ROW_COUNT] = {0};
    uint32_t idxs[NPC_ROW_COUNT] = {0};
    size_t nu = 0;
    for (size_t i = 0; i < g->n; i++) {
        const jval_t *v = j_obj_get(g->rows[i], key);
        int64_t a = j_obj_get(v, "a")->u.i, b = j_obj_get(v, "b")->u.i;
        int64_t gg = j_obj_get(v, "g")->u.i, p = j_obj_get(v, "packed")->u.i, r = j_obj_get(v, "r")->u.i;
        size_t found = nu;
        for (size_t j = 0; j < nu; j++) {
            if (ua[j] == a && ub[j] == b && ug[j] == gg && up[j] == p && ur[j] == r) { found = j; break; }
        }
        if (found == nu) { ua[nu] = a; ub[nu] = b; ug[nu] = gg; up[nu] = p; ur[nu] = r; nu++; }
        idxs[i] = (uint32_t)found;
    }
    char aname[256];
    snprintf(aname, sizeof(aname), "k_%s_a", name);
    npc_emit_numbers_i64(g->src_body, npc_int_store_type(ua, nu), aname, ua, nu, FMT_C_INT);
    snprintf(aname, sizeof(aname), "k_%s_b", name);
    npc_emit_numbers_i64(g->src_body, npc_int_store_type(ub, nu), aname, ub, nu, FMT_C_INT);
    snprintf(aname, sizeof(aname), "k_%s_g", name);
    npc_emit_numbers_i64(g->src_body, npc_int_store_type(ug, nu), aname, ug, nu, FMT_C_INT);
    snprintf(aname, sizeof(aname), "k_%s_packed", name);
    npc_emit_numbers_i64(g->src_body, npc_int_store_type(up, nu), aname, up, nu, FMT_C_INT);
    snprintf(aname, sizeof(aname), "k_%s_r", name);
    npc_emit_numbers_i64(g->src_body, npc_int_store_type(ur, nu), aname, ur, nu, FMT_C_INT);
    snprintf(aname, sizeof(aname), "k_%s_idx", name);
    npc_emit_numbers_u32(g->src_body, npc_index_ctype(nu), aname, idxs, g->n, FMT_C_INT);
    fprintf(g->acc_decls, "tr_npc_color_t tr_npc_defaults_%s(int32_t id);\n", name);
    fprintf(g->acc_defs,
        "tr_npc_color_t tr_npc_defaults_%s(int32_t id)\n"
        "{\n"
        "    uint32_t u = (uint32_t)k_%s_idx[row_index(id)];\n"
        "    tr_npc_color_t c;\n"
        "    c.a = (int64_t)k_%s_a[u];\n"
        "    c.b = (int64_t)k_%s_b[u];\n"
        "    c.g = (int64_t)k_%s_g[u];\n"
        "    c.packed = (int64_t)k_%s_packed[u];\n"
        "    c.r = (int64_t)k_%s_r[u];\n"
        "    return c;\n"
        "}\n\n", name, name, name, name, name, name, name);
    fprintf(g->print_stmts, "    write_key(\"%s\"); write_color(tr_npc_defaults_%s(id));\n", key, name);
}

static void npc_emit_rect(npc_gen_t *g, const char *key, const char *name)
{
    int64_t uh[NPC_ROW_COUNT] = {0}, uw[NPC_ROW_COUNT] = {0}, ux[NPC_ROW_COUNT] = {0}, uy[NPC_ROW_COUNT] = {0};
    uint32_t idxs[NPC_ROW_COUNT] = {0};
    size_t nu = 0;
    for (size_t i = 0; i < g->n; i++) {
        const jval_t *v = j_obj_get(g->rows[i], key);
        int64_t h = j_obj_get(v, "height")->u.i, w = j_obj_get(v, "width")->u.i;
        int64_t x = j_obj_get(v, "x")->u.i, y = j_obj_get(v, "y")->u.i;
        size_t found = nu;
        for (size_t j = 0; j < nu; j++) {
            if (uh[j] == h && uw[j] == w && ux[j] == x && uy[j] == y) { found = j; break; }
        }
        if (found == nu) { uh[nu] = h; uw[nu] = w; ux[nu] = x; uy[nu] = y; nu++; }
        idxs[i] = (uint32_t)found;
    }
    char aname[256];
    snprintf(aname, sizeof(aname), "k_%s_h", name);
    npc_emit_numbers_i64(g->src_body, npc_int_store_type(uh, nu), aname, uh, nu, FMT_DEC);
    snprintf(aname, sizeof(aname), "k_%s_w", name);
    npc_emit_numbers_i64(g->src_body, npc_int_store_type(uw, nu), aname, uw, nu, FMT_DEC);
    snprintf(aname, sizeof(aname), "k_%s_x", name);
    npc_emit_numbers_i64(g->src_body, npc_int_store_type(ux, nu), aname, ux, nu, FMT_DEC);
    snprintf(aname, sizeof(aname), "k_%s_y", name);
    npc_emit_numbers_i64(g->src_body, npc_int_store_type(uy, nu), aname, uy, nu, FMT_DEC);
    snprintf(aname, sizeof(aname), "k_%s_idx", name);
    npc_emit_numbers_u32(g->src_body, npc_index_ctype(nu), aname, idxs, g->n, FMT_DEC);
    fprintf(g->acc_decls, "tr_npc_rect_t tr_npc_defaults_%s(int32_t id);\n", name);
    fprintf(g->acc_defs,
        "tr_npc_rect_t tr_npc_defaults_%s(int32_t id)\n"
        "{\n"
        "    uint32_t u = (uint32_t)k_%s_idx[row_index(id)];\n"
        "    tr_npc_rect_t r;\n"
        "    r.height = (int64_t)k_%s_h[u];\n"
        "    r.width = (int64_t)k_%s_w[u];\n"
        "    r.x = (int64_t)k_%s_x[u];\n"
        "    r.y = (int64_t)k_%s_y[u];\n"
        "    return r;\n"
        "}\n\n", name, name, name, name, name, name);
    fprintf(g->print_stmts, "    write_key(\"%s\"); write_rect(tr_npc_defaults_%s(id));\n", key, name);
}

static void npc_emit_vec2(npc_gen_t *g, const char *key, const char *name)
{
    uint32_t ux[NPC_ROW_COUNT] = {0}, uy[NPC_ROW_COUNT] = {0}, idxs[NPC_ROW_COUNT] = {0};
    size_t nu = 0;
    for (size_t i = 0; i < g->n; i++) {
        const jval_t *v = j_obj_get(g->rows[i], key);
        uint32_t x = tg_parse_f32_bits(j_obj_get(v, "x"));
        uint32_t y = tg_parse_f32_bits(j_obj_get(v, "y"));
        npc_note_f32(g, x);
        npc_note_f32(g, y);
        size_t found = nu;
        for (size_t j = 0; j < nu; j++) {
            if (ux[j] == x && uy[j] == y) { found = j; break; }
        }
        if (found == nu) { ux[nu] = x; uy[nu] = y; nu++; }
        idxs[i] = (uint32_t)found;
    }
    char aname[256];
    snprintf(aname, sizeof(aname), "k_%s_x", name);
    npc_emit_numbers_u32(g->src_body, "uint32_t", aname, ux, nu, FMT_HEX32);
    snprintf(aname, sizeof(aname), "k_%s_y", name);
    npc_emit_numbers_u32(g->src_body, "uint32_t", aname, uy, nu, FMT_HEX32);
    snprintf(aname, sizeof(aname), "k_%s_idx", name);
    npc_emit_numbers_u32(g->src_body, npc_index_ctype(nu), aname, idxs, g->n, FMT_DEC);
    fprintf(g->acc_decls, "tr_npc_vec2_t tr_npc_defaults_%s(int32_t id);\n", name);
    fprintf(g->acc_defs,
        "tr_npc_vec2_t tr_npc_defaults_%s(int32_t id)\n"
        "{\n"
        "    uint32_t u = (uint32_t)k_%s_idx[row_index(id)];\n"
        "    tr_npc_vec2_t v;\n"
        "    v.x = tr_npc_f32_pack(k_%s_x[u]);\n"
        "    v.y = tr_npc_f32_pack(k_%s_y[u]);\n"
        "    return v;\n"
        "}\n\n", name, name, name, name);
    fprintf(g->print_stmts, "    write_key(\"%s\"); write_vec2(tr_npc_defaults_%s(id));\n", key, name);
}

static void npc_emit_multf32(npc_gen_t *g, const char *key, const char *name)
{
    uint32_t bits[NPC_ROW_COUNT] = {0}, uniq[NPC_ROW_COUNT] = {0}, idxs[NPC_ROW_COUNT] = {0};
    for (size_t i = 0; i < g->n; i++) {
        bits[i] = tg_parse_f32_bits(j_obj_get(j_obj_get(g->rows[i], key), "value"));
        npc_note_f32(g, bits[i]);
    }
    size_t nu = intern_unique_u32(bits, g->n, uniq, idxs);
    fprintf(g->acc_decls, "tr_npc_multf32_t tr_npc_defaults_%s(int32_t id);\n", name);
    if (nu == 1) {
        fprintf(g->acc_defs,
            "tr_npc_multf32_t tr_npc_defaults_%s(int32_t id)\n"
            "{\n"
            "    tr_npc_multf32_t m;\n"
            "    (void)row_index(id);\n"
            "    m.value = tr_npc_f32_pack(0x%08xu);\n"
            "    return m;\n"
            "}\n\n", name, uniq[0]);
    } else {
        char a1[256], a2[256];
        snprintf(a1, sizeof(a1), "k_%s_uniq", name);
        snprintf(a2, sizeof(a2), "k_%s_idx", name);
        npc_emit_numbers_u32(g->src_body, "uint32_t", a1, uniq, nu, FMT_HEX32);
        npc_emit_numbers_u32(g->src_body, npc_index_ctype(nu), a2, idxs, g->n, FMT_DEC);
        fprintf(g->acc_defs,
            "tr_npc_multf32_t tr_npc_defaults_%s(int32_t id)\n"
            "{\n"
            "    tr_npc_multf32_t m;\n"
            "    m.value = tr_npc_f32_pack(k_%s_uniq[k_%s_idx[row_index(id)]]);\n"
            "    return m;\n"
            "}\n\n", name, name, name);
    }
    fprintf(g->print_stmts, "    write_key(\"%s\"); write_multf32(tr_npc_defaults_%s(id));\n", key, name);
}

static void npc_emit_globals(npc_gen_t *g, const char *key, const char *name)
{
    const char *uniq[NPC_ROW_COUNT] = {0};
    uint32_t idxs[NPC_ROW_COUNT] = {0};
    size_t nu = 0;
    for (size_t i = 0; i < g->n; i++) {
        const jval_t *v = j_obj_get(g->rows[i], key);
        const char *ct = NULL;
        if (v->type != J_NULL) {
            const jval_t *ctv = j_obj_get(v, "clr_type");
            ct = (ctv->type == J_NULL) ? NULL : ctv->u.str.s;
            if (ct) npc_strtab_add(&g->strtab, ct);
        }
        size_t found = nu;
        for (size_t j = 0; j < nu; j++) {
            if (str_eq_opt(uniq[j], ct)) { found = j; break; }
        }
        if (found == nu) uniq[nu++] = ct;
        idxs[i] = (uint32_t)found;
    }
    int64_t is_null[NPC_ROW_COUNT] = {0};
    uint32_t offs[NPC_ROW_COUNT] = {0};
    for (size_t i = 0; i < nu; i++) {
        is_null[i] = uniq[i] ? 0 : 1;
        offs[i] = uniq[i] ? npc_strtab_add(&g->strtab, uniq[i]) : 0;
    }
    char aname[256];
    snprintf(aname, sizeof(aname), "k_%s_null", name);
    npc_emit_numbers_i64(g->src_body, "uint8_t", aname, is_null, nu, FMT_DEC);
    snprintf(aname, sizeof(aname), "k_%s_off", name);
    npc_emit_numbers_u32(g->src_body, "uint32_t", aname, offs, nu, FMT_UINT);
    snprintf(aname, sizeof(aname), "k_%s_idx", name);
    npc_emit_numbers_u32(g->src_body, npc_index_ctype(nu), aname, idxs, g->n, FMT_DEC);
    fprintf(g->acc_decls, "tr_npc_globals_t tr_npc_defaults_%s(int32_t id);\n", name);
    fprintf(g->acc_defs,
        "tr_npc_globals_t tr_npc_defaults_%s(int32_t id)\n"
        "{\n"
        "    uint32_t u = (uint32_t)k_%s_idx[row_index(id)];\n"
        "    tr_npc_globals_t g;\n"
        "    g.is_null = (int)k_%s_null[u];\n"
        "    g.clr_type = g.is_null ? NULL : (k_str + k_%s_off[u]);\n"
        "    return g;\n"
        "}\n\n", name, name, name, name);
    fprintf(g->print_stmts, "    write_key(\"%s\"); write_globals(tr_npc_defaults_%s(id));\n", key, name);
}

static void npc_emit_entity_source(npc_gen_t *g, const char *key, const char *name)
{
    const char *uct[NPC_ROW_COUNT] = {0}, *uctx[NPC_ROW_COUNT] = {0};
    uint32_t idxs[NPC_ROW_COUNT] = {0};
    size_t nu = 0;
    for (size_t i = 0; i < g->n; i++) {
        const jval_t *v = j_obj_get(g->rows[i], key);
        const jval_t *ctv = j_obj_get(v, "clr_type");
        const jval_t *ctxv = j_obj_get(v, "context");
        const char *ct = (ctv->type == J_NULL) ? NULL : ctv->u.str.s;
        const char *ctx = (ctxv->type == J_NULL) ? NULL : ctxv->u.str.s;
        if (ct) npc_strtab_add(&g->strtab, ct);
        if (ctx) npc_strtab_add(&g->strtab, ctx);
        size_t found = nu;
        for (size_t j = 0; j < nu; j++) {
            if (str_eq_opt(uct[j], ct) && str_eq_opt(uctx[j], ctx)) { found = j; break; }
        }
        if (found == nu) { uct[nu] = ct; uctx[nu] = ctx; nu++; }
        idxs[i] = (uint32_t)found;
    }
    int64_t ct_null[NPC_ROW_COUNT] = {0}, ctx_null[NPC_ROW_COUNT] = {0};
    uint32_t ct_off[NPC_ROW_COUNT] = {0}, ctx_off[NPC_ROW_COUNT] = {0};
    for (size_t i = 0; i < nu; i++) {
        ct_null[i] = uct[i] ? 0 : 1;
        ct_off[i] = uct[i] ? npc_strtab_add(&g->strtab, uct[i]) : 0;
        ctx_null[i] = uctx[i] ? 0 : 1;
        ctx_off[i] = uctx[i] ? npc_strtab_add(&g->strtab, uctx[i]) : 0;
    }
    char aname[256];
    snprintf(aname, sizeof(aname), "k_%s_ct_null", name);
    npc_emit_numbers_i64(g->src_body, "uint8_t", aname, ct_null, nu, FMT_DEC);
    snprintf(aname, sizeof(aname), "k_%s_ct_off", name);
    npc_emit_numbers_u32(g->src_body, "uint32_t", aname, ct_off, nu, FMT_UINT);
    snprintf(aname, sizeof(aname), "k_%s_ctx_null", name);
    npc_emit_numbers_i64(g->src_body, "uint8_t", aname, ctx_null, nu, FMT_DEC);
    snprintf(aname, sizeof(aname), "k_%s_ctx_off", name);
    npc_emit_numbers_u32(g->src_body, "uint32_t", aname, ctx_off, nu, FMT_UINT);
    snprintf(aname, sizeof(aname), "k_%s_idx", name);
    npc_emit_numbers_u32(g->src_body, npc_index_ctype(nu), aname, idxs, g->n, FMT_DEC);
    fprintf(g->acc_decls, "tr_npc_entity_source_t tr_npc_defaults_%s(int32_t id);\n", name);
    fprintf(g->acc_defs,
        "tr_npc_entity_source_t tr_npc_defaults_%s(int32_t id)\n"
        "{\n"
        "    uint32_t u = (uint32_t)k_%s_idx[row_index(id)];\n"
        "    tr_npc_entity_source_t e;\n"
        "    e.clr_type = k_%s_ct_null[u] ? NULL : (k_str + k_%s_ct_off[u]);\n"
        "    e.context = k_%s_ctx_null[u] ? NULL : (k_str + k_%s_ctx_off[u]);\n"
        "    return e;\n"
        "}\n\n", name, name, name, name, name, name);
    fprintf(g->print_stmts, "    write_key(\"%s\"); write_entity_source(tr_npc_defaults_%s(id));\n", key, name);
}

/* Generic sequence interner for fixed-element-size arrays */
static void intern_seq_bytes(const void *const *seqs, const size_t *lens, size_t nrows,
                             size_t elem_sz, unsigned char **out_pool, size_t *out_plen,
                             uint32_t *offs, uint32_t *cnts)
{
    size_t pcap = 1024, plen = 0;
    unsigned char *pool = xmalloc(pcap * elem_sz);
    uint32_t seen_off[NPC_ROW_COUNT];
    size_t seen_len[NPC_ROW_COUNT];
    size_t nseen = 0;
    for (size_t i = 0; i < nrows; i++) {
        size_t n = lens[i];
        size_t found = nseen;
        for (size_t j = 0; j < nseen; j++) {
            if (seen_len[j] == n &&
                (n == 0 || memcmp(pool + (size_t)seen_off[j] * elem_sz, seqs[i], n * elem_sz) == 0)) {
                found = j;
                break;
            }
        }
        if (found == nseen) {
            seen_off[nseen] = (uint32_t)plen;
            seen_len[nseen] = n;
            while (plen + n > pcap) {
                pcap *= 2;
                pool = xrealloc(pool, pcap * elem_sz);
            }
            if (n > 0) memcpy(pool + plen * elem_sz, seqs[i], n * elem_sz);
            plen += n;
            nseen++;
        }
        offs[i] = seen_off[found];
        cnts[i] = (uint32_t)seen_len[found];
    }
    *out_pool = pool;
    *out_plen = plen;
}

static void npc_emit_list(npc_gen_t *g, const char *key, const char *name)
{
    npc_kind_t ek = NK_NONE;
    for (size_t i = 0; i < g->n; i++) {
        const jval_t *arr = j_obj_get(g->rows[i], key);
        if (!arr || arr->type != J_ARR) jdom_die("npc_defaults: expected list");
        for (size_t j = 0; j < arr->u.arr.n; j++) {
            npc_kind_t k = npc_classify_top(arr->u.arr.items[j]);
            ek = (ek == NK_NONE) ? k : npc_merge_kind(ek, k);
        }
    }
    if (ek == NK_NONE) jdom_die("npc_defaults: empty list column");

    uint32_t offs[NPC_ROW_COUNT] = {0}, cnts[NPC_ROW_COUNT] = {0};
    size_t lens[NPC_ROW_COUNT] = {0};
    char aname[256];

    if (ek == NK_BOOL || ek == NK_INT) {
        int64_t *seqs[NPC_ROW_COUNT];
        for (size_t i = 0; i < g->n; i++) {
            const jval_t *arr = j_obj_get(g->rows[i], key);
            lens[i] = arr->u.arr.n;
            seqs[i] = lens[i] ? xmalloc(lens[i] * sizeof(int64_t)) : NULL;
            for (size_t j = 0; j < lens[i]; j++)
                seqs[i][j] = (ek == NK_BOOL) ? (arr->u.arr.items[j]->u.b ? 1 : 0) : arr->u.arr.items[j]->u.i;
        }
        unsigned char *raw_pool = NULL;
        size_t plen = 0;
        intern_seq_bytes((const void *const *)seqs, lens, g->n, sizeof(int64_t), &raw_pool, &plen, offs, cnts);
        int64_t *pool = (int64_t *)raw_pool;
        for (size_t i = 0; i < g->n; i++) free(seqs[i]);

        if (ek == NK_BOOL) {
            snprintf(aname, sizeof(aname), "k_%s_pool", name);
            npc_emit_numbers_i64(g->src_body, "uint8_t", aname, pool, plen, FMT_DEC);
            snprintf(aname, sizeof(aname), "k_%s_off", name);
            npc_emit_numbers_u32(g->src_body, "uint32_t", aname, offs, g->n, FMT_UINT);
            snprintf(aname, sizeof(aname), "k_%s_cnt", name);
            npc_emit_numbers_u32(g->src_body, "uint32_t", aname, cnts, g->n, FMT_UINT);
            fprintf(g->acc_decls, "uint32_t tr_npc_defaults_%s_count(int32_t id);\n", name);
            fprintf(g->acc_decls, "int tr_npc_defaults_%s_at(int32_t id, uint32_t i);\n", name);
            fprintf(g->acc_defs,
                "uint32_t tr_npc_defaults_%s_count(int32_t id)\n"
                "{\n"
                "    return k_%s_cnt[row_index(id)];\n"
                "}\n\n"
                "int tr_npc_defaults_%s_at(int32_t id, uint32_t i)\n"
                "{\n"
                "    uint32_t r = row_index(id);\n"
                "    if (i >= k_%s_cnt[r])\n"
                "        abort();\n"
                "    return (int)k_%s_pool[k_%s_off[r] + i];\n"
                "}\n\n", name, name, name, name, name, name);
            fprintf(g->print_stmts,
                "    write_key(\"%s\"); write_bool_list(id, tr_npc_defaults_%s_count, tr_npc_defaults_%s_at);\n",
                key, name, name);
        } else {
            const char *st = plen ? npc_int_store_type(pool, plen) : "int32_t";
            if (!plen) {
                fprintf(g->src_body, "static const %s k_%s_pool[1] = { 0 };\n\n", st, name);
            } else {
                snprintf(aname, sizeof(aname), "k_%s_pool", name);
                npc_emit_numbers_i64(g->src_body, st, aname, pool, plen, FMT_DEC);
            }
            snprintf(aname, sizeof(aname), "k_%s_off", name);
            npc_emit_numbers_u32(g->src_body, "uint32_t", aname, offs, g->n, FMT_UINT);
            snprintf(aname, sizeof(aname), "k_%s_cnt", name);
            npc_emit_numbers_u32(g->src_body, "uint32_t", aname, cnts, g->n, FMT_UINT);
            fprintf(g->acc_decls, "uint32_t tr_npc_defaults_%s_count(int32_t id);\n", name);
            fprintf(g->acc_decls, "int64_t tr_npc_defaults_%s_at(int32_t id, uint32_t i);\n", name);
            fprintf(g->acc_defs,
                "uint32_t tr_npc_defaults_%s_count(int32_t id)\n"
                "{\n"
                "    return k_%s_cnt[row_index(id)];\n"
                "}\n\n"
                "int64_t tr_npc_defaults_%s_at(int32_t id, uint32_t i)\n"
                "{\n"
                "    uint32_t r = row_index(id);\n"
                "    if (i >= k_%s_cnt[r])\n"
                "        abort();\n"
                "    return (int64_t)k_%s_pool[k_%s_off[r] + i];\n"
                "}\n\n", name, name, name, name, name, name);
            fprintf(g->print_stmts,
                "    write_key(\"%s\"); write_int_list(id, tr_npc_defaults_%s_count, tr_npc_defaults_%s_at);\n",
                key, name, name);
        }
        free(raw_pool);
    } else if (ek == NK_F32) {
        uint32_t *seqs[NPC_ROW_COUNT];
        for (size_t i = 0; i < g->n; i++) {
            const jval_t *arr = j_obj_get(g->rows[i], key);
            lens[i] = arr->u.arr.n;
            seqs[i] = lens[i] ? xmalloc(lens[i] * sizeof(uint32_t)) : NULL;
            for (size_t j = 0; j < lens[i]; j++) {
                seqs[i][j] = tg_parse_f32_bits(arr->u.arr.items[j]);
                npc_note_f32(g, seqs[i][j]);
            }
        }
        unsigned char *raw_pool = NULL;
        size_t plen = 0;
        intern_seq_bytes((const void *const *)seqs, lens, g->n, sizeof(uint32_t), &raw_pool, &plen, offs, cnts);
        uint32_t *pool = (uint32_t *)raw_pool;
        for (size_t i = 0; i < g->n; i++) free(seqs[i]);
        if (!plen) {
            fprintf(g->src_body, "static const uint32_t k_%s_pool[1] = { 0u };\n\n", name);
        } else {
            snprintf(aname, sizeof(aname), "k_%s_pool", name);
            npc_emit_numbers_u32(g->src_body, "uint32_t", aname, pool, plen, FMT_HEX32);
        }
        snprintf(aname, sizeof(aname), "k_%s_off", name);
        npc_emit_numbers_u32(g->src_body, "uint32_t", aname, offs, g->n, FMT_UINT);
        snprintf(aname, sizeof(aname), "k_%s_cnt", name);
        npc_emit_numbers_u32(g->src_body, "uint32_t", aname, cnts, g->n, FMT_UINT);
        fprintf(g->acc_decls, "uint32_t tr_npc_defaults_%s_count(int32_t id);\n", name);
        fprintf(g->acc_decls, "uint32_t tr_npc_defaults_%s_bits_at(int32_t id, uint32_t i);\n", name);
        fprintf(g->acc_decls, "float tr_npc_defaults_%s_at(int32_t id, uint32_t i);\n", name);
        fprintf(g->acc_defs,
            "uint32_t tr_npc_defaults_%s_count(int32_t id)\n"
            "{\n"
            "    return k_%s_cnt[row_index(id)];\n"
            "}\n\n"
            "uint32_t tr_npc_defaults_%s_bits_at(int32_t id, uint32_t i)\n"
            "{\n"
            "    uint32_t r = row_index(id);\n"
            "    if (i >= k_%s_cnt[r])\n"
            "        abort();\n"
            "    return k_%s_pool[k_%s_off[r] + i];\n"
            "}\n\n"
            "float tr_npc_defaults_%s_at(int32_t id, uint32_t i)\n"
            "{\n"
            "    return tr_npc_f32_from_bits(tr_npc_defaults_%s_bits_at(id, i));\n"
            "}\n\n", name, name, name, name, name, name, name, name);
        fprintf(g->print_stmts,
            "    write_key(\"%s\"); write_f32_list(id, tr_npc_defaults_%s_count, tr_npc_defaults_%s_bits_at);\n",
            key, name, name);
        free(raw_pool);
    } else if (ek == NK_VEC2) {
        typedef struct { uint32_t x, y; } v2_t;
        v2_t *seqs[NPC_ROW_COUNT];
        for (size_t i = 0; i < g->n; i++) {
            const jval_t *arr = j_obj_get(g->rows[i], key);
            lens[i] = arr->u.arr.n;
            seqs[i] = lens[i] ? xmalloc(lens[i] * sizeof(v2_t)) : NULL;
            for (size_t j = 0; j < lens[i]; j++) {
                seqs[i][j].x = tg_parse_f32_bits(j_obj_get(arr->u.arr.items[j], "x"));
                seqs[i][j].y = tg_parse_f32_bits(j_obj_get(arr->u.arr.items[j], "y"));
                npc_note_f32(g, seqs[i][j].x);
                npc_note_f32(g, seqs[i][j].y);
            }
        }
        unsigned char *raw_pool = NULL;
        size_t plen = 0;
        intern_seq_bytes((const void *const *)seqs, lens, g->n, sizeof(v2_t), &raw_pool, &plen, offs, cnts);
        v2_t *pool = (v2_t *)raw_pool;
        for (size_t i = 0; i < g->n; i++) free(seqs[i]);
        size_t pn = plen ? plen : 1;
        uint32_t *xs = xcalloc(pn, sizeof(uint32_t));
        uint32_t *ys = xcalloc(pn, sizeof(uint32_t));
        for (size_t i = 0; i < plen; i++) { xs[i] = pool[i].x; ys[i] = pool[i].y; }
        snprintf(aname, sizeof(aname), "k_%s_x", name);
        npc_emit_numbers_u32(g->src_body, "uint32_t", aname, xs, pn, FMT_HEX32);
        snprintf(aname, sizeof(aname), "k_%s_y", name);
        npc_emit_numbers_u32(g->src_body, "uint32_t", aname, ys, pn, FMT_HEX32);
        snprintf(aname, sizeof(aname), "k_%s_off", name);
        npc_emit_numbers_u32(g->src_body, "uint32_t", aname, offs, g->n, FMT_UINT);
        snprintf(aname, sizeof(aname), "k_%s_cnt", name);
        npc_emit_numbers_u32(g->src_body, "uint32_t", aname, cnts, g->n, FMT_UINT);
        free(xs); free(ys); free(raw_pool);
        fprintf(g->acc_decls, "uint32_t tr_npc_defaults_%s_count(int32_t id);\n", name);
        fprintf(g->acc_decls, "tr_npc_vec2_t tr_npc_defaults_%s_at(int32_t id, uint32_t i);\n", name);
        fprintf(g->acc_defs,
            "uint32_t tr_npc_defaults_%s_count(int32_t id)\n"
            "{\n"
            "    return k_%s_cnt[row_index(id)];\n"
            "}\n\n"
            "tr_npc_vec2_t tr_npc_defaults_%s_at(int32_t id, uint32_t i)\n"
            "{\n"
            "    uint32_t r = row_index(id);\n"
            "    uint32_t p;\n"
            "    tr_npc_vec2_t v;\n"
            "    if (i >= k_%s_cnt[r])\n"
            "        abort();\n"
            "    p = k_%s_off[r] + i;\n"
            "    v.x = tr_npc_f32_pack(k_%s_x[p]);\n"
            "    v.y = tr_npc_f32_pack(k_%s_y[p]);\n"
            "    return v;\n"
            "}\n\n", name, name, name, name, name, name, name);
        fprintf(g->print_stmts,
            "    write_key(\"%s\"); write_vec2_list(id, tr_npc_defaults_%s_count, tr_npc_defaults_%s_at);\n",
            key, name, name);
    } else {
        jdom_die("npc_defaults: unsupported list element kind");
    }
}

static void npc_emit_f32_lookup(npc_gen_t *g)
{
    qsort(g->f32_used.items, g->f32_used.n, sizeof(uint64_t), cmp_u64);
    uint32_t *b32 = xmalloc(g->f32_used.n * sizeof(uint32_t));
    uint32_t *o32 = xmalloc(g->f32_used.n * sizeof(uint32_t));
    for (size_t i = 0; i < g->f32_used.n; i++) {
        b32[i] = (uint32_t)g->f32_used.items[i];
        o32[i] = npc_strtab_add(&g->strtab, ftok_get(&g->f32_tok, g->f32_used.items[i]));
    }
    npc_emit_numbers_u32(g->src_body, "uint32_t", "k_f32_bits", b32, g->f32_used.n, FMT_HEX32);
    npc_emit_numbers_u32(g->src_body, "uint32_t", "k_f32_value_off", o32, g->f32_used.n, FMT_UINT);
    free(b32); free(o32);

    fputs(
        "const char *tr_npc_f32_dump_value(uint32_t bits)\n"
        "{\n"
        "    uint32_t lo = 0;\n"
        "    uint32_t hi = (uint32_t)(sizeof(k_f32_bits) / sizeof(k_f32_bits[0]));\n"
        "    while (lo < hi) {\n"
        "        uint32_t mid = lo + (hi - lo) / 2u;\n"
        "        if (k_f32_bits[mid] < bits)\n"
        "            lo = mid + 1u;\n"
        "        else\n"
        "            hi = mid;\n"
        "    }\n"
        "    if (lo >= (uint32_t)(sizeof(k_f32_bits) / sizeof(k_f32_bits[0])) || k_f32_bits[lo] != bits)\n"
        "        abort();\n"
        "    return k_str + k_f32_value_off[lo];\n"
        "}\n\n"
        "tr_npc_f32_t tr_npc_f32_pack(uint32_t bits)\n"
        "{\n"
        "    tr_npc_f32_t v;\n"
        "    v.bits = bits;\n"
        "    v.value = tr_npc_f32_dump_value(bits);\n"
        "    return v;\n"
        "}\n\n",
        g->src_body);

    qsort(g->f64_used.items, g->f64_used.n, sizeof(uint64_t), cmp_u64);
    uint32_t *o64 = xmalloc(g->f64_used.n * sizeof(uint32_t));
    for (size_t i = 0; i < g->f64_used.n; i++)
        o64[i] = npc_strtab_add(&g->strtab, ftok_get(&g->f64_tok, g->f64_used.items[i]));
    npc_emit_numbers_u64(g->src_body, "uint64_t", "k_f64_bits", g->f64_used.items, g->f64_used.n, FMT_HEX64);
    npc_emit_numbers_u32(g->src_body, "uint32_t", "k_f64_value_off", o64, g->f64_used.n, FMT_UINT);
    free(o64);

    fputs(
        "const char *tr_npc_f64_dump_value(uint64_t bits)\n"
        "{\n"
        "    uint32_t lo = 0;\n"
        "    uint32_t hi = (uint32_t)(sizeof(k_f64_bits) / sizeof(k_f64_bits[0]));\n"
        "    while (lo < hi) {\n"
        "        uint32_t mid = lo + (hi - lo) / 2u;\n"
        "        if (k_f64_bits[mid] < bits)\n"
        "            lo = mid + 1u;\n"
        "        else\n"
        "            hi = mid;\n"
        "    }\n"
        "    if (lo >= (uint32_t)(sizeof(k_f64_bits) / sizeof(k_f64_bits[0])) || k_f64_bits[lo] != bits)\n"
        "        abort();\n"
        "    return k_str + k_f64_value_off[lo];\n"
        "}\n\n",
        g->src_body);
}

static int cmd_npc_defaults(int argc, char **argv)
{
    const char *dump_path = NULL;
    const char *man_path = NULL;
    const char *out_c = NULL;
    const char *out_h = NULL;
    const char *out_dump = NULL;

    for (int i = 0; i < argc; i++) {
        if (strcmp(argv[i], "--dump") == 0 && i + 1 < argc) dump_path = argv[++i];
        else if (strcmp(argv[i], "--manifest") == 0 && i + 1 < argc) man_path = argv[++i];
        else if ((strcmp(argv[i], "--out-c") == 0 || strcmp(argv[i], "--src") == 0) && i + 1 < argc) out_c = argv[++i];
        else if ((strcmp(argv[i], "--out-h") == 0 || strcmp(argv[i], "--hdr") == 0) && i + 1 < argc) out_h = argv[++i];
        else if ((strcmp(argv[i], "--out-dump") == 0 || strcmp(argv[i], "--dump-c") == 0) && i + 1 < argc) out_dump = argv[++i];
        else {
            fprintf(stderr, "FAIL gen_npc_defaults: unknown argument %s\n", argv[i]);
            return 2;
        }
    }
    if (!dump_path || !man_path || !out_c || !out_h) {
        fprintf(stderr, "usage: gen_shops_npc npc-defaults --dump PATH --manifest PATH --out-c PATH --out-h PATH [--out-dump PATH]\n");
        return 2;
    }

    jarena_t arena = {0};
    size_t raw_len = 0;
    char *raw = tg_read_file(dump_path, &raw_len);
    char sha[65];
    tg_sha256_hex(raw, raw_len, sha);

    npc_gen_t g;
    memset(&g, 0, sizeof(g));
    npc_strtab_init(&g.strtab);
    scan_float_tokens(raw, raw_len, &g.f32_tok, &g.f64_tok);

    /* Parse JSONL rows */
    size_t cap = 1024, nrows = 0;
    jval_t **rows = xmalloc(cap * sizeof(jval_t *));
    for (char *p = raw; *p; ) {
        char *nl = strchr(p, '\n');
        if (nl) *nl = 0;
        if (*p == '\r' || *p == 0) {
            if (!nl) break;
            jdom_die("empty dump line");
        }
        jval_t *r = j_parse(&arena, p);
        if (r->type != J_OBJ) jdom_die("expected json object row");
        if (nrows == cap) {
            cap *= 2;
            rows = xrealloc(rows, cap * sizeof(jval_t *));
        }
        rows[nrows++] = r;
        if (!nl) break;
        p = nl + 1;
    }
    free(raw);

    tg_check_manifest(&arena, man_path, "npc_defaults", sha, nrows);
    if (nrows != NPC_ROW_COUNT) jdom_die("npc_defaults row count mismatch");
    for (size_t i = 0; i < nrows; i++) {
        if (j_obj_get(rows[i], "id")->u.i != NPC_ID_MIN + (int64_t)i)
            jdom_die("npc_defaults ids not contiguous");
    }

    g.rows = rows;
    g.n = nrows;

    size_t nkeys = rows[0]->u.obj.n;
    const char **keys = xmalloc(nkeys * sizeof(const char *));
    npc_kind_t *kinds = xcalloc(nkeys, sizeof(npc_kind_t));
    for (size_t k = 0; k < nkeys; k++) keys[k] = rows[0]->u.obj.kvs[k].key;
    for (size_t i = 1; i < nrows; i++) {
        if (rows[i]->u.obj.n != nkeys) jdom_die("npc_defaults row key count differs");
    }
    for (size_t k = 0; k < nkeys; k++) {
        npc_kind_t kd = NK_NONE;
        for (size_t i = 0; i < nrows; i++) {
            const jval_t *v = j_obj_get(rows[i], keys[k]);
            if (!v) jdom_die("npc_defaults row missing key");
            npc_kind_t ck = npc_classify_top(v);
            kd = (kd == NK_NONE) ? ck : npc_merge_kind(kd, ck);
        }
        kinds[k] = kd;
    }

    char *body_buf = NULL, *decls_buf = NULL, *defs_buf = NULL, *print_buf = NULL;
    size_t body_len = 0, decls_len = 0, defs_len = 0, print_len = 0;
    g.src_body = open_memstream(&body_buf, &body_len);
    g.acc_decls = open_memstream(&decls_buf, &decls_len);
    g.acc_defs = open_memstream(&defs_buf, &defs_len);
    g.print_stmts = open_memstream(&print_buf, &print_len);

    /* Index helpers */
    fputs(
        "static uint32_t row_index(int32_t id)\n"
        "{\n"
        "    int idx = tr_npc_defaults_index(id);\n"
        "    if (idx < 0)\n"
        "        abort();\n"
        "    return (uint32_t)idx;\n"
        "}\n\n"
        "uint32_t tr_npc_defaults_row_count(void)\n"
        "{\n"
        "    return (uint32_t)TR_NPC_DEFAULTS_ROW_COUNT;\n"
        "}\n\n"
        "int32_t tr_npc_defaults_id_min(void)\n"
        "{\n"
        "    return TR_NPC_DEFAULTS_ID_MIN;\n"
        "}\n\n"
        "int32_t tr_npc_defaults_id_max(void)\n"
        "{\n"
        "    return TR_NPC_DEFAULTS_ID_MAX;\n"
        "}\n\n"
        "const char *tr_npc_defaults_dump_sha256(void)\n"
        "{\n"
        "    return TR_NPC_DEFAULTS_DUMP_SHA256;\n"
        "}\n\n"
        "int tr_npc_defaults_index(int32_t id)\n"
        "{\n"
        "    int32_t idx = id - (int32_t)TR_NPC_DEFAULTS_ID_MIN;\n"
        "    if (idx < 0 || idx >= (int32_t)TR_NPC_DEFAULTS_ROW_COUNT)\n"
        "        return -1;\n"
        "    return (int)idx;\n"
        "}\n\n"
        "int32_t tr_npc_defaults_id_at(uint32_t index)\n"
        "{\n"
        "    if (index >= (uint32_t)TR_NPC_DEFAULTS_ROW_COUNT)\n"
        "        abort();\n"
        "    return (int32_t)index + (int32_t)TR_NPC_DEFAULTS_ID_MIN;\n"
        "}\n\n"
        "float tr_npc_f32_from_bits(uint32_t bits)\n"
        "{\n"
        "    float f;\n"
        "    memcpy(&f, &bits, sizeof(f));\n"
        "    return f;\n"
        "}\n\n"
        "double tr_npc_f64_from_bits(uint64_t bits)\n"
        "{\n"
        "    double d;\n"
        "    memcpy(&d, &bits, sizeof(d));\n"
        "    return d;\n"
        "}\n\n",
        g.src_body);

    for (size_t k = 0; k < nkeys; k++) {
        char *name = npc_c_ident(keys[k]);
        switch (kinds[k]) {
            case NK_NULL: npc_emit_null_only(&g, keys[k], name); break;
            case NK_BOOL: npc_emit_scalar_bool(&g, keys[k], name); break;
            case NK_INT: npc_emit_scalar_int(&g, keys[k], name); break;
            case NK_F32: npc_emit_scalar_f32(&g, keys[k], name); break;
            case NK_F64: npc_emit_scalar_f64(&g, keys[k], name); break;
            case NK_STR: npc_emit_scalar_str(&g, keys[k], name); break;
            case NK_SOUND:
            case NK_SOUND_OPT: npc_emit_sound(&g, keys[k], name); break;
            case NK_COLOR: npc_emit_color(&g, keys[k], name); break;
            case NK_RECT: npc_emit_rect(&g, keys[k], name); break;
            case NK_VEC2: npc_emit_vec2(&g, keys[k], name); break;
            case NK_MULTF32: npc_emit_multf32(&g, keys[k], name); break;
            case NK_GLOBALS:
            case NK_GLOBALS_OPT: npc_emit_globals(&g, keys[k], name); break;
            case NK_ENTITY_SOURCE: npc_emit_entity_source(&g, keys[k], name); break;
            case NK_LIST: npc_emit_list(&g, keys[k], name); break;
            default: jdom_die("npc_defaults: unhandled kind");
        }
        free(name);
    }

    npc_emit_f32_lookup(&g);
    fclose(g.src_body);
    fclose(g.acc_decls);
    fclose(g.acc_defs);
    fclose(g.print_stmts);

    /* ---- Assemble header ---- */
    char *hbuf = NULL;
    size_t hlen = 0;
    FILE *hf = open_memstream(&hbuf, &hlen);
    fprintf(hf,
        "/* Generated by hellstone/tools/tables/gen_npc_defaults.py. Do not edit. */\n"
        "\n"
        "#ifndef TERRARIA_TABLES_NPC_DEFAULTS_H\n"
        "#define TERRARIA_TABLES_NPC_DEFAULTS_H\n"
        "\n"
        "#include <stddef.h>\n"
        "#include <stdint.h>\n"
        "\n"
        "enum {\n"
        "    TR_NPC_DEFAULTS_ID_MIN = (%d),\n"
        "    TR_NPC_DEFAULTS_ID_MAX = (%d),\n"
        "    TR_NPC_DEFAULTS_ROW_COUNT = %d,\n"
        "    TR_NPC_DEFAULTS_INDEX_BIAS = %d\n"
        "};\n"
        "\n"
        "#define TR_NPC_DEFAULTS_DUMP_SHA256 \\\n"
        "    \"%s\"\n"
        "\n"
        "typedef struct {\n"
        "    uint32_t bits;\n"
        "    const char *value;\n"
        "} tr_npc_f32_t;\n"
        "\n"
        "typedef struct {\n"
        "    uint64_t bits;\n"
        "    const char *value;\n"
        "} tr_npc_f64_t;\n"
        "\n"
        "typedef struct {\n"
        "    tr_npc_f32_t x;\n"
        "    tr_npc_f32_t y;\n"
        "} tr_npc_vec2_t;\n"
        "\n"
        "typedef struct {\n"
        "    int64_t a;\n"
        "    int64_t b;\n"
        "    int64_t g;\n"
        "    int64_t packed;\n"
        "    int64_t r;\n"
        "} tr_npc_color_t;\n"
        "\n"
        "typedef struct {\n"
        "    int64_t height;\n"
        "    int64_t width;\n"
        "    int64_t x;\n"
        "    int64_t y;\n"
        "} tr_npc_rect_t;\n"
        "\n"
        "typedef struct {\n"
        "    tr_npc_f32_t value;\n"
        "} tr_npc_multf32_t;\n"
        "\n"
        "typedef struct {\n"
        "    int is_null;\n"
        "    const char *clr_type;\n"
        "} tr_npc_globals_t;\n"
        "\n"
        "typedef struct {\n"
        "    const char *clr_type;\n"
        "    const char *context;\n"
        "} tr_npc_entity_source_t;\n"
        "\n"
        "typedef struct {\n"
        "    int is_null;\n"
        "    const char *identifier;\n"
        "    int is_looped;\n"
        "    int limits_are_per_variant;\n"
        "    int64_t max_instances;\n"
        "    int64_t pause_behavior;\n"
        "    tr_npc_f32_t pitch;\n"
        "    tr_npc_f32_t pitch_variance;\n"
        "    int play_only_if_focused;\n"
        "    int64_t reroll_attempts;\n"
        "    int64_t sound_limit_behavior;\n"
        "    const char *sound_path;\n"
        "    int64_t type;\n"
        "    int variants_is_null;\n"
        "    uint32_t variants_count;\n"
        "    const int32_t *variants;\n"
        "    int variants_weights_is_null;\n"
        "    uint32_t variants_weights_count;\n"
        "    const uint32_t *variants_weights_bits;\n"
        "    tr_npc_f32_t volume;\n"
        "} tr_npc_sound_style_t;\n"
        "\n"
        "uint32_t tr_npc_defaults_row_count(void);\n"
        "int32_t tr_npc_defaults_id_min(void);\n"
        "int32_t tr_npc_defaults_id_max(void);\n"
        "const char *tr_npc_defaults_dump_sha256(void);\n"
        "int tr_npc_defaults_index(int32_t id);\n"
        "int32_t tr_npc_defaults_id_at(uint32_t index);\n"
        "float tr_npc_f32_from_bits(uint32_t bits);\n"
        "double tr_npc_f64_from_bits(uint64_t bits);\n"
        "const char *tr_npc_f32_dump_value(uint32_t bits);\n"
        "const char *tr_npc_f64_dump_value(uint64_t bits);\n"
        "tr_npc_f32_t tr_npc_f32_pack(uint32_t bits);\n"
        "\n",
        NPC_ID_MIN, NPC_ID_MAX, NPC_ROW_COUNT, NPC_INDEX_BIAS, sha);
    fwrite(decls_buf, 1, decls_len, hf);
    fputs("\n#endif\n", hf);
    fclose(hf);

    /* ---- Assemble source ---- */
    char *cbuf = NULL;
    size_t clen = 0;
    FILE *cf = open_memstream(&cbuf, &clen);
    fputs(
        "/* Generated by hellstone/tools/tables/gen_npc_defaults.py. Do not edit. */\n"
        "\n"
        "#include \"terraria/tables/npc_defaults.h\"\n"
        "\n"
        "#include <stdlib.h>\n"
        "#include <string.h>\n"
        "\n",
        cf);
    npc_strtab_emit(&g.strtab, cf, "k_str");
    fwrite(body_buf, 1, body_len, cf);
    /* defs_buf ends with "\n\n"; python "\n".join(self.src) ends with single "\n" after "}" */
    if (defs_len > 0 && defs_buf[defs_len - 1] == '\n') defs_len--;
    fwrite(defs_buf, 1, defs_len, cf);
    fclose(cf);

    tg_write_if_changed(out_h, hbuf, hlen);
    tg_write_if_changed(out_c, cbuf, clen);

    size_t dlen = 0;
    if (out_dump) {
        char *dbuf = NULL;
        FILE *df = open_memstream(&dbuf, &dlen);
        fputs(
            "/* Generated by hellstone/tools/tables/gen_npc_defaults.py. Do not edit. */\n"
            "/* Prints one JSON object per NPC defaults row using public accessors. */\n"
            "\n"
            "#include \"terraria/tables/npc_defaults.h\"\n"
            "\n"
            "#include <stdio.h>\n"
            "#include <stdint.h>\n"
            "\n"
            "static int g_first;\n"
            "\n"
            "static void write_key(const char *key)\n"
            "{\n"
            "    if (!g_first)\n"
            "        fputc(',', stdout);\n"
            "    g_first = 0;\n"
            "    fputc('\"', stdout);\n"
            "    fputs(key, stdout);\n"
            "    fputs(\"\\\":\", stdout);\n"
            "}\n"
            "\n"
            "static void write_json_string(const char *s)\n"
            "{\n"
            "    const unsigned char *p;\n"
            "    if (s == NULL) {\n"
            "        fputs(\"null\", stdout);\n"
            "        return;\n"
            "    }\n"
            "    fputc('\"', stdout);\n"
            "    p = (const unsigned char *)s;\n"
            "    for (; *p != 0; p++) {\n"
            "        unsigned char c = *p;\n"
            "        if (c == '\"' || c == '\\\\') {\n"
            "            fputc('\\\\', stdout);\n"
            "            fputc((int)c, stdout);\n"
            "        } else if (c == '\\n') {\n"
            "            fputs(\"\\\\n\", stdout);\n"
            "        } else if (c == '\\r') {\n"
            "            fputs(\"\\\\r\", stdout);\n"
            "        } else if (c == '\\t') {\n"
            "            fputs(\"\\\\t\", stdout);\n"
            "        } else if (c < 0x20u) {\n"
            "            fprintf(stdout, \"\\\\u%04x\", (unsigned)c);\n"
            "        } else {\n"
            "            fputc((int)c, stdout);\n"
            "        }\n"
            "    }\n"
            "    fputc('\"', stdout);\n"
            "}\n"
            "\n"
            "static void write_f32_bits(uint32_t bits)\n"
            "{\n"
            "    fprintf(stdout, \"{\\\"bits\\\":\\\"%08x\\\",\\\"value\\\":%s}\", (unsigned)bits,\n"
            "            tr_npc_f32_dump_value(bits));\n"
            "}\n"
            "\n"
            "static void write_f64_bits(uint64_t bits)\n"
            "{\n"
            "    fprintf(stdout, \"{\\\"bits\\\":\\\"%016llx\\\",\\\"value\\\":%s}\",\n"
            "            (unsigned long long)bits, tr_npc_f64_dump_value(bits));\n"
            "}\n"
            "\n"
            "static void write_f32(tr_npc_f32_t v)\n"
            "{\n"
            "    write_f32_bits(v.bits);\n"
            "}\n"
            "\n"
            "static void write_vec2(tr_npc_vec2_t v)\n"
            "{\n"
            "    fputs(\"{\\\"x\\\":\", stdout);\n"
            "    write_f32(v.x);\n"
            "    fputs(\",\\\"y\\\":\", stdout);\n"
            "    write_f32(v.y);\n"
            "    fputc('}', stdout);\n"
            "}\n"
            "\n"
            "static void write_color(tr_npc_color_t c)\n"
            "{\n"
            "    fprintf(stdout,\n"
            "            \"{\\\"a\\\":%lld,\\\"b\\\":%lld,\\\"g\\\":%lld,\\\"packed\\\":%lld,\\\"r\\\":%lld}\",\n"
            "            (long long)c.a, (long long)c.b, (long long)c.g, (long long)c.packed,\n"
            "            (long long)c.r);\n"
            "}\n"
            "\n"
            "static void write_rect(tr_npc_rect_t r)\n"
            "{\n"
            "    fprintf(stdout,\n"
            "            \"{\\\"height\\\":%lld,\\\"width\\\":%lld,\\\"x\\\":%lld,\\\"y\\\":%lld}\",\n"
            "            (long long)r.height, (long long)r.width, (long long)r.x, (long long)r.y);\n"
            "}\n"
            "\n"
            "static void write_multf32(tr_npc_multf32_t m)\n"
            "{\n"
            "    fputs(\"{\\\"value\\\":\", stdout);\n"
            "    write_f32(m.value);\n"
            "    fputc('}', stdout);\n"
            "}\n"
            "\n"
            "static void write_globals(tr_npc_globals_t g)\n"
            "{\n"
            "    if (g.is_null) {\n"
            "        fputs(\"null\", stdout);\n"
            "        return;\n"
            "    }\n"
            "    fputs(\"{\\\"clr_type\\\":\", stdout);\n"
            "    write_json_string(g.clr_type);\n"
            "    fputc('}', stdout);\n"
            "}\n"
            "\n"
            "static void write_entity_source(tr_npc_entity_source_t e)\n"
            "{\n"
            "    fputs(\"{\\\"clr_type\\\":\", stdout);\n"
            "    write_json_string(e.clr_type);\n"
            "    fputs(\",\\\"context\\\":\", stdout);\n"
            "    write_json_string(e.context);\n"
            "    fputc('}', stdout);\n"
            "}\n"
            "\n"
            "static void write_sound(tr_npc_sound_style_t s)\n"
            "{\n"
            "    uint32_t i;\n"
            "    if (s.is_null) {\n"
            "        fputs(\"null\", stdout);\n"
            "        return;\n"
            "    }\n"
            "    fputs(\"{\\\"identifier\\\":\", stdout);\n"
            "    write_json_string(s.identifier);\n"
            "    fprintf(stdout, \",\\\"is_looped\\\":%s\", s.is_looped ? \"true\" : \"false\");\n"
            "    fprintf(stdout, \",\\\"limits_are_per_variant\\\":%s\",\n"
            "            s.limits_are_per_variant ? \"true\" : \"false\");\n"
            "    fprintf(stdout, \",\\\"max_instances\\\":%lld\", (long long)s.max_instances);\n"
            "    fprintf(stdout, \",\\\"pause_behavior\\\":%lld\", (long long)s.pause_behavior);\n"
            "    fputs(\",\\\"pitch\\\":\", stdout);\n"
            "    write_f32(s.pitch);\n"
            "    fputs(\",\\\"pitch_variance\\\":\", stdout);\n"
            "    write_f32(s.pitch_variance);\n"
            "    fprintf(stdout, \",\\\"play_only_if_focused\\\":%s\",\n"
            "            s.play_only_if_focused ? \"true\" : \"false\");\n"
            "    fprintf(stdout, \",\\\"reroll_attempts\\\":%lld\", (long long)s.reroll_attempts);\n"
            "    fprintf(stdout, \",\\\"sound_limit_behavior\\\":%lld\", (long long)s.sound_limit_behavior);\n"
            "    fputs(\",\\\"sound_path\\\":\", stdout);\n"
            "    write_json_string(s.sound_path);\n"
            "    fprintf(stdout, \",\\\"type\\\":%lld\", (long long)s.type);\n"
            "    fputs(\",\\\"variants\\\":\", stdout);\n"
            "    if (s.variants_is_null)\n"
            "        fputs(\"null\", stdout);\n"
            "    else {\n"
            "        fputc('[', stdout);\n"
            "        for (i = 0; i < s.variants_count; i++) {\n"
            "            if (i)\n"
            "                fputc(',', stdout);\n"
            "            fprintf(stdout, \"%lld\", (long long)s.variants[i]);\n"
            "        }\n"
            "        fputc(']', stdout);\n"
            "    }\n"
            "    fputs(\",\\\"variants_weights\\\":\", stdout);\n"
            "    if (s.variants_weights_is_null)\n"
            "        fputs(\"null\", stdout);\n"
            "    else {\n"
            "        fputc('[', stdout);\n"
            "        for (i = 0; i < s.variants_weights_count; i++) {\n"
            "            if (i)\n"
            "                fputc(',', stdout);\n"
            "            write_f32_bits(s.variants_weights_bits[i]);\n"
            "        }\n"
            "        fputc(']', stdout);\n"
            "    }\n"
            "    fputs(\",\\\"volume\\\":\", stdout);\n"
            "    write_f32(s.volume);\n"
            "    fputc('}', stdout);\n"
            "}\n"
            "\n"
            "typedef uint32_t (*tr_npc_count_fn)(int32_t id);\n"
            "typedef int (*tr_npc_bool_at_fn)(int32_t id, uint32_t i);\n"
            "typedef int64_t (*tr_npc_int_at_fn)(int32_t id, uint32_t i);\n"
            "typedef uint32_t (*tr_npc_f32_at_fn)(int32_t id, uint32_t i);\n"
            "typedef tr_npc_vec2_t (*tr_npc_vec2_at_fn)(int32_t id, uint32_t i);\n"
            "\n"
            "static void write_bool_list(int32_t id, tr_npc_count_fn count_fn, tr_npc_bool_at_fn at_fn)\n"
            "{\n"
            "    uint32_t n = count_fn(id);\n"
            "    uint32_t i;\n"
            "    fputc('[', stdout);\n"
            "    for (i = 0; i < n; i++) {\n"
            "        if (i)\n"
            "            fputc(',', stdout);\n"
            "        fputs(at_fn(id, i) ? \"true\" : \"false\", stdout);\n"
            "    }\n"
            "    fputc(']', stdout);\n"
            "}\n"
            "\n"
            "static void write_int_list(int32_t id, tr_npc_count_fn count_fn, tr_npc_int_at_fn at_fn)\n"
            "{\n"
            "    uint32_t n = count_fn(id);\n"
            "    uint32_t i;\n"
            "    fputc('[', stdout);\n"
            "    for (i = 0; i < n; i++) {\n"
            "        if (i)\n"
            "            fputc(',', stdout);\n"
            "        fprintf(stdout, \"%lld\", (long long)at_fn(id, i));\n"
            "    }\n"
            "    fputc(']', stdout);\n"
            "}\n"
            "\n"
            "static void write_f32_list(int32_t id, tr_npc_count_fn count_fn, tr_npc_f32_at_fn at_fn)\n"
            "{\n"
            "    uint32_t n = count_fn(id);\n"
            "    uint32_t i;\n"
            "    fputc('[', stdout);\n"
            "    for (i = 0; i < n; i++) {\n"
            "        if (i)\n"
            "            fputc(',', stdout);\n"
            "        write_f32_bits(at_fn(id, i));\n"
            "    }\n"
            "    fputc(']', stdout);\n"
            "}\n"
            "\n"
            "static void write_vec2_list(int32_t id, tr_npc_count_fn count_fn, tr_npc_vec2_at_fn at_fn)\n"
            "{\n"
            "    uint32_t n = count_fn(id);\n"
            "    uint32_t i;\n"
            "    fputc('[', stdout);\n"
            "    for (i = 0; i < n; i++) {\n"
            "        if (i)\n"
            "            fputc(',', stdout);\n"
            "        write_vec2(at_fn(id, i));\n"
            "    }\n"
            "    fputc(']', stdout);\n"
            "}\n"
            "\n"
            "static void print_row(int32_t id)\n"
            "{\n"
            "    g_first = 1;\n"
            "    fputc('{', stdout);\n",
            df);
        fwrite(print_buf, 1, print_len, df);
        fputs(
            "    fputc('}', stdout);\n"
            "}\n"
            "\n"
            "int main(void)\n"
            "{\n"
            "    uint32_t i;\n"
            "    uint32_t n = tr_npc_defaults_row_count();\n"
            "    if (n != (uint32_t)TR_NPC_DEFAULTS_ROW_COUNT)\n"
            "        return 1;\n"
            "    for (i = 0; i < n; i++) {\n"
            "        print_row(tr_npc_defaults_id_at(i));\n"
            "        fputc('\\n', stdout);\n"
            "    }\n"
            "    return 0;\n"
            "}\n",
            df);
        fclose(df);
        tg_write_if_changed(out_dump, dbuf, dlen);
        free(dbuf);
    }

    fprintf(stderr, "PASS gen_npc_defaults rows=%zu sha256=%s src=%zu hdr=%zu dump_c=%zu skipped=0\n",
            nrows, sha, clen, hlen, dlen);

    free(hbuf); free(cbuf);
    free(body_buf); free(decls_buf); free(defs_buf); free(print_buf);
    free(g.strtab.buf); free(g.strtab.offs); free(g.strtab.ht);
    free(g.f32_used.items); free(g.f32_used.ht);
    free(g.f64_used.items); free(g.f64_used.ht);
    ftok_free(&g.f32_tok);
    ftok_free(&g.f64_tok);
    free(keys); free(kinds); free(rows);
    jarena_free(&arena);
    return 0;
}

int main(int argc, char **argv)
{
    (void)tg_snake;
    (void)tg_choose_int_ctype;
    (void)tg_pack_bits;
    (void)tg_emit_i64_array;
    (void)tg_emit_u8_array;
    (void)tg_emit_u32_hex_array;
    (void)tg_emit_u64_hex_array;
    if (argc < 2) {
        fprintf(stderr, "usage: gen_shops_npc <shops|npc-defaults> ...\n");
        return 2;
    }
    if (strcmp(argv[1], "shops") == 0) return cmd_shops(argc - 2, argv + 2);
    if (strcmp(argv[1], "npc-defaults") == 0) return cmd_npc_defaults(argc - 2, argv + 2);
    fprintf(stderr, "gen_shops_npc: unknown command %s\n", argv[1]);
    return 2;
}
