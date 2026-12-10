/* gen_world_tables.c: Standalone C11 port of gen_recipes.py, gen_main_static.py,
 * and gen_npc_drops.py. Produces byte-identical outputs to the Python scripts.
 *
 * Subcommands:
 *   recipes     --dump PATH --manifest PATH --out-c PATH --out-h PATH
 *   main-static --dump PATH --manifest PATH --out-c PATH --out-h PATH --out-dump PATH
 *   npc-drops   --dump PATH --manifest PATH --out-c PATH --out-h PATH
 */
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif

#include "tg_util.h"
#include <inttypes.h>
#include <limits.h>

/* ==== Shared helpers ==== */

static void *xmalloc(size_t n)
{
    void *p = malloc(n ? n : 1);
    if (!p) jdom_die("out of memory");
    return p;
}

static void *xcalloc(size_t cnt, size_t sz)
{
    void *p = calloc(cnt ? cnt : 1, sz ? sz : 1);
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
    uint64_t h = UINT64_C(14695981039346656037);
    for (size_t i = 0; i < len; i++) {
        h ^= (uint64_t)p[i];
        h *= UINT64_C(1099511628211);
    }
    return h;
}

/* Insertion-order string intern table with open-addressing hash index. */
typedef struct {
    char **order;
    size_t *lens;
    size_t n;
    size_t cap;
    /* Hash table: slot holds (id + 1), 0 = empty */
    uint32_t *ht;
    size_t hcap;
} strtab_t;

static void strtab_init(strtab_t *st)
{
    memset(st, 0, sizeof(*st));
}

static void strtab_free(strtab_t *st)
{
    for (size_t i = 0; i < st->n; i++) free(st->order[i]);
    free(st->order);
    free(st->lens);
    free(st->ht);
    memset(st, 0, sizeof(*st));
}

static void strtab_rehash(strtab_t *st, size_t new_hcap)
{
    uint32_t *ht = xcalloc(new_hcap, sizeof(uint32_t));
    size_t mask = new_hcap - 1;
    for (size_t i = 0; i < st->n; i++) {
        size_t pos = (size_t)(fnv1a_bytes(st->order[i], st->lens[i]) & mask);
        while (ht[pos] != 0) pos = (pos + 1) & mask;
        ht[pos] = (uint32_t)(i + 1);
    }
    free(st->ht);
    st->ht = ht;
    st->hcap = new_hcap;
}

static uint32_t strtab_add_len(strtab_t *st, const char *s, size_t len)
{
    if (st->hcap == 0 || (st->n + 1) * 10 >= st->hcap * 7) {
        size_t nh = st->hcap ? st->hcap * 2 : 256;
        strtab_rehash(st, nh);
    }
    size_t mask = st->hcap - 1;
    size_t pos = (size_t)(fnv1a_bytes(s, len) & mask);
    while (st->ht[pos] != 0) {
        uint32_t id = st->ht[pos] - 1;
        if (st->lens[id] == len && memcmp(st->order[id], s, len) == 0)
            return id;
        pos = (pos + 1) & mask;
    }
    if (st->n == st->cap) {
        st->cap = st->cap ? st->cap * 2 : 128;
        st->order = xrealloc(st->order, st->cap * sizeof(char *));
        st->lens = xrealloc(st->lens, st->cap * sizeof(size_t));
    }
    uint32_t id = (uint32_t)st->n++;
    char *copy = xmalloc(len + 1);
    memcpy(copy, s, len);
    copy[len] = 0;
    st->order[id] = copy;
    st->lens[id] = len;
    st->ht[pos] = id + 1;
    return id;
}

static uint32_t strtab_add(strtab_t *st, const char *s)
{
    return strtab_add_len(st, s, strlen(s));
}

static void strtab_build_blob(const strtab_t *st, int check_nul,
                              uint8_t **out_blob, size_t *out_blob_len,
                              uint32_t **out_offs, size_t *out_noff)
{
    if (st->n == 0) {
        uint8_t *blob = xcalloc(1, 1);
        uint32_t *offs = xcalloc(1, sizeof(uint32_t));
        *out_blob = blob;
        *out_blob_len = 1;
        *out_offs = offs;
        *out_noff = 1;
        return;
    }
    size_t total = 0;
    for (size_t i = 0; i < st->n; i++) {
        if (check_nul && memchr(st->order[i], 0, st->lens[i]) != NULL)
            jdom_die("string contains NUL");
        total += st->lens[i] + 1;
    }
    uint8_t *blob = xmalloc(total);
    uint32_t *offs = xmalloc(st->n * sizeof(uint32_t));
    size_t w = 0;
    for (size_t i = 0; i < st->n; i++) {
        offs[i] = (uint32_t)w;
        memcpy(blob + w, st->order[i], st->lens[i]);
        w += st->lens[i];
        blob[w++] = 0;
    }
    *out_blob = blob;
    *out_blob_len = total;
    *out_offs = offs;
    *out_noff = st->n;
}

static void emit_c_escaped_blob(FILE *f, const uint8_t *data, size_t n)
{
    size_t i = 0;
    int first = 1;
    while (i < n) {
        if (!first) fputc('\n', f);
        first = 0;
        fputs("    \"", f);
        while (i < n) {
            uint8_t b = data[i++];
            if (b == 0) break;
            if (b == '"' || b == '\\') {
                fputc('\\', f);
                fputc((char)b, f);
            } else if (b >= 32 && b <= 126 && b != 0x3F) {
                fputc((char)b, f);
            } else {
                fprintf(f, "\\x%02x", (unsigned)b);
            }
        }
        fputs("\\0\"", f);
    }
    if (first) {
        fputs("    \"\\0\"", f);
    }
}

static void emit_i64_arr(FILE *f, const char *ctype, const char *name,
                         const int64_t *vals, size_t n, int per_line)
{
    if (n == 0) {
        fprintf(f, "static const %s %s[1] = {0};\n", ctype, name);
        return;
    }
    fprintf(f, "static const %s %s[%zu] = {\n", ctype, name, n);
    for (size_t i = 0; i < n; i += (size_t)per_line) {
        fputs("    ", f);
        for (size_t j = 0; j < (size_t)per_line && i + j < n; j++) {
            if (j) fputc(',', f);
            fprintf(f, "%" PRId64, vals[i + j]);
        }
        fputs(",\n", f);
    }
    fputs("};\n", f);
}

static void emit_u64_arr(FILE *f, const char *ctype, const char *name,
                         const uint64_t *vals, size_t n, int per_line)
{
    if (n == 0) {
        fprintf(f, "static const %s %s[1] = {0};\n", ctype, name);
        return;
    }
    fprintf(f, "static const %s %s[%zu] = {\n", ctype, name, n);
    for (size_t i = 0; i < n; i += (size_t)per_line) {
        fputs("    ", f);
        for (size_t j = 0; j < (size_t)per_line && i + j < n; j++) {
            if (j) fputc(',', f);
            fprintf(f, "%" PRIu64, vals[i + j]);
        }
        fputs(",\n", f);
    }
    fputs("};\n", f);
}

static void emit_u32_arr(FILE *f, const char *ctype, const char *name,
                         const uint32_t *vals, size_t n, int per_line)
{
    if (n == 0) {
        fprintf(f, "static const %s %s[1] = {0};\n", ctype, name);
        return;
    }
    fprintf(f, "static const %s %s[%zu] = {\n", ctype, name, n);
    for (size_t i = 0; i < n; i += (size_t)per_line) {
        fputs("    ", f);
        for (size_t j = 0; j < (size_t)per_line && i + j < n; j++) {
            if (j) fputc(',', f);
            fprintf(f, "%" PRIu32, vals[i + j]);
        }
        fputs(",\n", f);
    }
    fputs("};\n", f);
}

static void emit_i32_arr(FILE *f, const char *ctype, const char *name,
                         const int32_t *vals, size_t n, int per_line)
{
    if (n == 0) {
        fprintf(f, "static const %s %s[1] = {0};\n", ctype, name);
        return;
    }
    fprintf(f, "static const %s %s[%zu] = {\n", ctype, name, n);
    for (size_t i = 0; i < n; i += (size_t)per_line) {
        fputs("    ", f);
        for (size_t j = 0; j < (size_t)per_line && i + j < n; j++) {
            if (j) fputc(',', f);
            fprintf(f, "%" PRId32, vals[i + j]);
        }
        fputs(",\n", f);
    }
    fputs("};\n", f);
}

static void emit_i16_arr(FILE *f, const char *ctype, const char *name,
                         const int16_t *vals, size_t n, int per_line)
{
    if (n == 0) {
        fprintf(f, "static const %s %s[1] = {0};\n", ctype, name);
        return;
    }
    fprintf(f, "static const %s %s[%zu] = {\n", ctype, name, n);
    for (size_t i = 0; i < n; i += (size_t)per_line) {
        fputs("    ", f);
        for (size_t j = 0; j < (size_t)per_line && i + j < n; j++) {
            if (j) fputc(',', f);
            fprintf(f, "%d", (int)vals[i + j]);
        }
        fputs(",\n", f);
    }
    fputs("};\n", f);
}

static void emit_u8_arr(FILE *f, const char *ctype, const char *name,
                        const uint8_t *vals, size_t n, int per_line)
{
    if (n == 0) {
        fprintf(f, "static const %s %s[1] = {0};\n", ctype, name);
        return;
    }
    fprintf(f, "static const %s %s[%zu] = {\n", ctype, name, n);
    for (size_t i = 0; i < n; i += (size_t)per_line) {
        fputs("    ", f);
        for (size_t j = 0; j < (size_t)per_line && i + j < n; j++) {
            if (j) fputc(',', f);
            fprintf(f, "%u", (unsigned)vals[i + j]);
        }
        fputs(",\n", f);
    }
    fputs("};\n", f);
}

static char *make_ident(const char *name)
{
    size_t n = strlen(name);
    char *s = xmalloc(n + 3);
    size_t w = 0;
    if (n == 0 || isdigit((unsigned char)name[0])) {
        s[w++] = 'f';
        s[w++] = '_';
    }
    for (size_t i = 0; i < n; i++) {
        unsigned char c = (unsigned char)name[i];
        s[w++] = (isalnum(c) || c == '_') ? (char)c : '_';
    }
    s[w] = 0;
    return s;
}

static int is_float_token(const jval_t *v)
{
    if (!v || v->type != J_OBJ || v->u.obj.n != 2) return 0;
    const jval_t *b = j_obj_get(v, "bits");
    const jval_t *val = j_obj_get(v, "value");
    return b != NULL && val != NULL && b->type == J_STR;
}

static int float_bits_width(const char *bits)
{
    while (*bits && isspace((unsigned char)*bits)) bits++;
    if (bits[0] == '0' && (bits[1] == 'x' || bits[1] == 'X')) bits += 2;
    size_t len = strlen(bits);
    while (len > 0 && isspace((unsigned char)bits[len - 1])) len--;
    if (len == 8) return 32;
    if (len == 16) return 64;
    jdom_die("float bits must be 8 or 16 hex digits");
    return 0;
}

static uint64_t parse_float_bits(const char *bits)
{
    while (*bits && isspace((unsigned char)*bits)) bits++;
    if (bits[0] == '0' && (bits[1] == 'x' || bits[1] == 'X')) bits += 2;
    char *ep = NULL;
    errno = 0;
    unsigned long long v = strtoull(bits, &ep, 16);
    if (errno || ep == bits) jdom_die("invalid float bits");
    while (*ep && isspace((unsigned char)*ep)) ep++;
    if (*ep != 0) jdom_die("invalid float bits");
    return (uint64_t)v;
}

static void check_sorted_row_keys(jval_t **rows, size_t nrows,
                                  char ***out_keys, size_t *out_nkeys)
{
    size_t nk = rows[0]->u.obj.n;
    char **keys = xmalloc((nk ? nk : 1) * sizeof(char *));
    for (size_t i = 0; i < nk; i++) {
        keys[i] = rows[0]->u.obj.kvs[i].key;
        if (i > 0 && strcmp(keys[i - 1], keys[i]) > 0)
            jdom_die("dump keys are not sorted");
    }
    for (size_t r = 1; r < nrows; r++) {
        if (rows[r]->u.obj.n != nk)
            jdom_die("row key order differs");
        for (size_t i = 0; i < nk; i++) {
            if (strcmp(rows[r]->u.obj.kvs[i].key, keys[i]) != 0)
                jdom_die("row key order differs");
        }
    }
    *out_keys = keys;
    *out_nkeys = nk;
}

/* ========================================================================= */
/* 1. recipes (port of gen_recipes.py)                                       */
/* ========================================================================= */

typedef struct {
    const char *key;
    const char *origin;
} kv_str_t;

static const kv_str_t k_recipes_origins[] = {
    { "accepted_groups", "recipe.acceptedGroups (List<int>)" },
    { "alchemy", "requiredTile contains Bottles, or ConsumeIngredientHooks is Alchemy" },
    { "any_fragment", "acceptedGroups contains RecipeGroupID.Fragment" },
    { "any_iron_bar", "acceptedGroups contains RecipeGroupID.IronBar" },
    { "any_pressure_plate", "acceptedGroups contains RecipeGroupID.PressurePlate" },
    { "any_sand", "acceptedGroups contains RecipeGroupID.Sand" },
    { "any_wood", "acceptedGroups contains RecipeGroupID.Wood" },
    { "condition_names", "recipe.Conditions Description.Key strings, verbatim" },
    { "create_item_stack", "recipe.createItem.stack" },
    { "create_item_type", "recipe.createItem.type" },
    { "custom_shimmer_results", "recipe.customShimmerResults (type, stack), empty when null" },
    { "decraft_condition_names", "recipe.DecraftConditions Description.Key strings" },
    { "disabled", "recipe.Disabled" },
    { "not_decraftable", "recipe.notDecraftable (Recipe.cs internal field)" },
    { "index", "loop index into Main.recipe[0, Recipe.numRecipes)" },
    { "need_graveyard_biome", "Conditions contains Condition.InGraveyard" },
    { "need_honey", "Conditions contains Condition.NearHoney" },
    { "need_lava", "Conditions contains Condition.NearLava" },
    { "need_snow_biome", "Conditions contains Condition.InSnow" },
    { "need_water", "Conditions contains Condition.NearWater" },
    { "required_item", "recipe.requiredItem[i] {stack, type} for non-null items" },
    { "required_tile", "recipe.requiredTile (List<int>)" },
};

static const char *recipes_origin(const char *key)
{
    size_t n = sizeof(k_recipes_origins) / sizeof(k_recipes_origins[0]);
    for (size_t i = 0; i < n; i++) {
        if (strcmp(k_recipes_origins[i].key, key) == 0)
            return k_recipes_origins[i].origin;
    }
    return "dump key";
}

typedef enum {
    RCOL_BOOL = 0,
    RCOL_INT,
    RCOL_STR,
    RCOL_F32,
    RCOL_F64,
    RCOL_LIST_INT,
    RCOL_LIST_STR,
    RCOL_LIST_OBJ
} rcol_kind_t;

typedef enum {
    RSUB_NONE = 0,
    RSUB_BOOL,
    RSUB_INT,
    RSUB_STR,
    RSUB_F32,
    RSUB_F64
} rsub_kind_t;

typedef struct {
    char *key;
    rsub_kind_t kind;
    uint8_t *b_pool;
    int64_t *i_pool;
    uint64_t *u_pool;
    const char **s_pool;
    size_t *slen_pool;
} rsub_col_t;

typedef struct {
    rcol_kind_t kind;
    /* Scalar columns (length nrows) */
    uint8_t *b_vals;
    int64_t *i_vals;
    uint64_t *u_vals;
    const char **s_vals;
    size_t *slen_vals;
    /* List columns */
    uint32_t *offsets;
    uint32_t *counts;
    size_t pool_n;
    int64_t *li_pool;
    const char **ls_pool;
    size_t *lslen_pool;
    /* List-of-objects columns */
    rsub_col_t *subs;
    size_t nsubs;
} rcol_t;

static void recipes_classify(const char *name, size_t col_idx,
                             jval_t **rows, size_t nrows, rcol_t *col)
{
    (void)name;
    memset(col, 0, sizeof(*col));
    int has_null = 0, has_bool = 0, has_int = 0, has_str = 0;
    int has_list = 0, has_float = 0, has_other = 0;
    for (size_t r = 0; r < nrows; r++) {
        const jval_t *v = rows[r]->u.obj.kvs[col_idx].val;
        if (v->type == J_NULL) has_null = 1;
        else if (v->type == J_BOOL) has_bool = 1;
        else if (v->type == J_INT) has_int = 1;
        else if (v->type == J_STR) has_str = 1;
        else if (v->type == J_ARR) has_list = 1;
        else if (is_float_token(v)) has_float = 1;
        else has_other = 1;
    }
    if (has_null || has_other) jdom_die("recipes: unrepresentable or null field");
    int ntypes = has_bool + has_int + has_str + has_list + has_float;
    if (ntypes != 1) jdom_die("recipes: mixed field types");

    if (has_bool) {
        col->kind = RCOL_BOOL;
        col->b_vals = xmalloc(nrows);
        for (size_t r = 0; r < nrows; r++)
            col->b_vals[r] = rows[r]->u.obj.kvs[col_idx].val->u.b ? 1 : 0;
        return;
    }
    if (has_int) {
        col->kind = RCOL_INT;
        col->i_vals = xmalloc(nrows * sizeof(int64_t));
        for (size_t r = 0; r < nrows; r++)
            col->i_vals[r] = rows[r]->u.obj.kvs[col_idx].val->u.i;
        return;
    }
    if (has_str) {
        col->kind = RCOL_STR;
        col->s_vals = xmalloc(nrows * sizeof(const char *));
        col->slen_vals = xmalloc(nrows * sizeof(size_t));
        for (size_t r = 0; r < nrows; r++) {
            const jval_t *v = rows[r]->u.obj.kvs[col_idx].val;
            col->s_vals[r] = v->u.str.s;
            col->slen_vals[r] = v->u.str.len;
        }
        return;
    }
    if (has_float) {
        int width = 0;
        col->u_vals = xmalloc(nrows * sizeof(uint64_t));
        for (size_t r = 0; r < nrows; r++) {
            const jval_t *v = rows[r]->u.obj.kvs[col_idx].val;
            const char *bs = j_obj_get(v, "bits")->u.str.s;
            int w = float_bits_width(bs);
            if (width == 0) width = w;
            else if (width != w) jdom_die("recipes: mixed float widths");
            col->u_vals[r] = parse_float_bits(bs);
        }
        col->kind = (width == 32) ? RCOL_F32 : RCOL_F64;
        return;
    }

    /* List column */
    int eb = 0, ei = 0, es = 0, ef = 0, eo = 0, en = 0, ex = 0;
    size_t total = 0;
    char **obj_keys = NULL;
    size_t n_obj_keys = 0;
    int have_obj_keys = 0;

    for (size_t r = 0; r < nrows; r++) {
        const jval_t *arr = rows[r]->u.obj.kvs[col_idx].val;
        total += arr->u.arr.n;
        for (size_t j = 0; j < arr->u.arr.n; j++) {
            const jval_t *it = arr->u.arr.items[j];
            if (it->type == J_BOOL) eb = 1;
            else if (it->type == J_INT) ei = 1;
            else if (it->type == J_STR) es = 1;
            else if (is_float_token(it)) ef = 1;
            else if (it->type == J_OBJ) {
                eo = 1;
                size_t nk = it->u.obj.n;
                char **ks = xmalloc((nk ? nk : 1) * sizeof(char *));
                for (size_t k = 0; k < nk; k++) ks[k] = it->u.obj.kvs[k].key;
                qsort(ks, nk, sizeof(char *), tg_cmp_str);
                if (!have_obj_keys) {
                    obj_keys = ks;
                    n_obj_keys = nk;
                    have_obj_keys = 1;
                } else {
                    if (nk != n_obj_keys) jdom_die("recipes: list_obj keys differ");
                    for (size_t k = 0; k < nk; k++) {
                        if (strcmp(ks[k], obj_keys[k]) != 0)
                            jdom_die("recipes: list_obj keys differ");
                    }
                    free(ks);
                }
            } else if (it->type == J_NULL) en = 1;
            else ex = 1;
        }
    }
    int nelem = eb + ei + es + ef + eo + en + ex;
    col->offsets = xmalloc(nrows * sizeof(uint32_t));
    col->counts = xmalloc(nrows * sizeof(uint32_t));
    col->pool_n = total;

    if (nelem == 0 || (nelem == 1 && ei)) {
        col->kind = RCOL_LIST_INT;
        col->li_pool = xmalloc((total ? total : 1) * sizeof(int64_t));
        size_t w = 0;
        for (size_t r = 0; r < nrows; r++) {
            const jval_t *arr = rows[r]->u.obj.kvs[col_idx].val;
            if (arr->u.arr.n > 0x7FFFFFFFu) jdom_die("recipes: list count exceeds int");
            col->offsets[r] = (uint32_t)w;
            col->counts[r] = (uint32_t)arr->u.arr.n;
            for (size_t j = 0; j < arr->u.arr.n; j++)
                col->li_pool[w++] = arr->u.arr.items[j]->u.i;
        }
        free(obj_keys);
        return;
    }
    if (nelem == 1 && es) {
        col->kind = RCOL_LIST_STR;
        col->ls_pool = xmalloc((total ? total : 1) * sizeof(const char *));
        col->lslen_pool = xmalloc((total ? total : 1) * sizeof(size_t));
        size_t w = 0;
        for (size_t r = 0; r < nrows; r++) {
            const jval_t *arr = rows[r]->u.obj.kvs[col_idx].val;
            if (arr->u.arr.n > 0x7FFFFFFFu) jdom_die("recipes: list count exceeds int");
            col->offsets[r] = (uint32_t)w;
            col->counts[r] = (uint32_t)arr->u.arr.n;
            for (size_t j = 0; j < arr->u.arr.n; j++) {
                col->ls_pool[w] = arr->u.arr.items[j]->u.str.s;
                col->lslen_pool[w] = arr->u.arr.items[j]->u.str.len;
                w++;
            }
        }
        free(obj_keys);
        return;
    }
    if (nelem == 1 && eo) {
        col->kind = RCOL_LIST_OBJ;
        col->nsubs = n_obj_keys;
        col->subs = xcalloc(n_obj_keys ? n_obj_keys : 1, sizeof(rsub_col_t));
        for (size_t k = 0; k < n_obj_keys; k++)
            col->subs[k].key = xstrdup(obj_keys[k]);
        free(obj_keys);

        for (size_t r = 0; r < nrows; r++) {
            const jval_t *arr = rows[r]->u.obj.kvs[col_idx].val;
            for (size_t j = 0; j < arr->u.arr.n; j++) {
                const jval_t *it = arr->u.arr.items[j];
                for (size_t k = 0; k < n_obj_keys; k++) {
                    const jval_t *fv = j_obj_get(it, col->subs[k].key);
                    rsub_kind_t sk = RSUB_NONE;
                    if (fv->type == J_BOOL) sk = RSUB_BOOL;
                    else if (fv->type == J_INT) sk = RSUB_INT;
                    else if (fv->type == J_STR) sk = RSUB_STR;
                    else if (is_float_token(fv)) {
                        sk = (float_bits_width(j_obj_get(fv, "bits")->u.str.s) == 32)
                                 ? RSUB_F32 : RSUB_F64;
                    } else {
                        jdom_die("recipes: unrepresentable list_obj sub-field");
                    }
                    if (col->subs[k].kind == RSUB_NONE) col->subs[k].kind = sk;
                    else if (col->subs[k].kind != sk) jdom_die("recipes: mixed sub-field types");
                }
            }
        }
        for (size_t k = 0; k < n_obj_keys; k++) {
            size_t tn = total ? total : 1;
            switch (col->subs[k].kind) {
                case RSUB_BOOL: col->subs[k].b_pool = xmalloc(tn); break;
                case RSUB_INT:  col->subs[k].i_pool = xmalloc(tn * sizeof(int64_t)); break;
                case RSUB_STR:
                    col->subs[k].s_pool = xmalloc(tn * sizeof(const char *));
                    col->subs[k].slen_pool = xmalloc(tn * sizeof(size_t));
                    break;
                case RSUB_F32:
                case RSUB_F64:
                    col->subs[k].u_pool = xmalloc(tn * sizeof(uint64_t));
                    break;
                default: jdom_die("recipes: internal sub kind");
            }
        }
        size_t w = 0;
        for (size_t r = 0; r < nrows; r++) {
            const jval_t *arr = rows[r]->u.obj.kvs[col_idx].val;
            if (arr->u.arr.n > 0x7FFFFFFFu) jdom_die("recipes: list count exceeds int");
            col->offsets[r] = (uint32_t)w;
            col->counts[r] = (uint32_t)arr->u.arr.n;
            for (size_t j = 0; j < arr->u.arr.n; j++) {
                const jval_t *it = arr->u.arr.items[j];
                for (size_t k = 0; k < n_obj_keys; k++) {
                    const jval_t *fv = j_obj_get(it, col->subs[k].key);
                    switch (col->subs[k].kind) {
                        case RSUB_BOOL: col->subs[k].b_pool[w] = fv->u.b ? 1 : 0; break;
                        case RSUB_INT:  col->subs[k].i_pool[w] = fv->u.i; break;
                        case RSUB_STR:
                            col->subs[k].s_pool[w] = fv->u.str.s;
                            col->subs[k].slen_pool[w] = fv->u.str.len;
                            break;
                        case RSUB_F32:
                        case RSUB_F64:
                            col->subs[k].u_pool[w] = parse_float_bits(j_obj_get(fv, "bits")->u.str.s);
                            break;
                        default: break;
                    }
                }
                w++;
            }
        }
        return;
    }
    free(obj_keys);
    jdom_die("recipes: unrepresentable list element types");
}

static void rcol_free(rcol_t *col)
{
    free(col->b_vals);
    free(col->i_vals);
    free(col->u_vals);
    free(col->s_vals);
    free(col->slen_vals);
    free(col->offsets);
    free(col->counts);
    free(col->li_pool);
    free(col->ls_pool);
    free(col->lslen_pool);
    for (size_t k = 0; k < col->nsubs; k++) {
        free(col->subs[k].key);
        free(col->subs[k].b_pool);
        free(col->subs[k].i_pool);
        free(col->subs[k].u_pool);
        free(col->subs[k].s_pool);
        free(col->subs[k].slen_pool);
    }
    free(col->subs);
}

static int cmd_recipes(int argc, char **argv)
{
    const char *dump_path = NULL;
    const char *man_path = NULL;
    const char *out_c = NULL;
    const char *out_h = NULL;

    for (int i = 0; i < argc; i++) {
        if (strcmp(argv[i], "--dump") == 0 && i + 1 < argc) dump_path = argv[++i];
        else if (strcmp(argv[i], "--manifest") == 0 && i + 1 < argc) man_path = argv[++i];
        else if ((strcmp(argv[i], "--out-c") == 0 || strcmp(argv[i], "--source") == 0) && i + 1 < argc) out_c = argv[++i];
        else if ((strcmp(argv[i], "--out-h") == 0 || strcmp(argv[i], "--header") == 0) && i + 1 < argc) out_h = argv[++i];
        else {
            fprintf(stderr, "FAIL gen_recipes: unknown arg %s\n", argv[i]);
            return 2;
        }
    }
    if (!dump_path || !man_path || !out_c || !out_h) {
        fprintf(stderr, "usage: gen_world_tables recipes --dump PATH --manifest PATH --out-c PATH --out-h PATH\n");
        return 2;
    }

    jarena_t arena = {0};
    size_t nrows = 0;
    char sha[65];
    jval_t **rows = tg_load_jsonl(&arena, dump_path, &nrows, sha);
    if (nrows == 0) jdom_die("recipes dump is empty");
    tg_check_manifest(&arena, man_path, "recipes", sha, nrows);

    char **keys = NULL;
    size_t nkeys = 0;
    check_sorted_row_keys(rows, nrows, &keys, &nkeys);

    rcol_t *cols = xcalloc(nkeys ? nkeys : 1, sizeof(rcol_t));
    for (size_t k = 0; k < nkeys; k++)
        recipes_classify(keys[k], k, rows, nrows, &cols[k]);

    strtab_t st;
    strtab_init(&st);
    for (size_t k = 0; k < nkeys; k++) {
        rcol_t *c = &cols[k];
        if (c->kind == RCOL_STR) {
            for (size_t r = 0; r < nrows; r++)
                strtab_add_len(&st, c->s_vals[r], c->slen_vals[r]);
        } else if (c->kind == RCOL_LIST_STR) {
            for (size_t j = 0; j < c->pool_n; j++)
                strtab_add_len(&st, c->ls_pool[j], c->lslen_pool[j]);
        } else if (c->kind == RCOL_LIST_OBJ) {
            for (size_t s = 0; s < c->nsubs; s++) {
                if (c->subs[s].kind == RSUB_STR) {
                    for (size_t j = 0; j < c->pool_n; j++)
                        strtab_add_len(&st, c->subs[s].s_pool[j], c->subs[s].slen_pool[j]);
                }
            }
        }
    }
    uint8_t *str_blob = NULL;
    size_t str_blob_len = 0;
    uint32_t *str_off = NULL;
    size_t n_str_off = 0;
    strtab_build_blob(&st, 0, &str_blob, &str_blob_len, &str_off, &n_str_off);

    /* Emit header */
    char *hbuf = NULL;
    size_t hlen = 0;
    FILE *hf = open_memstream(&hbuf, &hlen);
    if (!hf) jdom_die("open_memstream");

    fputs("/* Generated by hellstone/tools/tables/gen_recipes.py. Do not hand-edit.\n", hf);
    fprintf(hf, " * dump sha256 %s\n", sha);
    fprintf(hf, " * rows %zu\n", nrows);
    fputs(" *\n", hf);
    fputs(" * Field origins (LuminiteDumpWorld.DumpRecipes):\n", hf);
    for (size_t k = 0; k < nkeys; k++)
        fprintf(hf, " *   %s <- %s\n", keys[k], recipes_origin(keys[k]));
    fputs(" */\n", hf);
    fputs("#ifndef TERRARIA_TABLES_RECIPES_H\n", hf);
    fputs("#define TERRARIA_TABLES_RECIPES_H\n\n", hf);
    fputs("#include <stdint.h>\n\n", hf);
    fprintf(hf, "enum { TR_RECIPES_COUNT = %zu };\n\n", nrows);
    fprintf(hf, "#define TR_RECIPES_DUMP_SHA256 \"%s\"\n\n", sha);
    fputs("int tr_recipes_count(void);\n", hf);
    fputs("const char *tr_recipes_dump_sha256(void);\n", hf);
    fputs("int tr_recipes_row_ok(int row);\n\n", hf);

    for (size_t k = 0; k < nkeys; k++) {
        const rcol_t *c = &cols[k];
        char *fn = make_ident(keys[k]);
        switch (c->kind) {
            case RCOL_BOOL:
                fprintf(hf, "int tr_recipes_%s(int row);\n", fn);
                break;
            case RCOL_INT:
                fprintf(hf, "int32_t tr_recipes_%s(int row);\n", fn);
                break;
            case RCOL_STR:
                fprintf(hf, "const char *tr_recipes_%s(int row);\n", fn);
                break;
            case RCOL_F32:
                fprintf(hf, "uint32_t tr_recipes_%s_bits(int row);\n", fn);
                break;
            case RCOL_F64:
                fprintf(hf, "uint64_t tr_recipes_%s_bits(int row);\n", fn);
                break;
            case RCOL_LIST_INT:
                fprintf(hf, "int tr_recipes_%s_count(int row);\n", fn);
                fprintf(hf, "int32_t tr_recipes_%s_at(int row, int i);\n", fn);
                break;
            case RCOL_LIST_STR:
                fprintf(hf, "int tr_recipes_%s_count(int row);\n", fn);
                fprintf(hf, "const char *tr_recipes_%s_at(int row, int i);\n", fn);
                break;
            case RCOL_LIST_OBJ:
                fprintf(hf, "int tr_recipes_%s_count(int row);\n", fn);
                for (size_t s = 0; s < c->nsubs; s++) {
                    char *sf = make_ident(c->subs[s].key);
                    switch (c->subs[s].kind) {
                        case RSUB_BOOL: fprintf(hf, "int tr_recipes_%s_%s(int row, int i);\n", fn, sf); break;
                        case RSUB_INT:  fprintf(hf, "int32_t tr_recipes_%s_%s(int row, int i);\n", fn, sf); break;
                        case RSUB_STR:  fprintf(hf, "const char *tr_recipes_%s_%s(int row, int i);\n", fn, sf); break;
                        case RSUB_F32:  fprintf(hf, "uint32_t tr_recipes_%s_%s_bits(int row, int i);\n", fn, sf); break;
                        case RSUB_F64:  fprintf(hf, "uint64_t tr_recipes_%s_%s_bits(int row, int i);\n", fn, sf); break;
                        default: break;
                    }
                    free(sf);
                }
                break;
        }
        fputc('\n', hf);
        free(fn);
    }
    fputs("#endif\n", hf);
    fclose(hf);

    /* Emit source */
    char *cbuf = NULL;
    size_t clen = 0;
    FILE *cf = open_memstream(&cbuf, &clen);
    if (!cf) jdom_die("open_memstream");

    fputs("/* Generated by hellstone/tools/tables/gen_recipes.py. Do not hand-edit. */\n", cf);
    fputs("#include \"terraria/tables/recipes.h\"\n\n", cf);

    fputs("static const char k_str[] =\n", cf);
    emit_c_escaped_blob(cf, str_blob, str_blob_len);
    fputs(";\n\n", cf);
    emit_u32_arr(cf, "uint32_t", "k_str_off", str_off, n_str_off, 16);
    fputc('\n', cf);

    char namebuf[256];
    for (size_t k = 0; k < nkeys; k++) {
        const rcol_t *c = &cols[k];
        char *fn = make_ident(keys[k]);
        switch (c->kind) {
            case RCOL_BOOL:
                snprintf(namebuf, sizeof(namebuf), "k_%s", fn);
                emit_u8_arr(cf, "uint8_t", namebuf, c->b_vals, nrows, 32);
                fputc('\n', cf);
                break;
            case RCOL_INT:
                snprintf(namebuf, sizeof(namebuf), "k_%s", fn);
                emit_i64_arr(cf, "int32_t", namebuf, c->i_vals, nrows, 16);
                fputc('\n', cf);
                break;
            case RCOL_STR: {
                uint32_t *ids = xmalloc(nrows * sizeof(uint32_t));
                for (size_t r = 0; r < nrows; r++)
                    ids[r] = strtab_add_len(&st, c->s_vals[r], c->slen_vals[r]);
                snprintf(namebuf, sizeof(namebuf), "k_%s_id", fn);
                emit_u32_arr(cf, "uint32_t", namebuf, ids, nrows, 16);
                fputc('\n', cf);
                free(ids);
                break;
            }
            case RCOL_F32:
                snprintf(namebuf, sizeof(namebuf), "k_%s_bits", fn);
                emit_u64_arr(cf, "uint32_t", namebuf, c->u_vals, nrows, 8);
                fputc('\n', cf);
                break;
            case RCOL_F64:
                snprintf(namebuf, sizeof(namebuf), "k_%s_bits", fn);
                emit_u64_arr(cf, "uint64_t", namebuf, c->u_vals, nrows, 4);
                fputc('\n', cf);
                break;
            case RCOL_LIST_INT:
                snprintf(namebuf, sizeof(namebuf), "k_%s_pool", fn);
                emit_i64_arr(cf, "int32_t", namebuf, c->li_pool, c->pool_n, 16);
                snprintf(namebuf, sizeof(namebuf), "k_%s_off", fn);
                emit_u32_arr(cf, "uint32_t", namebuf, c->offsets, nrows, 16);
                snprintf(namebuf, sizeof(namebuf), "k_%s_count", fn);
                emit_u32_arr(cf, "uint32_t", namebuf, c->counts, nrows, 16);
                fputc('\n', cf);
                break;
            case RCOL_LIST_STR: {
                uint32_t *ids = xmalloc((c->pool_n ? c->pool_n : 1) * sizeof(uint32_t));
                for (size_t j = 0; j < c->pool_n; j++)
                    ids[j] = strtab_add_len(&st, c->ls_pool[j], c->lslen_pool[j]);
                snprintf(namebuf, sizeof(namebuf), "k_%s_pool", fn);
                emit_u32_arr(cf, "uint32_t", namebuf, ids, c->pool_n, 16);
                snprintf(namebuf, sizeof(namebuf), "k_%s_off", fn);
                emit_u32_arr(cf, "uint32_t", namebuf, c->offsets, nrows, 16);
                snprintf(namebuf, sizeof(namebuf), "k_%s_count", fn);
                emit_u32_arr(cf, "uint32_t", namebuf, c->counts, nrows, 16);
                fputc('\n', cf);
                free(ids);
                break;
            }
            case RCOL_LIST_OBJ:
                for (size_t s = 0; s < c->nsubs; s++) {
                    char *sf = make_ident(c->subs[s].key);
                    snprintf(namebuf, sizeof(namebuf), "k_%s_%s_pool", fn, sf);
                    switch (c->subs[s].kind) {
                        case RSUB_STR: {
                            uint32_t *ids = xmalloc((c->pool_n ? c->pool_n : 1) * sizeof(uint32_t));
                            for (size_t j = 0; j < c->pool_n; j++)
                                ids[j] = strtab_add_len(&st, c->subs[s].s_pool[j], c->subs[s].slen_pool[j]);
                            emit_u32_arr(cf, "uint32_t", namebuf, ids, c->pool_n, 16);
                            free(ids);
                            break;
                        }
                        case RSUB_BOOL:
                            emit_u8_arr(cf, "uint8_t", namebuf, c->subs[s].b_pool, c->pool_n, 32);
                            break;
                        case RSUB_F32:
                            emit_u64_arr(cf, "uint32_t", namebuf, c->subs[s].u_pool, c->pool_n, 8);
                            break;
                        case RSUB_F64:
                            emit_u64_arr(cf, "uint64_t", namebuf, c->subs[s].u_pool, c->pool_n, 4);
                            break;
                        case RSUB_INT:
                            emit_i64_arr(cf, "int32_t", namebuf, c->subs[s].i_pool, c->pool_n, 16);
                            break;
                        default: break;
                    }
                    free(sf);
                }
                snprintf(namebuf, sizeof(namebuf), "k_%s_off", fn);
                emit_u32_arr(cf, "uint32_t", namebuf, c->offsets, nrows, 16);
                snprintf(namebuf, sizeof(namebuf), "k_%s_count", fn);
                emit_u32_arr(cf, "uint32_t", namebuf, c->counts, nrows, 16);
                fputc('\n', cf);
                break;
        }
        free(fn);
    }

    fputs("int tr_recipes_count(void)\n"
          "{\n"
          "    return TR_RECIPES_COUNT;\n"
          "}\n\n"
          "const char *tr_recipes_dump_sha256(void)\n"
          "{\n"
          "    return TR_RECIPES_DUMP_SHA256;\n"
          "}\n\n"
          "int tr_recipes_row_ok(int row)\n"
          "{\n"
          "    return row >= 0 && row < TR_RECIPES_COUNT;\n"
          "}\n\n"
          "static int recipes_slot_ok(int row, int i, const uint32_t *counts)\n"
          "{\n"
          "    if (!tr_recipes_row_ok(row) || i < 0)\n"
          "        return 0;\n"
          "    return (uint32_t)i < counts[row];\n"
          "}\n\n", cf);

    for (size_t k = 0; k < nkeys; k++) {
        const rcol_t *c = &cols[k];
        char *fn = make_ident(keys[k]);
        switch (c->kind) {
            case RCOL_BOOL:
                fprintf(cf,
                        "int tr_recipes_%s(int row)\n"
                        "{\n"
                        "    if (!tr_recipes_row_ok(row))\n"
                        "        return 0;\n"
                        "    return (int)k_%s[row];\n"
                        "}\n\n", fn, fn);
                break;
            case RCOL_INT:
                fprintf(cf,
                        "int32_t tr_recipes_%s(int row)\n"
                        "{\n"
                        "    if (!tr_recipes_row_ok(row))\n"
                        "        return 0;\n"
                        "    return k_%s[row];\n"
                        "}\n\n", fn, fn);
                break;
            case RCOL_STR:
                fprintf(cf,
                        "const char *tr_recipes_%s(int row)\n"
                        "{\n"
                        "    if (!tr_recipes_row_ok(row))\n"
                        "        return 0;\n"
                        "    return k_str + k_str_off[k_%s_id[row]];\n"
                        "}\n\n", fn, fn);
                break;
            case RCOL_F32:
                fprintf(cf,
                        "uint32_t tr_recipes_%s_bits(int row)\n"
                        "{\n"
                        "    if (!tr_recipes_row_ok(row))\n"
                        "        return 0;\n"
                        "    return k_%s_bits[row];\n"
                        "}\n\n", fn, fn);
                break;
            case RCOL_F64:
                fprintf(cf,
                        "uint64_t tr_recipes_%s_bits(int row)\n"
                        "{\n"
                        "    if (!tr_recipes_row_ok(row))\n"
                        "        return 0;\n"
                        "    return k_%s_bits[row];\n"
                        "}\n\n", fn, fn);
                break;
            case RCOL_LIST_INT:
                fprintf(cf,
                        "int tr_recipes_%s_count(int row)\n"
                        "{\n"
                        "    if (!tr_recipes_row_ok(row))\n"
                        "        return 0;\n"
                        "    return (int)k_%s_count[row];\n"
                        "}\n\n"
                        "int32_t tr_recipes_%s_at(int row, int i)\n"
                        "{\n"
                        "    if (!recipes_slot_ok(row, i, k_%s_count))\n"
                        "        return 0;\n"
                        "    return k_%s_pool[k_%s_off[row] + (uint32_t)i];\n"
                        "}\n\n", fn, fn, fn, fn, fn, fn);
                break;
            case RCOL_LIST_STR:
                fprintf(cf,
                        "int tr_recipes_%s_count(int row)\n"
                        "{\n"
                        "    if (!tr_recipes_row_ok(row))\n"
                        "        return 0;\n"
                        "    return (int)k_%s_count[row];\n"
                        "}\n\n"
                        "const char *tr_recipes_%s_at(int row, int i)\n"
                        "{\n"
                        "    uint32_t sid;\n"
                        "    if (!recipes_slot_ok(row, i, k_%s_count))\n"
                        "        return 0;\n"
                        "    sid = k_%s_pool[k_%s_off[row] + (uint32_t)i];\n"
                        "    return k_str + k_str_off[sid];\n"
                        "}\n\n", fn, fn, fn, fn, fn, fn);
                break;
            case RCOL_LIST_OBJ:
                fprintf(cf,
                        "int tr_recipes_%s_count(int row)\n"
                        "{\n"
                        "    if (!tr_recipes_row_ok(row))\n"
                        "        return 0;\n"
                        "    return (int)k_%s_count[row];\n"
                        "}\n\n", fn, fn);
                for (size_t s = 0; s < c->nsubs; s++) {
                    char *sf = make_ident(c->subs[s].key);
                    switch (c->subs[s].kind) {
                        case RSUB_BOOL:
                            fprintf(cf,
                                    "int tr_recipes_%s_%s(int row, int i)\n"
                                    "{\n"
                                    "    if (!recipes_slot_ok(row, i, k_%s_count))\n"
                                    "        return 0;\n"
                                    "    return (int)k_%s_%s_pool[k_%s_off[row] + (uint32_t)i];\n"
                                    "}\n\n", fn, sf, fn, fn, sf, fn);
                            break;
                        case RSUB_INT:
                            fprintf(cf,
                                    "int32_t tr_recipes_%s_%s(int row, int i)\n"
                                    "{\n"
                                    "    if (!recipes_slot_ok(row, i, k_%s_count))\n"
                                    "        return 0;\n"
                                    "    return k_%s_%s_pool[k_%s_off[row] + (uint32_t)i];\n"
                                    "}\n\n", fn, sf, fn, fn, sf, fn);
                            break;
                        case RSUB_STR:
                            fprintf(cf,
                                    "const char * tr_recipes_%s_%s(int row, int i)\n"
                                    "{\n"
                                    "    if (!recipes_slot_ok(row, i, k_%s_count))\n"
                                    "        return 0;\n"
                                    "    return k_str + k_str_off[k_%s_%s_pool[k_%s_off[row] + (uint32_t)i]];\n"
                                    "}\n\n", fn, sf, fn, fn, sf, fn);
                            break;
                        case RSUB_F32:
                            fprintf(cf,
                                    "uint32_t tr_recipes_%s_%s_bits(int row, int i)\n"
                                    "{\n"
                                    "    if (!recipes_slot_ok(row, i, k_%s_count))\n"
                                    "        return 0;\n"
                                    "    return k_%s_%s_pool[k_%s_off[row] + (uint32_t)i];\n"
                                    "}\n\n", fn, sf, fn, fn, sf, fn);
                            break;
                        case RSUB_F64:
                            fprintf(cf,
                                    "uint64_t tr_recipes_%s_%s_bits(int row, int i)\n"
                                    "{\n"
                                    "    if (!recipes_slot_ok(row, i, k_%s_count))\n"
                                    "        return 0;\n"
                                    "    return k_%s_%s_pool[k_%s_off[row] + (uint32_t)i];\n"
                                    "}\n\n", fn, sf, fn, fn, sf, fn);
                            break;
                        default: break;
                    }
                    free(sf);
                }
                break;
        }
        free(fn);
    }

    fprintf(cf, "_Static_assert(TR_RECIPES_COUNT == %zu, \"TR_RECIPES_COUNT\");\n", nrows);
    fclose(cf);

    tg_write_if_changed(out_h, hbuf, hlen);
    tg_write_if_changed(out_c, cbuf, clen);
    printf("PASS gen_recipes rows=%zu sha256=%s header=%s source=%s\n",
           nrows, sha, out_h, out_c);

    free(hbuf);
    free(cbuf);
    free(str_blob);
    free(str_off);
    strtab_free(&st);
    for (size_t k = 0; k < nkeys; k++) rcol_free(&cols[k]);
    free(cols);
    free(keys);
    free(rows);
    jarena_free(&arena);
    return 0;
}

/* ========================================================================= */
/* 2. main-static (port of gen_main_static.py)                               */
/* ========================================================================= */

enum {
    MS_KIND_BOOL = 1,
    MS_KIND_F32  = 2,
    MS_KIND_ANIM = 3
};

typedef struct {
    const char *cls;
    size_t cls_len;
    int32_t frame;
    int32_t frame_count;
    int32_t frame_counter;
    uint8_t not_actually_animating;
    uint8_t ping_pong;
    int32_t ticks_per_frame;
} ms_anim_t;

typedef struct {
    uint8_t kind;
    uint32_t off;
    int32_t count;
} ms_row_t;

static int ms_anim_eq(const ms_anim_t *a, const ms_anim_t *b)
{
    return a->cls_len == b->cls_len &&
           memcmp(a->cls, b->cls, a->cls_len) == 0 &&
           a->frame == b->frame &&
           a->frame_count == b->frame_count &&
           a->frame_counter == b->frame_counter &&
           a->not_actually_animating == b->not_actually_animating &&
           a->ping_pong == b->ping_pong &&
           a->ticks_per_frame == b->ticks_per_frame;
}

static int16_t ms_intern_anim(ms_anim_t **anims, size_t *n, size_t *cap, const ms_anim_t *cand)
{
    for (size_t i = 0; i < *n; i++) {
        if (ms_anim_eq(&(*anims)[i], cand)) return (int16_t)i;
    }
    if (*n == *cap) {
        *cap = *cap ? *cap * 2 : 64;
        *anims = xrealloc(*anims, *cap * sizeof(ms_anim_t));
    }
    int16_t id = (int16_t)(*n)++;
    (*anims)[id] = *cand;
    return id;
}

static void ms_parse_anim(const jval_t *v, ms_anim_t *out)
{
    static const char *const k_anim_keys[7] = {
        "class", "frame", "frame_count", "frame_counter",
        "not_actually_animating", "ping_pong", "ticks_per_frame"
    };
    if (v->type != J_OBJ || v->u.obj.n != 7)
        jdom_die("main_static: anim object key count != 7");
    const jval_t *vals[7];
    for (int i = 0; i < 7; i++) {
        vals[i] = j_obj_get(v, k_anim_keys[i]);
        if (!vals[i]) jdom_die("main_static: anim object missing expected key");
    }
    if (vals[0]->type != J_STR) jdom_die("main_static: anim.class is not str");
    if (vals[1]->type != J_INT) jdom_die("main_static: anim.frame is not int");
    if (vals[2]->type != J_INT) jdom_die("main_static: anim.frame_count is not int");
    if (vals[3]->type != J_INT) jdom_die("main_static: anim.frame_counter is not int");
    if (vals[4]->type != J_BOOL) jdom_die("main_static: anim.not_actually_animating is not bool");
    if (vals[5]->type != J_BOOL) jdom_die("main_static: anim.ping_pong is not bool");
    if (vals[6]->type != J_INT) jdom_die("main_static: anim.ticks_per_frame is not int");
    out->cls = vals[0]->u.str.s;
    out->cls_len = vals[0]->u.str.len;
    out->frame = (int32_t)vals[1]->u.i;
    out->frame_count = (int32_t)vals[2]->u.i;
    out->frame_counter = (int32_t)vals[3]->u.i;
    out->not_actually_animating = vals[4]->u.b ? 1 : 0;
    out->ping_pong = vals[5]->u.b ? 1 : 0;
    out->ticks_per_frame = (int32_t)vals[6]->u.i;
}

static const char k_main_static_dump_c[] =
"/* Generated by hellstone/tools/tables/gen_main_static.py. Do not hand-edit. */\n"
"#include \"terraria/tables/main_static.h\"\n"
"\n"
"#include <inttypes.h>\n"
"#include <locale.h>\n"
"#include <stdio.h>\n"
"#include <stdlib.h>\n"
"#include <string.h>\n"
"\n"
"static void json_string(const char *s)\n"
"{\n"
"    const unsigned char *p;\n"
"\n"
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
"}\n"
"\n"
"static void json_bool(int v)\n"
"{\n"
"    fputs(v ? \"true\" : \"false\", stdout);\n"
"}\n"
"\n"
"static void json_i32(int32_t v)\n"
"{\n"
"    printf(\"%\" PRId32, v);\n"
"}\n"
"\n"
"static void print_f32_obj(uint32_t bits)\n"
"{\n"
"    float f;\n"
"    char buf[32];\n"
"    int prec;\n"
"\n"
"    memcpy(&f, &bits, sizeof(f));\n"
"    printf(\"{\\\"bits\\\":\\\"%08x\\\",\\\"value\\\":\", (unsigned)bits);\n"
"    for (prec = 1; prec <= 9; prec++) {\n"
"        float g;\n"
"        uint32_t gb;\n"
"        int n = snprintf(buf, sizeof(buf), \"%.*g\", prec, (double)f);\n"
"        if (n < 0 || n >= (int)sizeof(buf))\n"
"            continue;\n"
"        g = strtof(buf, NULL);\n"
"        memcpy(&gb, &g, sizeof(gb));\n"
"        if (gb == bits) {\n"
"            fputs(buf, stdout);\n"
"            putchar('}');\n"
"            return;\n"
"        }\n"
"    }\n"
"    snprintf(buf, sizeof(buf), \"%.9g\", (double)f);\n"
"    fputs(buf, stdout);\n"
"    putchar('}');\n"
"}\n"
"\n"
"static void print_anim(int row, int i)\n"
"{\n"
"    fputs(\"{\\\"class\\\":\", stdout);\n"
"    json_string(tr_main_static_anim_class(row, i));\n"
"    fputs(\",\\\"frame\\\":\", stdout);\n"
"    json_i32(tr_main_static_anim_frame(row, i));\n"
"    fputs(\",\\\"frame_count\\\":\", stdout);\n"
"    json_i32(tr_main_static_anim_frame_count(row, i));\n"
"    fputs(\",\\\"frame_counter\\\":\", stdout);\n"
"    json_i32(tr_main_static_anim_frame_counter(row, i));\n"
"    fputs(\",\\\"not_actually_animating\\\":\", stdout);\n"
"    json_bool(tr_main_static_anim_not_actually_animating(row, i));\n"
"    fputs(\",\\\"ping_pong\\\":\", stdout);\n"
"    json_bool(tr_main_static_anim_ping_pong(row, i));\n"
"    fputs(\",\\\"ticks_per_frame\\\":\", stdout);\n"
"    json_i32(tr_main_static_anim_ticks_per_frame(row, i));\n"
"    putchar('}');\n"
"}\n"
"\n"
"static void print_row(int row)\n"
"{\n"
"    int i;\n"
"    int n;\n"
"    int kind;\n"
"\n"
"    putchar('{');\n"
"    fputs(\"\\\"count\\\":\", stdout);\n"
"    json_i32(tr_main_static_values_count(row));\n"
"    fputs(\",\\\"name\\\":\", stdout);\n"
"    json_string(tr_main_static_name(row));\n"
"    fputs(\",\\\"values\\\":[\", stdout);\n"
"    n = tr_main_static_values_count(row);\n"
"    kind = tr_main_static_kind(row);\n"
"    for (i = 0; i < n; i++) {\n"
"        if (i > 0)\n"
"            putchar(',');\n"
"        if (kind == TR_MAIN_STATIC_KIND_BOOL) {\n"
"            json_bool(tr_main_static_bool_at(row, i));\n"
"        } else if (kind == TR_MAIN_STATIC_KIND_F32) {\n"
"            print_f32_obj(tr_main_static_f32_bits_at(row, i));\n"
"        } else if (kind == TR_MAIN_STATIC_KIND_ANIM) {\n"
"            if (tr_main_static_anim_is_null(row, i))\n"
"                fputs(\"null\", stdout);\n"
"            else\n"
"                print_anim(row, i);\n"
"        } else {\n"
"            fprintf(stderr, \"FAIL tables_main_static_dump unknown kind %d row %d\\n\", kind, row);\n"
"            exit(1);\n"
"        }\n"
"    }\n"
"    fputs(\"]}\", stdout);\n"
"}\n"
"\n"
"int main(void)\n"
"{\n"
"    int n;\n"
"    int i;\n"
"\n"
"    setlocale(LC_NUMERIC, \"C\");\n"
"    n = tr_main_static_count();\n"
"    if (n != TR_MAIN_STATIC_COUNT || n < 0) {\n"
"        fprintf(stderr, \"FAIL tables_main_static_dump count=%d\\n\", n);\n"
"        return 1;\n"
"    }\n"
"    for (i = 0; i < n; i++) {\n"
"        if (!tr_main_static_row_ok(i)) {\n"
"            fprintf(stderr, \"FAIL tables_main_static_dump row_ok %d\\n\", i);\n"
"            return 1;\n"
"        }\n"
"        print_row(i);\n"
"        putchar('\\n');\n"
"    }\n"
"    if (fflush(stdout) != 0)\n"
"        return 1;\n"
"    return 0;\n"
"}\n";

static int cmd_main_static(int argc, char **argv)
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
            fprintf(stderr, "FAIL gen_main_static: unknown arg %s\n", argv[i]);
            return 2;
        }
    }
    if (!dump_path || !man_path || !out_c || !out_h || !out_dump) {
        fprintf(stderr, "usage: gen_world_tables main-static --dump PATH --manifest PATH --out-c PATH --out-h PATH --out-dump PATH\n");
        return 2;
    }

    jarena_t arena = {0};
    size_t nrows = 0;
    char sha[65];
    jval_t **rows = tg_load_jsonl(&arena, dump_path, &nrows, sha);
    if (nrows == 0) jdom_die("main_static dump is empty");
    tg_check_manifest(&arena, man_path, "main_static", sha, nrows);

    char **keys = NULL;
    size_t nkeys = 0;
    check_sorted_row_keys(rows, nrows, &keys, &nkeys);
    if (nkeys != 3 || strcmp(keys[0], "count") != 0 ||
        strcmp(keys[1], "name") != 0 || strcmp(keys[2], "values") != 0)
        jdom_die("main_static: expected keys count,name,values");

    ms_row_t *ms_rows = xcalloc(nrows, sizeof(ms_row_t));
    uint8_t *bool_pool = NULL; size_t bool_n = 0, bool_cap = 0;
    uint32_t *f32_pool = NULL; size_t f32_n = 0, f32_cap = 0;
    int16_t *anim_idx_pool = NULL; size_t anim_idx_n = 0, anim_idx_cap = 0;
    ms_anim_t *all_anims = NULL; size_t anim_n = 0, anim_cap = 0;

    for (size_t r = 0; r < nrows; r++) {
        const jval_t *vc = rows[r]->u.obj.kvs[0].val;
        const jval_t *vn = rows[r]->u.obj.kvs[1].val;
        const jval_t *vv = rows[r]->u.obj.kvs[2].val;
        if (vc->type != J_INT) jdom_die("main_static: count is not int");
        if (vn->type != J_STR) jdom_die("main_static: name is not str");
        if (vv->type != J_ARR) jdom_die("main_static: values is not list");
        if ((int64_t)vv->u.arr.n != vc->u.i) jdom_die("main_static: values length != count");

        size_t cnt = vv->u.arr.n;
        ms_rows[r].count = (int32_t)vc->u.i;

        int has_bool = 0, has_float = 0, has_null = 0, has_obj = 0, has_other = 0;
        for (size_t i = 0; i < cnt; i++) {
            const jval_t *el = vv->u.arr.items[i];
            if (el->type == J_BOOL) has_bool = 1;
            else if (is_float_token(el)) has_float = 1;
            else if (el->type == J_NULL) has_null = 1;
            else if (el->type == J_OBJ) has_obj = 1;
            else has_other = 1;
        }
        if (has_other) jdom_die("main_static: unrepresentable value type");

        if (has_bool && !has_float && !has_null && !has_obj) {
            ms_rows[r].kind = MS_KIND_BOOL;
            ms_rows[r].off = (uint32_t)bool_n;
            while (bool_n + cnt > bool_cap) {
                bool_cap = bool_cap ? bool_cap * 2 : 1024;
                bool_pool = xrealloc(bool_pool, bool_cap);
            }
            for (size_t i = 0; i < cnt; i++)
                bool_pool[bool_n++] = vv->u.arr.items[i]->u.b ? 1 : 0;
        } else if (has_float && !has_bool && !has_null && !has_obj) {
            ms_rows[r].kind = MS_KIND_F32;
            ms_rows[r].off = (uint32_t)f32_n;
            while (f32_n + cnt > f32_cap) {
                f32_cap = f32_cap ? f32_cap * 2 : 1024;
                f32_pool = xrealloc(f32_pool, f32_cap * sizeof(uint32_t));
            }
            for (size_t i = 0; i < cnt; i++) {
                const char *bs = j_obj_get(vv->u.arr.items[i], "bits")->u.str.s;
                if (float_bits_width(bs) != 32) jdom_die("main_static: float width is not f32");
                f32_pool[f32_n++] = (uint32_t)parse_float_bits(bs);
            }
        } else if (has_obj && !has_bool && !has_float) {
            ms_rows[r].kind = MS_KIND_ANIM;
            ms_rows[r].off = (uint32_t)anim_idx_n;
            while (anim_idx_n + cnt > anim_idx_cap) {
                anim_idx_cap = anim_idx_cap ? anim_idx_cap * 2 : 1024;
                anim_idx_pool = xrealloc(anim_idx_pool, anim_idx_cap * sizeof(int16_t));
            }
            for (size_t i = 0; i < cnt; i++) {
                const jval_t *el = vv->u.arr.items[i];
                if (el->type == J_NULL) {
                    anim_idx_pool[anim_idx_n++] = -1;
                } else {
                    ms_anim_t a;
                    ms_parse_anim(el, &a);
                    anim_idx_pool[anim_idx_n++] = ms_intern_anim(&all_anims, &anim_n, &anim_cap, &a);
                }
            }
        } else {
            jdom_die("main_static: unrepresentable values types");
        }
    }

    /* Intern strings: row names first, then unique anim classes */
    strtab_t st;
    strtab_init(&st);
    uint32_t *name_ids = xmalloc(nrows * sizeof(uint32_t));
    for (size_t r = 0; r < nrows; r++) {
        const jval_t *vn = rows[r]->u.obj.kvs[1].val;
        name_ids[r] = strtab_add_len(&st, vn->u.str.s, vn->u.str.len);
    }
    uint32_t *anim_class_ids = xmalloc((anim_n ? anim_n : 1) * sizeof(uint32_t));
    for (size_t i = 0; i < anim_n; i++)
        anim_class_ids[i] = strtab_add_len(&st, all_anims[i].cls, all_anims[i].cls_len);

    uint8_t *str_blob = NULL;
    size_t str_blob_len = 0;
    uint32_t *str_off = NULL;
    size_t n_str_off = 0;
    strtab_build_blob(&st, 1, &str_blob, &str_blob_len, &str_off, &n_str_off);

    /* Emit header */
    char *hbuf = NULL;
    size_t hlen = 0;
    FILE *hf = open_memstream(&hbuf, &hlen);
    if (!hf) jdom_die("open_memstream");

    fputs("/* Generated by hellstone/tools/tables/gen_main_static.py. Do not hand-edit.\n", hf);
    fprintf(hf, " * dump sha256 %s\n", sha);
    fprintf(hf, " * rows %zu\n", nrows);
    fputs(" *\n"
          " * Field origins (LuminiteDumpWorld.DumpMainStatic):\n"
          " *   count <- Main.<name>.Length for public static rank-1 arrays whose length matches an ID count\n"
          " *   name <- FieldInfo.Name on typeof(Main) public static fields\n"
          " *   values <- TokenFromValue of the Main array contents (bool, f32 bits, or DrawAnimationVertical)\n"
          " */\n"
          "#ifndef TERRARIA_TABLES_MAIN_STATIC_H\n"
          "#define TERRARIA_TABLES_MAIN_STATIC_H\n\n"
          "#include <stdint.h>\n\n", hf);
    fprintf(hf, "enum { TR_MAIN_STATIC_COUNT = %zu };\n\n", nrows);
    fprintf(hf, "#define TR_MAIN_STATIC_DUMP_SHA256 \"%s\"\n\n", sha);
    fputs("enum {\n"
          "    TR_MAIN_STATIC_KIND_BOOL = 1,\n"
          "    TR_MAIN_STATIC_KIND_F32 = 2,\n"
          "    TR_MAIN_STATIC_KIND_ANIM = 3\n"
          "};\n\n"
          "int tr_main_static_count(void);\n"
          "const char *tr_main_static_dump_sha256(void);\n"
          "int tr_main_static_row_ok(int row);\n"
          "int32_t tr_main_static_values_count(int row);\n"
          "const char *tr_main_static_name(int row);\n"
          "int tr_main_static_kind(int row);\n"
          "int tr_main_static_find(const char *name);\n"
          "int tr_main_static_bool_at(int row, int i);\n"
          "uint32_t tr_main_static_f32_bits_at(int row, int i);\n"
          "int tr_main_static_anim_is_null(int row, int i);\n"
          "const char *tr_main_static_anim_class(int row, int i);\n"
          "int32_t tr_main_static_anim_frame(int row, int i);\n"
          "int32_t tr_main_static_anim_frame_count(int row, int i);\n"
          "int32_t tr_main_static_anim_frame_counter(int row, int i);\n"
          "int tr_main_static_anim_not_actually_animating(int row, int i);\n"
          "int tr_main_static_anim_ping_pong(int row, int i);\n"
          "int32_t tr_main_static_anim_ticks_per_frame(int row, int i);\n"
          "\n#endif\n", hf);
    fclose(hf);

    /* Emit source */
    int32_t *counts = xmalloc(nrows * sizeof(int32_t));
    uint8_t *kinds = xmalloc(nrows);
    uint32_t *offs = xmalloc(nrows * sizeof(uint32_t));
    for (size_t r = 0; r < nrows; r++) {
        counts[r] = ms_rows[r].count;
        kinds[r] = ms_rows[r].kind;
        offs[r] = ms_rows[r].off;
    }

    int32_t *a_frame = xmalloc((anim_n ? anim_n : 1) * sizeof(int32_t));
    int32_t *a_fcnt = xmalloc((anim_n ? anim_n : 1) * sizeof(int32_t));
    int32_t *a_fctr = xmalloc((anim_n ? anim_n : 1) * sizeof(int32_t));
    uint8_t *a_not = xmalloc(anim_n ? anim_n : 1);
    uint8_t *a_pp = xmalloc(anim_n ? anim_n : 1);
    int32_t *a_ticks = xmalloc((anim_n ? anim_n : 1) * sizeof(int32_t));
    for (size_t i = 0; i < anim_n; i++) {
        a_frame[i] = all_anims[i].frame;
        a_fcnt[i] = all_anims[i].frame_count;
        a_fctr[i] = all_anims[i].frame_counter;
        a_not[i] = all_anims[i].not_actually_animating;
        a_pp[i] = all_anims[i].ping_pong;
        a_ticks[i] = all_anims[i].ticks_per_frame;
    }

    char *cbuf = NULL;
    size_t clen = 0;
    FILE *cf = open_memstream(&cbuf, &clen);
    if (!cf) jdom_die("open_memstream");

    fputs("/* Generated by hellstone/tools/tables/gen_main_static.py. Do not hand-edit. */\n"
          "#include \"terraria/tables/main_static.h\"\n\n"
          "#include <stddef.h>\n"
          "#include <stdint.h>\n"
          "#include <string.h>\n\n", cf);
    emit_u8_arr(cf, "uint8_t", "k_str", str_blob, str_blob_len, 16);
    fputc('\n', cf);
    emit_u32_arr(cf, "uint32_t", "k_str_off", str_off, n_str_off, 16);
    fputc('\n', cf);
    emit_u32_arr(cf, "uint32_t", "k_name_id", name_ids, nrows, 16);
    emit_i32_arr(cf, "int32_t", "k_count", counts, nrows, 16);
    emit_u8_arr(cf, "uint8_t", "k_kind", kinds, nrows, 16);
    emit_u32_arr(cf, "uint32_t", "k_off", offs, nrows, 16);
    fputc('\n', cf);
    emit_u8_arr(cf, "uint8_t", "k_bool", bool_pool, bool_n, 32);
    emit_u32_arr(cf, "uint32_t", "k_f32_bits", f32_pool, f32_n, 8);
    emit_i16_arr(cf, "int16_t", "k_anim_idx", anim_idx_pool, anim_idx_n, 16);
    fputc('\n', cf);
    emit_u32_arr(cf, "uint32_t", "k_anim_class_id", anim_class_ids, anim_n, 16);
    emit_i32_arr(cf, "int32_t", "k_anim_frame", a_frame, anim_n, 16);
    emit_i32_arr(cf, "int32_t", "k_anim_frame_count", a_fcnt, anim_n, 16);
    emit_i32_arr(cf, "int32_t", "k_anim_frame_counter", a_fctr, anim_n, 16);
    emit_u8_arr(cf, "uint8_t", "k_anim_not_animating", a_not, anim_n, 32);
    emit_u8_arr(cf, "uint8_t", "k_anim_ping_pong", a_pp, anim_n, 32);
    emit_i32_arr(cf, "int32_t", "k_anim_ticks", a_ticks, anim_n, 8);
    fputc('\n', cf);

    fputs("int tr_main_static_count(void)\n"
          "{\n"
          "    return TR_MAIN_STATIC_COUNT;\n"
          "}\n\n"
          "const char *tr_main_static_dump_sha256(void)\n"
          "{\n"
          "    return TR_MAIN_STATIC_DUMP_SHA256;\n"
          "}\n\n"
          "int tr_main_static_row_ok(int row)\n"
          "{\n"
          "    return row >= 0 && row < TR_MAIN_STATIC_COUNT;\n"
          "}\n\n"
          "int32_t tr_main_static_values_count(int row)\n"
          "{\n"
          "    if (!tr_main_static_row_ok(row))\n"
          "        return 0;\n"
          "    return k_count[row];\n"
          "}\n\n"
          "const char *tr_main_static_name(int row)\n"
          "{\n"
          "    if (!tr_main_static_row_ok(row))\n"
          "        return NULL;\n"
          "    return (const char *)k_str + k_str_off[k_name_id[row]];\n"
          "}\n\n"
          "int tr_main_static_kind(int row)\n"
          "{\n"
          "    if (!tr_main_static_row_ok(row))\n"
          "        return 0;\n"
          "    return (int)k_kind[row];\n"
          "}\n\n"
          "int tr_main_static_find(const char *name)\n"
          "{\n"
          "    int i;\n\n"
          "    if (name == NULL)\n"
          "        return -1;\n"
          "    for (i = 0; i < TR_MAIN_STATIC_COUNT; i++) {\n"
          "        if (strcmp((const char *)k_str + k_str_off[k_name_id[i]], name) == 0)\n"
          "            return i;\n"
          "    }\n"
          "    return -1;\n"
          "}\n\n"
          "static int slot_ok(int row, int i)\n"
          "{\n"
          "    if (!tr_main_static_row_ok(row) || i < 0)\n"
          "        return 0;\n"
          "    return i < k_count[row];\n"
          "}\n\n"
          "int tr_main_static_bool_at(int row, int i)\n"
          "{\n"
          "    if (!slot_ok(row, i))\n"
          "        return 0;\n"
          "    if (k_kind[row] != TR_MAIN_STATIC_KIND_BOOL)\n"
          "        return 0;\n"
          "    return (int)k_bool[k_off[row] + (uint32_t)i];\n"
          "}\n\n"
          "uint32_t tr_main_static_f32_bits_at(int row, int i)\n"
          "{\n"
          "    if (!slot_ok(row, i))\n"
          "        return 0;\n"
          "    if (k_kind[row] != TR_MAIN_STATIC_KIND_F32)\n"
          "        return 0;\n"
          "    return k_f32_bits[k_off[row] + (uint32_t)i];\n"
          "}\n\n"
          "static int anim_index(int row, int i)\n"
          "{\n"
          "    int16_t ix;\n\n"
          "    if (!slot_ok(row, i))\n"
          "        return -1;\n"
          "    if (k_kind[row] != TR_MAIN_STATIC_KIND_ANIM)\n"
          "        return -1;\n"
          "    ix = k_anim_idx[k_off[row] + (uint32_t)i];\n"
          "    return (int)ix;\n"
          "}\n\n"
          "int tr_main_static_anim_is_null(int row, int i)\n"
          "{\n"
          "    if (!slot_ok(row, i))\n"
          "        return 1;\n"
          "    if (k_kind[row] != TR_MAIN_STATIC_KIND_ANIM)\n"
          "        return 1;\n"
          "    return anim_index(row, i) < 0 ? 1 : 0;\n"
          "}\n\n"
          "const char *tr_main_static_anim_class(int row, int i)\n"
          "{\n"
          "    int ix = anim_index(row, i);\n\n"
          "    if (ix < 0)\n"
          "        return NULL;\n"
          "    return (const char *)k_str + k_str_off[k_anim_class_id[ix]];\n"
          "}\n\n"
          "int32_t tr_main_static_anim_frame(int row, int i)\n"
          "{\n"
          "    int ix = anim_index(row, i);\n\n"
          "    if (ix < 0)\n"
          "        return 0;\n"
          "    return k_anim_frame[ix];\n"
          "}\n\n"
          "int32_t tr_main_static_anim_frame_count(int row, int i)\n"
          "{\n"
          "    int ix = anim_index(row, i);\n\n"
          "    if (ix < 0)\n"
          "        return 0;\n"
          "    return k_anim_frame_count[ix];\n"
          "}\n\n"
          "int32_t tr_main_static_anim_frame_counter(int row, int i)\n"
          "{\n"
          "    int ix = anim_index(row, i);\n\n"
          "    if (ix < 0)\n"
          "        return 0;\n"
          "    return k_anim_frame_counter[ix];\n"
          "}\n\n"
          "int tr_main_static_anim_not_actually_animating(int row, int i)\n"
          "{\n"
          "    int ix = anim_index(row, i);\n\n"
          "    if (ix < 0)\n"
          "        return 0;\n"
          "    return (int)k_anim_not_animating[ix];\n"
          "}\n\n"
          "int tr_main_static_anim_ping_pong(int row, int i)\n"
          "{\n"
          "    int ix = anim_index(row, i);\n\n"
          "    if (ix < 0)\n"
          "        return 0;\n"
          "    return (int)k_anim_ping_pong[ix];\n"
          "}\n\n"
          "int32_t tr_main_static_anim_ticks_per_frame(int row, int i)\n"
          "{\n"
          "    int ix = anim_index(row, i);\n\n"
          "    if (ix < 0)\n"
          "        return 0;\n"
          "    return k_anim_ticks[ix];\n"
          "}\n\n", cf);
    fprintf(cf, "_Static_assert(TR_MAIN_STATIC_COUNT == %zu, \"TR_MAIN_STATIC_COUNT\");\n", nrows);
    fclose(cf);

    tg_write_if_changed(out_h, hbuf, hlen);
    tg_write_if_changed(out_c, cbuf, clen);
    tg_write_if_changed(out_dump, k_main_static_dump_c, strlen(k_main_static_dump_c));
    printf("PASS gen_main_static rows=%zu sha256=%s header=%s source=%s dump_c=%s\n",
           nrows, sha, out_h, out_c, out_dump);

    free(hbuf); free(cbuf);
    free(counts); free(kinds); free(offs);
    free(a_frame); free(a_fcnt); free(a_fctr); free(a_not); free(a_pp); free(a_ticks);
    free(name_ids); free(anim_class_ids);
    free(str_blob); free(str_off);
    strtab_free(&st);
    free(ms_rows); free(bool_pool); free(f32_pool); free(anim_idx_pool); free(all_anims);
    free(keys); free(rows);
    jarena_free(&arena);
    return 0;
}

/* ========================================================================= */
/* 3. npc-drops (port of gen_npc_drops.py)                                   */
/* ========================================================================= */

#define ND_NRULE_KEYS 26
#define ND_NINT_KEYS 13
#define ND_NNESTED_KEYS 6
#define ND_COND_ABSENT (-1)
#define ND_COND_NULL (-2)

static const char *const k_nd_rule_keys[ND_NRULE_KEYS] = {
    "amount_dropped_maximum",
    "amount_dropped_minimum",
    "bonus_max_drops_per_chunk_per_player",
    "bonus_min_drops_per_chunk_per_player",
    "chained",
    "chance_denominator",
    "chance_numerator",
    "class",
    "condition",
    "cycle",
    "drop_count",
    "drop_ids",
    "dummy_condition",
    "item_id",
    "maximum_item_drops_count",
    "maximum_stack_per_chunk_base",
    "minimum_item_drops_count",
    "minimum_stack_per_chunk_base",
    "options",
    "parameters",
    "rule_for_default",
    "rule_for_expert_mode",
    "rule_for_expertmode",
    "rule_for_master_mode",
    "rule_for_normal_mode",
    "times_to_roll",
};

static const char *const k_nd_int_keys[ND_NINT_KEYS] = {
    "amount_dropped_maximum",
    "amount_dropped_minimum",
    "bonus_max_drops_per_chunk_per_player",
    "bonus_min_drops_per_chunk_per_player",
    "chance_denominator",
    "chance_numerator",
    "drop_count",
    "item_id",
    "maximum_item_drops_count",
    "maximum_stack_per_chunk_base",
    "minimum_item_drops_count",
    "minimum_stack_per_chunk_base",
    "times_to_roll",
};

static const char *const k_nd_nested_keys[ND_NNESTED_KEYS] = {
    "parameters",
    "rule_for_default",
    "rule_for_expert_mode",
    "rule_for_expertmode",
    "rule_for_master_mode",
    "rule_for_normal_mode",
};

static int nd_key_index(const char *k)
{
    for (int i = 0; i < ND_NRULE_KEYS; i++) {
        if (strcmp(k_nd_rule_keys[i], k) == 0) return i;
    }
    return -1;
}

typedef struct {
    const char *cls;
    size_t cls_len;
    const char *desc;
    size_t desc_len;
    uint8_t has_needed_name;
    const char *needed_name;
    size_t needed_name_len;
    uint8_t has_needed_wave;
    int32_t needed_wave;
} nd_cond_t;

typedef struct {
    uint8_t hide;
    const char *kind;
    size_t kind_len;
    int32_t child;
} nd_chain_t;

typedef struct {
    int32_t parent;
    uint32_t present;
    const char *cls;
    size_t cls_len;
    uint8_t cycle;
    int32_t ints[ND_NINT_KEYS];
    int32_t condition;
    int32_t dummy;
    int32_t nested[ND_NNESTED_KEYS];
    nd_chain_t *chained;
    size_t n_chained;
    int32_t *drop_ids;
    size_t n_drop_ids;
    int32_t *options;
    size_t n_options;
    int32_t *children;
    size_t n_children;
} nd_rule_t;

typedef struct {
    nd_rule_t *rules;
    size_t n_rules, cap_rules;
    nd_cond_t *conds;
    size_t n_conds, cap_conds;
    int32_t *ids;
    int32_t **roots;
    size_t *n_roots;
    size_t n_rows;
} nd_flat_t;

static int nd_cond_eq(const nd_cond_t *a, const nd_cond_t *b)
{
    if (a->cls_len != b->cls_len || memcmp(a->cls, b->cls, a->cls_len) != 0) return 0;
    if (a->desc_len != b->desc_len || memcmp(a->desc, b->desc, a->desc_len) != 0) return 0;
    if (a->has_needed_name != b->has_needed_name) return 0;
    if (a->has_needed_name) {
        if (a->needed_name_len != b->needed_name_len ||
            memcmp(a->needed_name, b->needed_name, a->needed_name_len) != 0) return 0;
    }
    if (a->has_needed_wave != b->has_needed_wave) return 0;
    if (a->has_needed_wave && a->needed_wave != b->needed_wave) return 0;
    return 1;
}

static int32_t nd_intern_cond(nd_flat_t *f, const jval_t *obj)
{
    if (!obj || obj->type != J_OBJ) jdom_die("npc_drops: condition is not an object");
    for (size_t i = 0; i < obj->u.obj.n; i++) {
        const char *k = obj->u.obj.kvs[i].key;
        if (strcmp(k, "class") != 0 && strcmp(k, "description") != 0 &&
            strcmp(k, "needed_name") != 0 && strcmp(k, "needed_wave") != 0)
            jdom_die("npc_drops: condition has unrepresentable key");
    }
    const jval_t *vc = j_obj_get(obj, "class");
    const jval_t *vd = j_obj_get(obj, "description");
    if (!vc || vc->type != J_STR || !vd || vd->type != J_STR)
        jdom_die("npc_drops: condition missing class or description");

    nd_cond_t c;
    memset(&c, 0, sizeof(c));
    c.cls = vc->u.str.s;
    c.cls_len = vc->u.str.len;
    c.desc = vd->u.str.s;
    c.desc_len = vd->u.str.len;

    const jval_t *vn = j_obj_get(obj, "needed_name");
    if (vn) {
        if (vn->type != J_STR) jdom_die("npc_drops: condition.needed_name is not str");
        c.has_needed_name = 1;
        c.needed_name = vn->u.str.s;
        c.needed_name_len = vn->u.str.len;
    }
    const jval_t *vw = j_obj_get(obj, "needed_wave");
    if (vw) {
        if (vw->type != J_INT) jdom_die("npc_drops: condition.needed_wave is not int");
        c.has_needed_wave = 1;
        c.needed_wave = (int32_t)vw->u.i;
    }

    for (size_t i = 0; i < f->n_conds; i++) {
        if (nd_cond_eq(&f->conds[i], &c)) return (int32_t)i;
    }
    if (f->n_conds == f->cap_conds) {
        f->cap_conds = f->cap_conds ? f->cap_conds * 2 : 64;
        f->conds = xrealloc(f->conds, f->cap_conds * sizeof(nd_cond_t));
    }
    int32_t id = (int32_t)f->n_conds++;
    f->conds[id] = c;
    return id;
}

static int32_t nd_add_rule(nd_flat_t *f, const jval_t *obj, int32_t parent)
{
    if (!obj || obj->type != J_OBJ) jdom_die("npc_drops: rule is not an object");
    for (size_t i = 0; i < obj->u.obj.n; i++) {
        if (nd_key_index(obj->u.obj.kvs[i].key) < 0)
            jdom_die("npc_drops: rule has unrepresentable key");
    }
    const jval_t *vcls = j_obj_get(obj, "class");
    if (!vcls || vcls->type != J_STR) jdom_die("npc_drops: rule missing class");

    if (f->n_rules == f->cap_rules) {
        f->cap_rules = f->cap_rules ? f->cap_rules * 2 : 1024;
        f->rules = xrealloc(f->rules, f->cap_rules * sizeof(nd_rule_t));
    }
    int32_t idx = (int32_t)f->n_rules++;
    nd_rule_t *r = &f->rules[idx];
    memset(r, 0, sizeof(*r));
    r->parent = parent;
    r->condition = ND_COND_ABSENT;
    r->dummy = ND_COND_ABSENT;
    for (int i = 0; i < ND_NNESTED_KEYS; i++) r->nested[i] = -1;
    r->cls = vcls->u.str.s;
    r->cls_len = vcls->u.str.len;
    r->present |= 1u << nd_key_index("class");

    const jval_t *vcyc = j_obj_get(obj, "cycle");
    if (vcyc) {
        if (vcyc->type != J_BOOL) jdom_die("npc_drops: cycle is not bool");
        if (obj->u.obj.n != 2) jdom_die("npc_drops: cycle stub has extra keys");
        r->cycle = vcyc->u.b ? 1 : 0;
        r->present |= 1u << nd_key_index("cycle");
        return idx;
    }

    for (int i = 0; i < ND_NINT_KEYS; i++) {
        const jval_t *vi = j_obj_get(obj, k_nd_int_keys[i]);
        if (vi) {
            if (vi->type != J_INT) jdom_die("npc_drops: expected int");
            f->rules[idx].ints[i] = (int32_t)vi->u.i;
            f->rules[idx].present |= 1u << nd_key_index(k_nd_int_keys[i]);
        }
    }

    const jval_t *vcond = j_obj_get(obj, "condition");
    if (vcond) {
        f->rules[idx].present |= 1u << nd_key_index("condition");
        if (vcond->type == J_NULL) f->rules[idx].condition = ND_COND_NULL;
        else f->rules[idx].condition = nd_intern_cond(f, vcond);
    }

    const jval_t *vdum = j_obj_get(obj, "dummy_condition");
    if (vdum) {
        if (vdum->type == J_NULL) jdom_die("npc_drops: dummy_condition is null");
        f->rules[idx].present |= 1u << nd_key_index("dummy_condition");
        f->rules[idx].dummy = nd_intern_cond(f, vdum);
    }

    const jval_t *vdrop = j_obj_get(obj, "drop_ids");
    if (vdrop) {
        if (vdrop->type != J_ARR) jdom_die("npc_drops: drop_ids is not a list");
        f->rules[idx].present |= 1u << nd_key_index("drop_ids");
        size_t n = vdrop->u.arr.n;
        f->rules[idx].n_drop_ids = n;
        if (n > 0) {
            int32_t *arr = xmalloc(n * sizeof(int32_t));
            for (size_t i = 0; i < n; i++) {
                if (vdrop->u.arr.items[i]->type != J_INT) jdom_die("npc_drops: drop_ids[] not int");
                arr[i] = (int32_t)vdrop->u.arr.items[i]->u.i;
            }
            f->rules[idx].drop_ids = arr;
        }
    }

    const jval_t *vopt = j_obj_get(obj, "options");
    if (vopt) {
        if (vopt->type != J_ARR) jdom_die("npc_drops: options is not a list");
        f->rules[idx].present |= 1u << nd_key_index("options");
        size_t n = vopt->u.arr.n;
        f->rules[idx].n_options = n;
        if (n > 0) {
            int32_t *arr = xmalloc(n * sizeof(int32_t));
            for (size_t i = 0; i < n; i++)
                arr[i] = nd_add_rule(f, vopt->u.arr.items[i], idx);
            f->rules[idx].options = arr;
        }
    }

    for (int i = 0; i < ND_NNESTED_KEYS; i++) {
        const jval_t *vn = j_obj_get(obj, k_nd_nested_keys[i]);
        if (vn) {
            f->rules[idx].present |= 1u << nd_key_index(k_nd_nested_keys[i]);
            int32_t child = nd_add_rule(f, vn, idx);
            f->rules[idx].nested[i] = child;
        }
    }

    const jval_t *vch = j_obj_get(obj, "chained");
    if (vch) {
        if (vch->type != J_ARR) jdom_die("npc_drops: chained is not a list");
        f->rules[idx].present |= 1u << nd_key_index("chained");
        size_t n = vch->u.arr.n;
        f->rules[idx].n_chained = n;
        if (n > 0) {
            nd_chain_t *arr = xmalloc(n * sizeof(nd_chain_t));
            for (size_t i = 0; i < n; i++) {
                const jval_t *ch = vch->u.arr.items[i];
                if (ch->type != J_OBJ || ch->u.obj.n != 3)
                    jdom_die("npc_drops: chained item malformed");
                const jval_t *vh = j_obj_get(ch, "hide_loot_report");
                const jval_t *vk = j_obj_get(ch, "kind");
                const jval_t *vr = j_obj_get(ch, "rule");
                if (!vh || vh->type != J_BOOL || !vk || vk->type != J_STR || !vr)
                    jdom_die("npc_drops: chained item missing fields");
                arr[i].hide = vh->u.b ? 1 : 0;
                arr[i].kind = vk->u.str.s;
                arr[i].kind_len = vk->u.str.len;
                arr[i].child = nd_add_rule(f, vr, idx);
            }
            f->rules[idx].chained = arr;
        }
    }

    /* Build children list: nested, then options, then chained */
    size_t nc = 0;
    for (int i = 0; i < ND_NNESTED_KEYS; i++) {
        if ((f->rules[idx].present & (1u << nd_key_index(k_nd_nested_keys[i]))) != 0) nc++;
    }
    nc += f->rules[idx].n_options + f->rules[idx].n_chained;
    f->rules[idx].n_children = nc;
    if (nc > 0) {
        int32_t *ch = xmalloc(nc * sizeof(int32_t));
        size_t w = 0;
        for (int i = 0; i < ND_NNESTED_KEYS; i++) {
            if ((f->rules[idx].present & (1u << nd_key_index(k_nd_nested_keys[i]))) != 0)
                ch[w++] = f->rules[idx].nested[i];
        }
        for (size_t i = 0; i < f->rules[idx].n_options; i++)
            ch[w++] = f->rules[idx].options[i];
        for (size_t i = 0; i < f->rules[idx].n_chained; i++)
            ch[w++] = f->rules[idx].chained[i].child;
        f->rules[idx].children = ch;
    }

    return idx;
}

static void nd_emit_cond_accessors(FILE *cf, const char *prefix, const char *arr, int with_is_null)
{
    if (with_is_null) {
        fprintf(cf,
                "int %s_is_null(int rule)\n"
                "{\n"
                "    if (!tr_npc_drops_rule_ok(rule))\n"
                "        return 1;\n"
                "    return %s[rule] == %d;\n"
                "}\n\n", prefix, arr, ND_COND_NULL);
    }
    fprintf(cf,
            "const char *%s_class(int rule)\n"
            "{\n"
            "    int32_t c;\n"
            "    if (!tr_npc_drops_rule_ok(rule))\n"
            "        return 0;\n"
            "    c = %s[rule];\n"
            "    if (!npc_drops_cond_ok(c))\n"
            "        return 0;\n"
            "    return npc_drops_str(k_cond_class_sid[c]);\n"
            "}\n\n"
            "const char *%s_description(int rule)\n"
            "{\n"
            "    int32_t c;\n"
            "    if (!tr_npc_drops_rule_ok(rule))\n"
            "        return 0;\n"
            "    c = %s[rule];\n"
            "    if (!npc_drops_cond_ok(c))\n"
            "        return 0;\n"
            "    return npc_drops_str(k_cond_desc_sid[c]);\n"
            "}\n\n"
            "int %s_has_needed_name(int rule)\n"
            "{\n"
            "    int32_t c;\n"
            "    if (!tr_npc_drops_rule_ok(rule))\n"
            "        return 0;\n"
            "    c = %s[rule];\n"
            "    if (!npc_drops_cond_ok(c))\n"
            "        return 0;\n"
            "    return (int)k_cond_has_needed_name[c];\n"
            "}\n\n"
            "const char *%s_needed_name(int rule)\n"
            "{\n"
            "    int32_t c;\n"
            "    if (!tr_npc_drops_rule_ok(rule))\n"
            "        return 0;\n"
            "    c = %s[rule];\n"
            "    if (!npc_drops_cond_ok(c))\n"
            "        return 0;\n"
            "    if (!k_cond_has_needed_name[c])\n"
            "        return 0;\n"
            "    return npc_drops_str(k_cond_needed_name_sid[c]);\n"
            "}\n\n"
            "int %s_has_needed_wave(int rule)\n"
            "{\n"
            "    int32_t c;\n"
            "    if (!tr_npc_drops_rule_ok(rule))\n"
            "        return 0;\n"
            "    c = %s[rule];\n"
            "    if (!npc_drops_cond_ok(c))\n"
            "        return 0;\n"
            "    return (int)k_cond_has_needed_wave[c];\n"
            "}\n\n"
            "int32_t %s_needed_wave(int rule)\n"
            "{\n"
            "    int32_t c;\n"
            "    if (!tr_npc_drops_rule_ok(rule))\n"
            "        return 0;\n"
            "    c = %s[rule];\n"
            "    if (!npc_drops_cond_ok(c))\n"
            "        return 0;\n"
            "    return k_cond_needed_wave[c];\n"
            "}\n\n",
            prefix, arr, prefix, arr, prefix, arr,
            prefix, arr, prefix, arr, prefix, arr);
}

static int cmd_npc_drops(int argc, char **argv)
{
    const char *dump_path = NULL;
    const char *man_path = NULL;
    const char *out_c = NULL;
    const char *out_h = NULL;

    for (int i = 0; i < argc; i++) {
        if (strcmp(argv[i], "--dump") == 0 && i + 1 < argc) dump_path = argv[++i];
        else if (strcmp(argv[i], "--manifest") == 0 && i + 1 < argc) man_path = argv[++i];
        else if ((strcmp(argv[i], "--out-c") == 0 || strcmp(argv[i], "--source") == 0) && i + 1 < argc) out_c = argv[++i];
        else if ((strcmp(argv[i], "--out-h") == 0 || strcmp(argv[i], "--header") == 0) && i + 1 < argc) out_h = argv[++i];
        else {
            fprintf(stderr, "FAIL gen_npc_drops: unknown arg %s\n", argv[i]);
            return 2;
        }
    }
    if (!dump_path || !man_path || !out_c || !out_h) {
        fprintf(stderr, "usage: gen_world_tables npc-drops --dump PATH --manifest PATH --out-c PATH --out-h PATH\n");
        return 2;
    }

    jarena_t arena = {0};
    size_t nrows = 0;
    char sha[65];
    jval_t **rows = tg_load_jsonl(&arena, dump_path, &nrows, sha);
    if (nrows == 0) jdom_die("npc_drops dump is empty");
    tg_check_manifest(&arena, man_path, "npc_drops", sha, nrows);

    char **keys = NULL;
    size_t nkeys = 0;
    check_sorted_row_keys(rows, nrows, &keys, &nkeys);
    if (nkeys != 2 || strcmp(keys[0], "id") != 0 || strcmp(keys[1], "rules") != 0)
        jdom_die("npc_drops: expected keys id,rules");

    nd_flat_t flat;
    memset(&flat, 0, sizeof(flat));
    flat.n_rows = nrows;
    flat.ids = xmalloc(nrows * sizeof(int32_t));
    flat.roots = xcalloc(nrows, sizeof(int32_t *));
    flat.n_roots = xcalloc(nrows, sizeof(size_t));

    for (size_t i = 0; i < nrows; i++) {
        const jval_t *vid = rows[i]->u.obj.kvs[0].val;
        const jval_t *vrules = rows[i]->u.obj.kvs[1].val;
        if (vid->type != J_INT || vid->u.i != (int64_t)i)
            jdom_die("npc_drops: row id mismatch");
        if (vrules->type != J_ARR)
            jdom_die("npc_drops: row rules is not a list");
        flat.ids[i] = (int32_t)vid->u.i;
        size_t nr = vrules->u.arr.n;
        flat.n_roots[i] = nr;
        if (nr > 0) {
            flat.roots[i] = xmalloc(nr * sizeof(int32_t));
            for (size_t j = 0; j < nr; j++)
                flat.roots[i][j] = nd_add_rule(&flat, vrules->u.arr.items[j], -1);
        }
    }

    /* Intern strings in exact Python order */
    strtab_t st;
    strtab_init(&st);
    for (int i = 0; i < ND_NRULE_KEYS; i++)
        strtab_add(&st, k_nd_rule_keys[i]);
    for (size_t i = 0; i < flat.n_rules; i++) {
        strtab_add_len(&st, flat.rules[i].cls, flat.rules[i].cls_len);
        for (size_t j = 0; j < flat.rules[i].n_chained; j++)
            strtab_add_len(&st, flat.rules[i].chained[j].kind, flat.rules[i].chained[j].kind_len);
    }
    for (size_t i = 0; i < flat.n_conds; i++) {
        strtab_add_len(&st, flat.conds[i].cls, flat.conds[i].cls_len);
        strtab_add_len(&st, flat.conds[i].desc, flat.conds[i].desc_len);
        if (flat.conds[i].has_needed_name)
            strtab_add_len(&st, flat.conds[i].needed_name, flat.conds[i].needed_name_len);
    }

    uint8_t *str_blob = NULL;
    size_t str_blob_len = 0;
    uint32_t *str_off = NULL;
    size_t n_str_off = 0;
    strtab_build_blob(&st, 1, &str_blob, &str_blob_len, &str_off, &n_str_off);

    /* Emit header */
    char *hbuf = NULL;
    size_t hlen = 0;
    FILE *hf = open_memstream(&hbuf, &hlen);
    if (!hf) jdom_die("open_memstream");

    fputs("/* Generated by hellstone/tools/tables/gen_npc_drops.py. Do not hand-edit.\n", hf);
    fprintf(hf, " * dump sha256 %s\n", sha);
    fprintf(hf, " * rows %zu\n", nrows);
    fprintf(hf, " * rules %zu\n", flat.n_rules);
    fprintf(hf, " * conditions %zu\n", flat.n_conds);
    fputs(" *\n"
          " * Field origins (LuminiteDumpWorld.DumpNpcDrops):\n"
          " *   id <- loop id in [0, NPCID.Count) from DumpNpcDrops\n"
          " *   rules <- ItemDropDatabase.GetRulesForNPCID(id, includeGlobalDrops: true) via TokenDropRule\n"
          " * Nested rule objects are flattened into a rule pool with parent\n"
          " * and child offsets. TokenDropRule writes class, instance members\n"
          " * (snake_case), and chained via TokenChain. TokenCondition writes\n"
          " * class, description, and remaining instance members.\n"
          " */\n"
          "#ifndef TERRARIA_TABLES_NPC_DROPS_H\n"
          "#define TERRARIA_TABLES_NPC_DROPS_H\n\n"
          "#include <stdint.h>\n\n", hf);
    fprintf(hf, "enum { TR_NPC_DROPS_COUNT = %zu };\n", nrows);
    fprintf(hf, "enum { TR_NPC_DROPS_RULE_COUNT = %zu };\n", flat.n_rules);
    fprintf(hf, "enum { TR_NPC_DROPS_CONDITION_COUNT = %zu };\n\n", flat.n_conds);
    fprintf(hf, "#define TR_NPC_DROPS_DUMP_SHA256 \"%s\"\n\n", sha);
    fputs("enum {\n", hf);
    for (int i = 0; i < ND_NRULE_KEYS; i++) {
        char *id = make_ident(k_nd_rule_keys[i]);
        for (char *p = id; *p; p++) *p = (char)toupper((unsigned char)*p);
        fprintf(hf, "    TR_NPC_DROPS_K_%s = %d%s\n", id, i, (i + 1 < ND_NRULE_KEYS) ? "," : "");
        free(id);
    }
    fputs("};\n", hf);
    fprintf(hf, "enum { TR_NPC_DROPS_K_COUNT = %d };\n\n", ND_NRULE_KEYS);
    fputs("int tr_npc_drops_count(void);\n"
          "int tr_npc_drops_rule_count(void);\n"
          "const char *tr_npc_drops_dump_sha256(void);\n"
          "int tr_npc_drops_row_ok(int row);\n"
          "int tr_npc_drops_rule_ok(int rule);\n"
          "int32_t tr_npc_drops_id(int row);\n\n"
          "int tr_npc_drops_rules_count(int row);\n"
          "int32_t tr_npc_drops_rules_at(int row, int i);\n\n"
          "int32_t tr_npc_drops_rule_parent(int rule);\n"
          "int tr_npc_drops_rule_children_count(int rule);\n"
          "int32_t tr_npc_drops_rule_child_at(int rule, int i);\n\n"
          "int tr_npc_drops_known_key_count(void);\n"
          "const char *tr_npc_drops_known_key_at(int k);\n"
          "int tr_npc_drops_rule_has(int rule, int k);\n\n"
          "const char *tr_npc_drops_rule_class(int rule);\n"
          "int tr_npc_drops_rule_cycle(int rule);\n\n", hf);
    for (int i = 0; i < ND_NINT_KEYS; i++) {
        char *fn = make_ident(k_nd_int_keys[i]);
        fprintf(hf, "int32_t tr_npc_drops_rule_%s(int rule);\n", fn);
        free(fn);
    }
    fputs("\n"
          "int tr_npc_drops_rule_drop_ids_count(int rule);\n"
          "int32_t tr_npc_drops_rule_drop_ids_at(int rule, int i);\n\n"
          "int tr_npc_drops_rule_chained_count(int rule);\n"
          "int tr_npc_drops_rule_chained_hide_loot_report(int rule, int i);\n"
          "const char *tr_npc_drops_rule_chained_kind(int rule, int i);\n"
          "int32_t tr_npc_drops_rule_chained_rule(int rule, int i);\n\n"
          "int tr_npc_drops_rule_options_count(int rule);\n"
          "int32_t tr_npc_drops_rule_options_at(int rule, int i);\n\n", hf);
    for (int i = 0; i < ND_NNESTED_KEYS; i++) {
        char *fn = make_ident(k_nd_nested_keys[i]);
        fprintf(hf, "int32_t tr_npc_drops_rule_%s(int rule);\n", fn);
        free(fn);
    }
    fputs("\n"
          "int tr_npc_drops_rule_condition_is_null(int rule);\n"
          "const char *tr_npc_drops_rule_condition_class(int rule);\n"
          "const char *tr_npc_drops_rule_condition_description(int rule);\n"
          "int tr_npc_drops_rule_condition_has_needed_name(int rule);\n"
          "const char *tr_npc_drops_rule_condition_needed_name(int rule);\n"
          "int tr_npc_drops_rule_condition_has_needed_wave(int rule);\n"
          "int32_t tr_npc_drops_rule_condition_needed_wave(int rule);\n\n"
          "const char *tr_npc_drops_rule_dummy_condition_class(int rule);\n"
          "const char *tr_npc_drops_rule_dummy_condition_description(int rule);\n"
          "int tr_npc_drops_rule_dummy_condition_has_needed_name(int rule);\n"
          "const char *tr_npc_drops_rule_dummy_condition_needed_name(int rule);\n"
          "int tr_npc_drops_rule_dummy_condition_has_needed_wave(int rule);\n"
          "int32_t tr_npc_drops_rule_dummy_condition_needed_wave(int rule);\n\n"
          "#endif\n", hf);
    fclose(hf);

    /* Emit source */
    char *cbuf = NULL;
    size_t clen = 0;
    FILE *cf = open_memstream(&cbuf, &clen);
    if (!cf) jdom_die("open_memstream");

    fputs("/* Generated by hellstone/tools/tables/gen_npc_drops.py. Do not hand-edit. */\n"
          "#include \"terraria/tables/npc_drops.h\"\n\n"
          "static const char k_str[] =\n", cf);
    emit_c_escaped_blob(cf, str_blob, str_blob_len);
    fputs(";\n\n", cf);
    emit_u32_arr(cf, "uint32_t", "k_str_off", str_off, n_str_off, 16);
    fputc('\n', cf);

    uint32_t key_sids[ND_NRULE_KEYS];
    for (int i = 0; i < ND_NRULE_KEYS; i++)
        key_sids[i] = strtab_add(&st, k_nd_rule_keys[i]);
    emit_u32_arr(cf, "uint32_t", "k_key_sid", key_sids, ND_NRULE_KEYS, 16);
    fputc('\n', cf);

    emit_i32_arr(cf, "int32_t", "k_id", flat.ids, nrows, 16);

    size_t root_total = 0;
    for (size_t i = 0; i < nrows; i++) root_total += flat.n_roots[i];
    int32_t *root_pool = xmalloc((root_total ? root_total : 1) * sizeof(int32_t));
    uint32_t *root_off = xmalloc(nrows * sizeof(uint32_t));
    uint32_t *root_count = xmalloc(nrows * sizeof(uint32_t));
    size_t rw = 0;
    for (size_t i = 0; i < nrows; i++) {
        root_off[i] = (uint32_t)rw;
        root_count[i] = (uint32_t)flat.n_roots[i];
        if (flat.n_roots[i] > 0) {
            memcpy(root_pool + rw, flat.roots[i], flat.n_roots[i] * sizeof(int32_t));
            rw += flat.n_roots[i];
        }
    }
    emit_i32_arr(cf, "int32_t", "k_rules_pool", root_pool, root_total, 16);
    emit_u32_arr(cf, "uint32_t", "k_rules_off", root_off, nrows, 16);
    emit_u32_arr(cf, "uint32_t", "k_rules_count", root_count, nrows, 16);
    fputc('\n', cf);
    free(root_pool); free(root_off); free(root_count);

    size_t nr = flat.n_rules;
    int32_t *parent_arr = xmalloc((nr ? nr : 1) * sizeof(int32_t));
    uint32_t *present_arr = xmalloc((nr ? nr : 1) * sizeof(uint32_t));
    uint32_t *class_sid_arr = xmalloc((nr ? nr : 1) * sizeof(uint32_t));
    uint8_t *cycle_arr = xmalloc(nr ? nr : 1);
    for (size_t i = 0; i < nr; i++) {
        parent_arr[i] = flat.rules[i].parent;
        present_arr[i] = flat.rules[i].present;
        class_sid_arr[i] = strtab_add_len(&st, flat.rules[i].cls, flat.rules[i].cls_len);
        cycle_arr[i] = flat.rules[i].cycle;
    }
    emit_i32_arr(cf, "int32_t", "k_parent", parent_arr, nr, 16);
    emit_u32_arr(cf, "uint32_t", "k_present", present_arr, nr, 8);
    emit_u32_arr(cf, "uint32_t", "k_class_sid", class_sid_arr, nr, 16);
    emit_u8_arr(cf, "uint8_t", "k_cycle", cycle_arr, nr, 32);
    fputc('\n', cf);
    free(parent_arr); free(present_arr); free(class_sid_arr); free(cycle_arr);

    int32_t *tmp_i32 = xmalloc((nr ? nr : 1) * sizeof(int32_t));
    char namebuf[256];
    for (int k = 0; k < ND_NINT_KEYS; k++) {
        char *fn = make_ident(k_nd_int_keys[k]);
        for (size_t i = 0; i < nr; i++) tmp_i32[i] = flat.rules[i].ints[k];
        snprintf(namebuf, sizeof(namebuf), "k_%s", fn);
        emit_i32_arr(cf, "int32_t", namebuf, tmp_i32, nr, 16);
        free(fn);
    }
    fputc('\n', cf);

    for (size_t i = 0; i < nr; i++) tmp_i32[i] = flat.rules[i].condition;
    emit_i32_arr(cf, "int32_t", "k_condition", tmp_i32, nr, 16);
    for (size_t i = 0; i < nr; i++) tmp_i32[i] = flat.rules[i].dummy;
    emit_i32_arr(cf, "int32_t", "k_dummy_condition", tmp_i32, nr, 16);
    fputc('\n', cf);

    for (int k = 0; k < ND_NNESTED_KEYS; k++) {
        char *fn = make_ident(k_nd_nested_keys[k]);
        for (size_t i = 0; i < nr; i++) tmp_i32[i] = flat.rules[i].nested[k];
        snprintf(namebuf, sizeof(namebuf), "k_%s", fn);
        emit_i32_arr(cf, "int32_t", namebuf, tmp_i32, nr, 16);
        free(fn);
    }
    fputc('\n', cf);
    free(tmp_i32);

    size_t drop_tot = 0, opt_tot = 0, child_tot = 0, chain_tot = 0;
    for (size_t i = 0; i < nr; i++) {
        drop_tot += flat.rules[i].n_drop_ids;
        opt_tot += flat.rules[i].n_options;
        child_tot += flat.rules[i].n_children;
        chain_tot += flat.rules[i].n_chained;
    }
    int32_t *drop_pool = xmalloc((drop_tot ? drop_tot : 1) * sizeof(int32_t));
    uint32_t *drop_off = xmalloc((nr ? nr : 1) * sizeof(uint32_t));
    uint32_t *drop_cnt = xmalloc((nr ? nr : 1) * sizeof(uint32_t));
    int32_t *opt_pool = xmalloc((opt_tot ? opt_tot : 1) * sizeof(int32_t));
    uint32_t *opt_off = xmalloc((nr ? nr : 1) * sizeof(uint32_t));
    uint32_t *opt_cnt = xmalloc((nr ? nr : 1) * sizeof(uint32_t));
    int32_t *child_pool = xmalloc((child_tot ? child_tot : 1) * sizeof(int32_t));
    uint32_t *child_off = xmalloc((nr ? nr : 1) * sizeof(uint32_t));
    uint32_t *child_cnt = xmalloc((nr ? nr : 1) * sizeof(uint32_t));
    uint8_t *chain_hide = xmalloc(chain_tot ? chain_tot : 1);
    uint32_t *chain_kind = xmalloc((chain_tot ? chain_tot : 1) * sizeof(uint32_t));
    int32_t *chain_rule = xmalloc((chain_tot ? chain_tot : 1) * sizeof(int32_t));
    uint32_t *chain_off = xmalloc((nr ? nr : 1) * sizeof(uint32_t));
    uint32_t *chain_cnt = xmalloc((nr ? nr : 1) * sizeof(uint32_t));

    size_t dw = 0, ow = 0, chw = 0, cnw = 0;
    for (size_t i = 0; i < nr; i++) {
        const nd_rule_t *r = &flat.rules[i];
        drop_off[i] = (uint32_t)dw;
        drop_cnt[i] = (uint32_t)r->n_drop_ids;
        if (r->n_drop_ids > 0) {
            memcpy(drop_pool + dw, r->drop_ids, r->n_drop_ids * sizeof(int32_t));
            dw += r->n_drop_ids;
        }
        opt_off[i] = (uint32_t)ow;
        opt_cnt[i] = (uint32_t)r->n_options;
        if (r->n_options > 0) {
            memcpy(opt_pool + ow, r->options, r->n_options * sizeof(int32_t));
            ow += r->n_options;
        }
        child_off[i] = (uint32_t)chw;
        child_cnt[i] = (uint32_t)r->n_children;
        if (r->n_children > 0) {
            memcpy(child_pool + chw, r->children, r->n_children * sizeof(int32_t));
            chw += r->n_children;
        }
        chain_off[i] = (uint32_t)cnw;
        chain_cnt[i] = (uint32_t)r->n_chained;
        for (size_t j = 0; j < r->n_chained; j++) {
            chain_hide[cnw] = r->chained[j].hide;
            chain_kind[cnw] = strtab_add_len(&st, r->chained[j].kind, r->chained[j].kind_len);
            chain_rule[cnw] = r->chained[j].child;
            cnw++;
        }
    }
    emit_i32_arr(cf, "int32_t", "k_drop_ids_pool", drop_pool, drop_tot, 16);
    emit_u32_arr(cf, "uint32_t", "k_drop_ids_off", drop_off, nr, 16);
    emit_u32_arr(cf, "uint32_t", "k_drop_ids_count", drop_cnt, nr, 16);
    emit_i32_arr(cf, "int32_t", "k_options_pool", opt_pool, opt_tot, 16);
    emit_u32_arr(cf, "uint32_t", "k_options_off", opt_off, nr, 16);
    emit_u32_arr(cf, "uint32_t", "k_options_count", opt_cnt, nr, 16);
    emit_i32_arr(cf, "int32_t", "k_child_pool", child_pool, child_tot, 16);
    emit_u32_arr(cf, "uint32_t", "k_child_off", child_off, nr, 16);
    emit_u32_arr(cf, "uint32_t", "k_child_count", child_cnt, nr, 16);
    emit_u8_arr(cf, "uint8_t", "k_chain_hide", chain_hide, chain_tot, 32);
    emit_u32_arr(cf, "uint32_t", "k_chain_kind_sid", chain_kind, chain_tot, 16);
    emit_i32_arr(cf, "int32_t", "k_chain_rule", chain_rule, chain_tot, 16);
    emit_u32_arr(cf, "uint32_t", "k_chained_off", chain_off, nr, 16);
    emit_u32_arr(cf, "uint32_t", "k_chained_count", chain_cnt, nr, 16);
    fputc('\n', cf);
    free(drop_pool); free(drop_off); free(drop_cnt);
    free(opt_pool); free(opt_off); free(opt_cnt);
    free(child_pool); free(child_off); free(child_cnt);
    free(chain_hide); free(chain_kind); free(chain_rule); free(chain_off); free(chain_cnt);

    size_t nc = flat.n_conds;
    uint32_t *c_cls = xmalloc((nc ? nc : 1) * sizeof(uint32_t));
    uint32_t *c_desc = xmalloc((nc ? nc : 1) * sizeof(uint32_t));
    uint8_t *c_hname = xmalloc(nc ? nc : 1);
    uint32_t *c_name = xmalloc((nc ? nc : 1) * sizeof(uint32_t));
    uint8_t *c_hwave = xmalloc(nc ? nc : 1);
    int32_t *c_wave = xmalloc((nc ? nc : 1) * sizeof(int32_t));
    for (size_t i = 0; i < nc; i++) {
        c_cls[i] = strtab_add_len(&st, flat.conds[i].cls, flat.conds[i].cls_len);
        c_desc[i] = strtab_add_len(&st, flat.conds[i].desc, flat.conds[i].desc_len);
        c_hname[i] = flat.conds[i].has_needed_name;
        c_name[i] = flat.conds[i].has_needed_name
                        ? strtab_add_len(&st, flat.conds[i].needed_name, flat.conds[i].needed_name_len)
                        : 0;
        c_hwave[i] = flat.conds[i].has_needed_wave;
        c_wave[i] = flat.conds[i].has_needed_wave ? flat.conds[i].needed_wave : 0;
    }
    emit_u32_arr(cf, "uint32_t", "k_cond_class_sid", c_cls, nc, 16);
    emit_u32_arr(cf, "uint32_t", "k_cond_desc_sid", c_desc, nc, 16);
    emit_u8_arr(cf, "uint8_t", "k_cond_has_needed_name", c_hname, nc, 32);
    emit_u32_arr(cf, "uint32_t", "k_cond_needed_name_sid", c_name, nc, 16);
    emit_u8_arr(cf, "uint8_t", "k_cond_has_needed_wave", c_hwave, nc, 32);
    emit_i32_arr(cf, "int32_t", "k_cond_needed_wave", c_wave, nc, 16);
    fputc('\n', cf);
    free(c_cls); free(c_desc); free(c_hname); free(c_name); free(c_hwave); free(c_wave);

    fputs("int tr_npc_drops_count(void)\n"
          "{\n"
          "    return TR_NPC_DROPS_COUNT;\n"
          "}\n\n"
          "int tr_npc_drops_rule_count(void)\n"
          "{\n"
          "    return TR_NPC_DROPS_RULE_COUNT;\n"
          "}\n\n"
          "const char *tr_npc_drops_dump_sha256(void)\n"
          "{\n"
          "    return TR_NPC_DROPS_DUMP_SHA256;\n"
          "}\n\n"
          "int tr_npc_drops_row_ok(int row)\n"
          "{\n"
          "    return row >= 0 && row < TR_NPC_DROPS_COUNT;\n"
          "}\n\n"
          "int tr_npc_drops_rule_ok(int rule)\n"
          "{\n"
          "    return rule >= 0 && rule < TR_NPC_DROPS_RULE_COUNT;\n"
          "}\n\n"
          "static int npc_drops_row_slot_ok(int row, int i, const uint32_t *counts)\n"
          "{\n"
          "    if (!tr_npc_drops_row_ok(row) || i < 0)\n"
          "        return 0;\n"
          "    return (uint32_t)i < counts[row];\n"
          "}\n\n"
          "static int npc_drops_rule_slot_ok(int rule, int i, const uint32_t *counts)\n"
          "{\n"
          "    if (!tr_npc_drops_rule_ok(rule) || i < 0)\n"
          "        return 0;\n"
          "    return (uint32_t)i < counts[rule];\n"
          "}\n\n"
          "static const char *npc_drops_str(uint32_t sid)\n"
          "{\n"
          "    return k_str + k_str_off[sid];\n"
          "}\n\n"
          "static int npc_drops_cond_ok(int32_t cond)\n"
          "{\n"
          "    return cond >= 0 && cond < TR_NPC_DROPS_CONDITION_COUNT;\n"
          "}\n\n"
          "int32_t tr_npc_drops_id(int row)\n"
          "{\n"
          "    if (!tr_npc_drops_row_ok(row))\n"
          "        return 0;\n"
          "    return k_id[row];\n"
          "}\n\n"
          "int tr_npc_drops_rules_count(int row)\n"
          "{\n"
          "    if (!tr_npc_drops_row_ok(row))\n"
          "        return 0;\n"
          "    return (int)k_rules_count[row];\n"
          "}\n\n"
          "int32_t tr_npc_drops_rules_at(int row, int i)\n"
          "{\n"
          "    if (!npc_drops_row_slot_ok(row, i, k_rules_count))\n"
          "        return -1;\n"
          "    return k_rules_pool[k_rules_off[row] + (uint32_t)i];\n"
          "}\n\n"
          "int32_t tr_npc_drops_rule_parent(int rule)\n"
          "{\n"
          "    if (!tr_npc_drops_rule_ok(rule))\n"
          "        return -1;\n"
          "    return k_parent[rule];\n"
          "}\n\n"
          "int tr_npc_drops_rule_children_count(int rule)\n"
          "{\n"
          "    if (!tr_npc_drops_rule_ok(rule))\n"
          "        return 0;\n"
          "    return (int)k_child_count[rule];\n"
          "}\n\n"
          "int32_t tr_npc_drops_rule_child_at(int rule, int i)\n"
          "{\n"
          "    if (!npc_drops_rule_slot_ok(rule, i, k_child_count))\n"
          "        return -1;\n"
          "    return k_child_pool[k_child_off[rule] + (uint32_t)i];\n"
          "}\n\n"
          "int tr_npc_drops_known_key_count(void)\n"
          "{\n"
          "    return TR_NPC_DROPS_K_COUNT;\n"
          "}\n\n"
          "const char *tr_npc_drops_known_key_at(int k)\n"
          "{\n"
          "    if (k < 0 || k >= TR_NPC_DROPS_K_COUNT)\n"
          "        return 0;\n"
          "    return npc_drops_str(k_key_sid[k]);\n"
          "}\n\n"
          "int tr_npc_drops_rule_has(int rule, int k)\n"
          "{\n"
          "    if (!tr_npc_drops_rule_ok(rule) || k < 0 || k >= TR_NPC_DROPS_K_COUNT)\n"
          "        return 0;\n"
          "    return (int)((k_present[rule] >> (unsigned)k) & 1u);\n"
          "}\n\n"
          "const char *tr_npc_drops_rule_class(int rule)\n"
          "{\n"
          "    if (!tr_npc_drops_rule_ok(rule))\n"
          "        return 0;\n"
          "    return npc_drops_str(k_class_sid[rule]);\n"
          "}\n\n"
          "int tr_npc_drops_rule_cycle(int rule)\n"
          "{\n"
          "    if (!tr_npc_drops_rule_ok(rule))\n"
          "        return 0;\n"
          "    return (int)k_cycle[rule];\n"
          "}\n\n", cf);

    for (int k = 0; k < ND_NINT_KEYS; k++) {
        char *fn = make_ident(k_nd_int_keys[k]);
        fprintf(cf,
                "int32_t tr_npc_drops_rule_%s(int rule)\n"
                "{\n"
                "    if (!tr_npc_drops_rule_ok(rule))\n"
                "        return 0;\n"
                "    return k_%s[rule];\n"
                "}\n\n", fn, fn);
        free(fn);
    }

    fputs("int tr_npc_drops_rule_drop_ids_count(int rule)\n"
          "{\n"
          "    if (!tr_npc_drops_rule_ok(rule))\n"
          "        return 0;\n"
          "    return (int)k_drop_ids_count[rule];\n"
          "}\n\n"
          "int32_t tr_npc_drops_rule_drop_ids_at(int rule, int i)\n"
          "{\n"
          "    if (!npc_drops_rule_slot_ok(rule, i, k_drop_ids_count))\n"
          "        return 0;\n"
          "    return k_drop_ids_pool[k_drop_ids_off[rule] + (uint32_t)i];\n"
          "}\n\n"
          "int tr_npc_drops_rule_chained_count(int rule)\n"
          "{\n"
          "    if (!tr_npc_drops_rule_ok(rule))\n"
          "        return 0;\n"
          "    return (int)k_chained_count[rule];\n"
          "}\n\n"
          "int tr_npc_drops_rule_chained_hide_loot_report(int rule, int i)\n"
          "{\n"
          "    if (!npc_drops_rule_slot_ok(rule, i, k_chained_count))\n"
          "        return 0;\n"
          "    return (int)k_chain_hide[k_chained_off[rule] + (uint32_t)i];\n"
          "}\n\n"
          "const char *tr_npc_drops_rule_chained_kind(int rule, int i)\n"
          "{\n"
          "    uint32_t sid;\n"
          "    if (!npc_drops_rule_slot_ok(rule, i, k_chained_count))\n"
          "        return 0;\n"
          "    sid = k_chain_kind_sid[k_chained_off[rule] + (uint32_t)i];\n"
          "    return npc_drops_str(sid);\n"
          "}\n\n"
          "int32_t tr_npc_drops_rule_chained_rule(int rule, int i)\n"
          "{\n"
          "    if (!npc_drops_rule_slot_ok(rule, i, k_chained_count))\n"
          "        return -1;\n"
          "    return k_chain_rule[k_chained_off[rule] + (uint32_t)i];\n"
          "}\n\n"
          "int tr_npc_drops_rule_options_count(int rule)\n"
          "{\n"
          "    if (!tr_npc_drops_rule_ok(rule))\n"
          "        return 0;\n"
          "    return (int)k_options_count[rule];\n"
          "}\n\n"
          "int32_t tr_npc_drops_rule_options_at(int rule, int i)\n"
          "{\n"
          "    if (!npc_drops_rule_slot_ok(rule, i, k_options_count))\n"
          "        return -1;\n"
          "    return k_options_pool[k_options_off[rule] + (uint32_t)i];\n"
          "}\n\n", cf);

    for (int k = 0; k < ND_NNESTED_KEYS; k++) {
        char *fn = make_ident(k_nd_nested_keys[k]);
        fprintf(cf,
                "int32_t tr_npc_drops_rule_%s(int rule)\n"
                "{\n"
                "    if (!tr_npc_drops_rule_ok(rule))\n"
                "        return -1;\n"
                "    return k_%s[rule];\n"
                "}\n\n", fn, fn);
        free(fn);
    }

    nd_emit_cond_accessors(cf, "tr_npc_drops_rule_condition", "k_condition", 1);
    nd_emit_cond_accessors(cf, "tr_npc_drops_rule_dummy_condition", "k_dummy_condition", 0);

    fprintf(cf, "_Static_assert(TR_NPC_DROPS_COUNT == %zu, \"TR_NPC_DROPS_COUNT\");\n", nrows);
    fprintf(cf, "_Static_assert(TR_NPC_DROPS_RULE_COUNT == %zu, \"TR_NPC_DROPS_RULE_COUNT\");\n", flat.n_rules);
    fprintf(cf, "_Static_assert(TR_NPC_DROPS_CONDITION_COUNT == %zu, \"TR_NPC_DROPS_CONDITION_COUNT\");\n", flat.n_conds);
    fprintf(cf, "_Static_assert(TR_NPC_DROPS_K_COUNT == %d, \"TR_NPC_DROPS_K_COUNT\");\n", ND_NRULE_KEYS);
    fclose(cf);

    tg_write_if_changed(out_h, hbuf, hlen);
    tg_write_if_changed(out_c, cbuf, clen);
    printf("PASS gen_npc_drops rows=%zu rules=%zu conditions=%zu sha256=%s header=%s source=%s\n",
           nrows, flat.n_rules, flat.n_conds, sha, out_h, out_c);

    free(hbuf); free(cbuf);
    free(str_blob); free(str_off);
    strtab_free(&st);
    for (size_t i = 0; i < flat.n_rules; i++) {
        free(flat.rules[i].chained);
        free(flat.rules[i].drop_ids);
        free(flat.rules[i].options);
        free(flat.rules[i].children);
    }
    free(flat.rules);
    free(flat.conds);
    for (size_t i = 0; i < nrows; i++) free(flat.roots[i]);
    free(flat.roots);
    free(flat.n_roots);
    free(flat.ids);
    free(keys);
    free(rows);
    jarena_free(&arena);
    return 0;
}

/* ========================================================================= */
/* main                                                                      */
/* ========================================================================= */

int main(int argc, char **argv)
{
    (void)tg_snake;
    (void)tg_is_f32;
    (void)tg_is_f64;
    (void)tg_parse_f32_bits;
    (void)tg_parse_f64_bits;
    (void)tg_choose_int_ctype;
    (void)tg_pack_bits;
    (void)tg_emit_i64_array;
    (void)tg_emit_u8_array;
    (void)tg_emit_u32_hex_array;
    (void)tg_emit_u64_hex_array;
    if (argc < 2) {
        fprintf(stderr, "usage: gen_world_tables <recipes|main-static|npc-drops> ...\n");
        return 2;
    }
    if (strcmp(argv[1], "recipes") == 0) return cmd_recipes(argc - 2, argv + 2);
    if (strcmp(argv[1], "main-static") == 0) return cmd_main_static(argc - 2, argv + 2);
    if (strcmp(argv[1], "npc-drops") == 0) return cmd_npc_drops(argc - 2, argv + 2);
    fprintf(stderr, "gen_world_tables: unknown command %s\n", argv[1]);
    return 2;
}
