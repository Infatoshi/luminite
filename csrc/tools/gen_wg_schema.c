/* gen_wg_schema.c: Standalone C11 port of sim/worldgen/gen_schema_inc.py.
 *
 * Usage:
 *   gen_wg_schema MAP.json SCHEMA.bin OUTDIR [PACKED_DIR]
 *   gen_wg_schema selftest MAP.json SCHEMA.bin PACKED_DIR
 *
 * Emits schema_bind.inc, schema_writable.inc, schema_unobserved_writable.inc,
 * and schema_invariant.inc into OUTDIR, byte-identical to gen_schema_inc.py.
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
#include <stdarg.h>
#include <sys/stat.h>

/* ==== Constants ==== */

static const char *const k_section_files[6] = {
    "world_globals.bin",
    "generation_globals.bin",
    "structures.bin",
    "collections.bin",
    "work.bin",
    "random.bin",
};

static int section_name_to_idx(const char *s)
{
    if (strcmp(s, "world_globals") == 0) return 0;
    if (strcmp(s, "generation_globals") == 0) return 1;
    if (strcmp(s, "structures") == 0) return 2;
    if (strcmp(s, "collections") == 0) return 3;
    if (strcmp(s, "work") == 0) return 4;
    if (strcmp(s, "random") == 0) return 5;
    return -1;
}

static const char *const k_required_array_stores[3] = {
    "GenVars.tunnelX",
    "GenVars.mCaveX",
    "GenVars.mCaveY",
};

static int is_packed_only_name(const char *s)
{
    return strcmp(s, "WorldGen._postGenActions.Count") == 0;
}

static int is_rng_object_name(const char *s)
{
    return strcmp(s, "Main._rand") == 0 || strcmp(s, "WorldGen._genRand") == 0;
}

#define COUNTED_TILES_CLR \
    "System.Collections.Generic.Dictionary`2[[Microsoft.Xna.Framework.Point, FNA, " \
    "Version=23.10.0.0, Culture=neutral, PublicKeyToken=null],[System.Boolean, " \
    "System.Private.CoreLib, Version=8.0.0.0, Culture=neutral, " \
    "PublicKeyToken=7cec85d7bea7798e]]"

#define CELEBRATING_NPCS_CLR \
    "System.Collections.Generic.List`1[[System.Int32, " \
    "System.Private.CoreLib, Version=8.0.0.0, Culture=neutral, " \
    "PublicKeyToken=7cec85d7bea7798e]]"

typedef struct {
    const char *kind_name;
    uint8_t schema_kind;
    const char *clr;
} bind_type_spec_t;

static const bind_type_spec_t k_bind_schema_types[] = {
    {"SB_BOOL",              1,  "System.Boolean"},
    {"SB_U16",               5,  "System.UInt16"},
    {"SB_I32",               6,  "System.Int32"},
    {"SB_F32",               10, "System.Single"},
    {"SB_F64",               11, "System.Double"},
    {"SB_I32_ARR",           14, "System.Int32[]"},
    {"SB_I32_PTR_ARR",       14, "System.Int32[]"},
    {"SB_LIQUID_ARR",        14, "Terraria.Liquid[]"},
    {"SB_LIQUID_BUFFER_ARR", 14, "Terraria.LiquidBuffer[]"},
    {"SB_CHEST_ARR",         14, "Terraria.Chest[]"},
    {"SB_NPC_ARR",           14, "Terraria.NPC[]"},
    {"SB_I32_2D",            14, "System.Int32[,]"},
    {"SB_DICT_POINT_BOOL",   18, COUNTED_TILES_CLR},
    {"SB_POINT_ARR",         14, "Microsoft.Xna.Framework.Point[]"},
    {"SB_I32_LIST",          15, CELEBRATING_NPCS_CLR},
};

static const bind_type_spec_t *find_bind_type(const char *kind)
{
    if (!kind) return NULL;
    size_t n = sizeof(k_bind_schema_types) / sizeof(k_bind_schema_types[0]);
    for (size_t i = 0; i < n; i++) {
        if (strcmp(k_bind_schema_types[i].kind_name, kind) == 0)
            return &k_bind_schema_types[i];
    }
    return NULL;
}

typedef struct {
    const char *name;
    int bind_section;
    const char *schema_section_name;
    const char *kind;
    const char *clr;
} skipped_packed_spec_t;

static const skipped_packed_spec_t k_skipped_packed_writable[2] = {
    {"Main.liquid",       4, "world_globals", "SB_LIQUID_ARR",        "Terraria.Liquid[]"},
    {"Main.liquidBuffer", 4, "world_globals", "SB_LIQUID_BUFFER_ARR", "Terraria.LiquidBuffer[]"},
};

typedef struct {
    const char *name;
    int section;
    const char *kind;
} required_obj_bind_t;

static const required_obj_bind_t k_required_object_binds[4] = {
    {"Main.chest",            3, "SB_CHEST_ARR"},
    {"Main.npc",              3, "SB_NPC_ARR"},
    {"WorldGen.trapDiag",     0, "SB_I32_2D"},
    {"WorldGen.CountedTiles", 0, "SB_DICT_POINT_BOOL"},
};

/* ==== Error helpers ==== */

static void die_msg(const char *fmt, ...)
{
    va_list ap;
    fputs("FAIL gen_schema_inc: ", stderr);
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fputc('\n', stderr);
    exit(1);
}

static int set_err(char *err, size_t cap, const char *fmt, ...)
{
    if (err && cap > 0) {
        int n = snprintf(err, cap, "FAIL gen_schema_inc: ");
        if (n < 0) n = 0;
        if ((size_t)n < cap) {
            va_list ap;
            va_start(ap, fmt);
            vsnprintf(err + n, cap - (size_t)n, fmt, ap);
            va_end(ap);
        }
    }
    return -1;
}

/* ==== Dynamic string buffer ==== */

typedef struct {
    char *data;
    size_t len;
    size_t cap;
} sbuf_t;

static void sb_reserve(sbuf_t *b, size_t extra)
{
    if (b->len + extra + 1 <= b->cap) return;
    size_t ncap = b->cap ? b->cap * 2 : 4096;
    while (ncap < b->len + extra + 1) ncap *= 2;
    char *p = realloc(b->data, ncap);
    if (!p) die_msg("out of memory");
    b->data = p;
    b->cap = ncap;
}

static void sb_append_mem(sbuf_t *b, const char *s, size_t n)
{
    sb_reserve(b, n);
    memcpy(b->data + b->len, s, n);
    b->len += n;
    b->data[b->len] = 0;
}

static void sb_append_str(sbuf_t *b, const char *s)
{
    sb_append_mem(b, s, strlen(s));
}

static void sb_append_ch(sbuf_t *b, char c)
{
    sb_reserve(b, 1);
    b->data[b->len++] = c;
    b->data[b->len] = 0;
}

static void sb_append_c_escaped(sbuf_t *b, const char *s)
{
    for (const char *p = s; *p; p++) {
        if (*p == '\\' || *p == '"') sb_append_ch(b, '\\');
        sb_append_ch(b, *p);
    }
}

static void sb_appendf(sbuf_t *b, const char *fmt, ...)
{
    va_list ap, ap2;
    va_start(ap, fmt);
    va_copy(ap2, ap);
    int n = vsnprintf(NULL, 0, fmt, ap);
    va_end(ap);
    if (n < 0) {
        va_end(ap2);
        die_msg("vsnprintf failed");
    }
    sb_reserve(b, (size_t)n);
    vsnprintf(b->data + b->len, (size_t)n + 1, fmt, ap2);
    va_end(ap2);
    b->len += (size_t)n;
}

/* ==== Binary readers ==== */

typedef struct {
    const unsigned char *data;
    size_t len;
    size_t off;
} bin_reader_t;

static uint32_t rd_u32(bin_reader_t *r)
{
    if (r->off + 4 > r->len) die_msg("truncated u32");
    const unsigned char *p = r->data + r->off;
    r->off += 4;
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static int32_t rd_i32(bin_reader_t *r)
{
    if (r->off + 4 > r->len) die_msg("truncated i32");
    uint32_t u = rd_u32(r);
    return (int32_t)u;
}

static uint8_t rd_u8(bin_reader_t *r)
{
    if (r->off >= r->len) die_msg("truncated u8");
    return r->data[r->off++];
}

static char *rd_str(jarena_t *a, bin_reader_t *r)
{
    int32_t n = rd_i32(r);
    if (n < 0 || r->off + (size_t)n > r->len) die_msg("truncated string");
    char *s = jarena_strndup(a, (const char *)(r->data + r->off), (size_t)n);
    r->off += (size_t)n;
    return s;
}

/* ==== Schema binary loader ==== */

typedef struct {
    char *path;
    int section; /* -1 if unsupported */
    char *section_name;
    char *decl;
    char *field_name;
    char *clr;
    uint8_t kind;
    uint8_t action;
    uint8_t is_static;
    char *reason;
    char *evidence;
} schema_field_t;

typedef struct {
    schema_field_t *items;
    size_t n;
    char digest[65];
    uint32_t include_count;
    uint32_t skip_count;
} schema_db_t;

static int cmp_schema_field(const void *a, const void *b)
{
    const schema_field_t *fa = (const schema_field_t *)a;
    const schema_field_t *fb = (const schema_field_t *)b;
    return strcmp(fa->path, fb->path);
}

static const schema_field_t *schema_find(const schema_db_t *db, const char *path)
{
    schema_field_t key;
    key.path = (char *)path;
    return (const schema_field_t *)bsearch(&key, db->items, db->n, sizeof(schema_field_t), cmp_schema_field);
}

static void load_schema_bin(jarena_t *a, const char *schema_bin_path, schema_db_t *db)
{
    memset(db, 0, sizeof(*db));
    size_t len = 0;
    char *buf = tg_read_file(schema_bin_path, &len);
    tg_sha256_hex(buf, len, db->digest);

    bin_reader_t r = {(const unsigned char *)buf, len, 0};
    uint32_t magic = rd_u32(&r);
    uint32_t fmt = rd_u32(&r);
    uint32_t schema_ver = rd_u32(&r);
    uint32_t field_count = rd_u32(&r);
    uint32_t include_count = rd_u32(&r);
    uint32_t skip_count = rd_u32(&r);
    (void)rd_u32(&r); /* census_read */
    (void)rd_u32(&r); /* census_method */

    if (magic != 0x53434D4Cu || fmt != 2u || schema_ver != 1u)
        die_msg("bad schema header");

    db->n = field_count;
    db->include_count = include_count;
    db->skip_count = skip_count;
    db->items = field_count ? jarena_alloc(a, field_count * sizeof(schema_field_t)) : NULL;

    for (uint32_t i = 0; i < field_count; i++) {
        schema_field_t *f = &db->items[i];
        f->path = rd_str(a, &r);
        f->section_name = rd_str(a, &r);
        f->section = section_name_to_idx(f->section_name);
        f->decl = rd_str(a, &r);
        f->field_name = rd_str(a, &r);
        f->clr = rd_str(a, &r);
        f->kind = rd_u8(&r);
        f->action = rd_u8(&r);
        f->is_static = rd_u8(&r);
        f->reason = rd_str(a, &r);
        f->evidence = rd_str(a, &r);
        if (f->action != 0 && f->action != 1)
            die_msg("bad schema action %u for %s", (unsigned)f->action, f->path);
    }

    if (include_count + skip_count != field_count)
        die_msg("schema include/skip counts do not cover all fields");

    free(buf);

    if (db->n > 1) {
        qsort(db->items, db->n, sizeof(schema_field_t), cmp_schema_field);
        for (size_t i = 1; i < db->n; i++) {
            if (strcmp(db->items[i - 1].path, db->items[i].path) == 0)
                die_msg("duplicate schema.bin path %s", db->items[i].path);
        }
    }
}

/* ==== Key set (name, section) ==== */

typedef struct {
    const char *name;
    int section;
} ns_key_t;

typedef struct {
    ns_key_t *items;
    size_t n;
    size_t cap;
} keyset_t;

static int cmp_ns_key(const void *a, const void *b)
{
    const ns_key_t *ka = (const ns_key_t *)a;
    const ns_key_t *kb = (const ns_key_t *)b;
    int c = strcmp(ka->name, kb->name);
    if (c != 0) return c;
    return (ka->section > kb->section) - (ka->section < kb->section);
}

static void ks_push(keyset_t *ks, const char *name, int section)
{
    if (ks->n == ks->cap) {
        ks->cap = ks->cap ? ks->cap * 2 : 64;
        ks->items = realloc(ks->items, ks->cap * sizeof(ns_key_t));
        if (!ks->items) die_msg("out of memory");
    }
    ks->items[ks->n].name = name;
    ks->items[ks->n].section = section;
    ks->n++;
}

static void ks_sort(keyset_t *ks)
{
    if (ks->n > 1)
        qsort(ks->items, ks->n, sizeof(ns_key_t), cmp_ns_key);
}

static int ks_has(const keyset_t *ks, const char *name, int section)
{
    if (ks->n == 0) return 0;
    ns_key_t k = {name, section};
    return bsearch(&k, ks->items, ks->n, sizeof(ns_key_t), cmp_ns_key) != NULL;
}

static const char *ks_first_overlap(const keyset_t *a, const keyset_t *b)
{
    /* Both a and b are sorted ascending by (name, section). */
    size_t i = 0, j = 0;
    while (i < a->n && j < b->n) {
        int c = cmp_ns_key(&a->items[i], &b->items[j]);
        if (c == 0) return a->items[i].name;
        if (c < 0) i++;
        else j++;
    }
    return NULL;
}

static void ks_free(keyset_t *ks)
{
    free(ks->items);
    ks->items = NULL;
    ks->n = 0;
    ks->cap = 0;
}

/* ==== Packed sections loader ==== */

typedef struct {
    char **names[6];
    size_t counts[6];
    keyset_t keys;
} packed_db_t;

static void load_packed_dir(jarena_t *a, const char *packed_dir, packed_db_t *pdb)
{
    memset(pdb, 0, sizeof(*pdb));
    size_t dlen = strlen(packed_dir);
    for (int s = 0; s < 6; s++) {
        const char *fname = k_section_files[s];
        size_t flen = dlen + 1 + strlen(fname) + 1;
        char *fpath = malloc(flen);
        if (!fpath) die_msg("out of memory");
        snprintf(fpath, flen, "%s/%s", packed_dir, fname);

        size_t len = 0;
        char *buf = tg_read_file(fpath, &len);
        free(fpath);

        bin_reader_t r = {(const unsigned char *)buf, len, 0};
        uint32_t mag = rd_u32(&r);
        uint32_t ver = rd_u32(&r);
        int32_t cnt = rd_i32(&r);
        if (mag != 0x31474D4Cu || ver != 1u || cnt < 0)
            die_msg("bad packed section %s", fname);

        pdb->counts[s] = (size_t)cnt;
        pdb->names[s] = cnt ? jarena_alloc(a, (size_t)cnt * sizeof(char *)) : NULL;

        keyset_t seen = {0};
        for (int32_t i = 0; i < cnt; i++) {
            char *name = rd_str(a, &r);
            int32_t plen = rd_i32(&r);
            if (plen < 0 || r.off + (size_t)plen > r.len)
                die_msg("bad packed payload %s", fname);
            r.off += (size_t)plen;
            pdb->names[s][i] = name;
            ks_push(&seen, name, s);
            ks_push(&pdb->keys, name, s);
        }
        if (r.off != r.len)
            die_msg("trailing packed bytes %s", fname);

        ks_sort(&seen);
        for (size_t i = 1; i < seen.n; i++) {
            if (cmp_ns_key(&seen.items[i - 1], &seen.items[i]) == 0)
                die_msg("duplicate packed name %s in %s", seen.items[i].name, fname);
        }
        ks_free(&seen);
        free(buf);
    }
    ks_sort(&pdb->keys);
}

/* ==== JSON helpers ==== */

static int jval_is_truthy(const jval_t *v)
{
    if (!v) return 0;
    switch (v->type) {
        case J_NULL: return 0;
        case J_BOOL: return v->u.b != 0;
        case J_INT:  return v->u.i != 0;
        case J_NUM:  return strcmp(v->u.str.s, "0") != 0 && strcmp(v->u.str.s, "0.0") != 0;
        case J_STR:  return v->u.str.len > 0;
        case J_ARR:  return v->u.arr.n > 0;
        case J_OBJ:  return v->u.obj.n > 0;
    }
    return 0;
}

static int jval_to_int(const jval_t *v, int *out)
{
    if (!v) return 0;
    if (v->type == J_INT) {
        *out = (int)v->u.i;
        return 1;
    }
    if (v->type == J_BOOL) {
        *out = v->u.b ? 1 : 0;
        return 1;
    }
    if (v->type == J_STR && v->u.str.len > 0) {
        char *ep = NULL;
        errno = 0;
        long val = strtol(v->u.str.s, &ep, 10);
        if (!errno && ep && *ep == 0) {
            *out = (int)val;
            return 1;
        }
    }
    return 0;
}

static const char *jval_as_str(const jval_t *v, char *buf, size_t cap)
{
    if (!v) return "";
    switch (v->type) {
        case J_STR: return v->u.str.s;
        case J_INT: snprintf(buf, cap, "%lld", (long long)v->u.i); return buf;
        case J_NUM: return v->u.str.s;
        case J_BOOL: return v->u.b ? "True" : "False";
        case J_NULL: return "None";
        default: return "";
    }
}

/* ==== Validation ==== */

static const jval_t *require_list(const jval_t *mapping, const char *name, char *err, size_t ecap)
{
    const jval_t *rows = j_obj_get(mapping, name);
    if (!rows || rows->type != J_ARR || rows->u.arr.n == 0) {
        set_err(err, ecap, "mapping.%s must be a non-empty list", name);
        return NULL;
    }
    return rows;
}

static int check_unique(const jval_t *rows, const char *table, keyset_t *out_ks, char *err, size_t ecap)
{
    memset(out_ks, 0, sizeof(*out_ks));
    for (size_t i = 0; i < rows->u.arr.n; i++) {
        const jval_t *row = rows->u.arr.items[i];
        if (!row || row->type != J_OBJ) {
            ks_free(out_ks);
            return set_err(err, ecap, "%s[%zu] is not an object", table, i);
        }
        const jval_t *vname = j_obj_get(row, "name");
        const jval_t *vsec = j_obj_get(row, "section");
        if (!vname || !vsec) {
            ks_free(out_ks);
            return set_err(err, ecap, "%s[%zu] missing name/section", table, i);
        }
        const char *rname = (vname->type == J_STR) ? vname->u.str.s : "";
        if (jval_is_truthy(j_obj_get(row, "infer_from_census")) ||
            jval_is_truthy(j_obj_get(row, "infer_invariant_from_census_written"))) {
            ks_free(out_ks);
            return set_err(err, ecap, "%s %s infers class from census", table, rname);
        }
        if (j_obj_get(row, "class") != NULL) {
            ks_free(out_ks);
            return set_err(err, ecap, "%s %s has a nested class; table membership is the class", table, rname);
        }
        int sec = -1;
        if (!jval_to_int(vsec, &sec)) {
            ks_free(out_ks);
            return set_err(err, ecap, "%s %s bad section", table, rname);
        }
        if (vname->type != J_STR || vname->u.str.len == 0) {
            ks_free(out_ks);
            return set_err(err, ecap, "%s[%zu] empty name", table, i);
        }
        if (sec < 0 || sec > 5) {
            ks_free(out_ks);
            return set_err(err, ecap, "%s %s bad section", table, rname);
        }
        ks_push(out_ks, vname->u.str.s, sec);
    }
    ks_sort(out_ks);
    for (size_t i = 1; i < out_ks->n; i++) {
        if (cmp_ns_key(&out_ks->items[i - 1], &out_ks->items[i]) == 0) {
            const char *dup_name = out_ks->items[i].name;
            int dup_sec = out_ks->items[i].section;
            ks_free(out_ks);
            return set_err(err, ecap, "duplicate %s name %s section %d", table, dup_name, dup_sec);
        }
    }
    return 0;
}

static int validate(const jval_t *mapping, const schema_db_t *db,
                    const packed_db_t *packed, char *err, size_t ecap)
{
    if (!mapping || mapping->type != J_OBJ)
        return set_err(err, ecap, "mapping must be a JSON object");

    if (jval_is_truthy(j_obj_get(mapping, "infer_invariant_from_census_written")))
        return set_err(err, ecap, "refusing to infer invariant from census written=false");

    const jval_t *vwant = j_obj_get(mapping, "schema_sha256");
    if (!vwant || vwant->type != J_STR || strcmp(vwant->u.str.s, db->digest) != 0) {
        const char *got = (vwant && vwant->type == J_STR) ? vwant->u.str.s : "None";
        return set_err(err, ecap, "schema_sha256 mismatch mapping=%s schema.bin=%s", got, db->digest);
    }

    const jval_t *bind = require_list(mapping, "bind", err, ecap);
    if (!bind) return -1;
    const jval_t *writable = require_list(mapping, "writable", err, ecap);
    if (!writable) return -1;
    const jval_t *unobserved = require_list(mapping, "unobserved_writable", err, ecap);
    if (!unobserved) return -1;
    const jval_t *invariant = require_list(mapping, "invariant", err, ecap);
    if (!invariant) return -1;

    keyset_t bind_keys = {0}, wr_keys = {0}, un_keys = {0}, inv_keys = {0};
    int rc = 0;

    if (check_unique(bind, "bind", &bind_keys, err, ecap) != 0) { rc = -1; goto done; }
    if (check_unique(writable, "writable", &wr_keys, err, ecap) != 0) { rc = -1; goto done; }
    if (check_unique(unobserved, "unobserved_writable", &un_keys, err, ecap) != 0) { rc = -1; goto done; }
    if (check_unique(invariant, "invariant", &inv_keys, err, ecap) != 0) { rc = -1; goto done; }

    const char *ov = NULL;
    if ((ov = ks_first_overlap(&wr_keys, &un_keys)) != NULL) {
        rc = set_err(err, ecap, "writable/unobserved overlap %s", ov);
        goto done;
    }
    if ((ov = ks_first_overlap(&wr_keys, &inv_keys)) != NULL) {
        rc = set_err(err, ecap, "writable/invariant overlap %s", ov);
        goto done;
    }
    if ((ov = ks_first_overlap(&un_keys, &inv_keys)) != NULL) {
        rc = set_err(err, ecap, "unobserved/invariant overlap %s", ov);
        goto done;
    }
    if ((ov = ks_first_overlap(&bind_keys, &inv_keys)) != NULL) {
        rc = set_err(err, ecap, "bind/invariant overlap %s", ov);
        goto done;
    }

    const keyset_t *all_ks[4] = {&bind_keys, &wr_keys, &un_keys, &inv_keys};
    for (int t = 0; t < 4; t++) {
        for (size_t i = 0; i < all_ks[t]->n; i++) {
            const char *nm = all_ks[t]->items[i].name;
            if (!schema_find(db, nm) && !is_packed_only_name(nm)) {
                rc = set_err(err, ecap, "unknown schema name %s", nm);
                goto done;
            }
        }
    }

    const char *table_names[4] = {"bind", "writable", "unobserved_writable", "invariant"};
    const jval_t *table_arrs[4] = {bind, writable, unobserved, invariant};
    for (int t = 0; t < 4; t++) {
        const char *table = table_names[t];
        const jval_t *rows = table_arrs[t];
        for (size_t i = 0; i < rows->u.arr.n; i++) {
            const jval_t *row = rows->u.arr.items[i];
            const char *name = j_obj_get(row, "name")->u.str.s;
            int sec = 0;
            jval_to_int(j_obj_get(row, "section"), &sec);

            const schema_field_t *meta = schema_find(db, name);
            if (!meta) continue;
            if (meta->section < 0) {
                rc = set_err(err, ecap, "%s %s uses unsupported schema section %s",
                             table, name, meta->section_name);
                goto done;
            }
            int schema_section_match = (sec == meta->section);
            int skipped_native_match = ks_has(&un_keys, name, sec) && ks_has(&bind_keys, name, sec);
            int in_packed = packed ? ks_has(&packed->keys, name, sec) : 0;
            if (!schema_section_match && !in_packed && !skipped_native_match) {
                rc = set_err(err, ecap,
                             "%s %s section %d matches neither schema, packed data, nor an explicit skipped native binding",
                             table, name, sec);
                goto done;
            }
            int rng_object = is_rng_object_name(name) && sec == 5;
            if (schema_section_match && strcmp(table, "writable") == 0 && meta->action != 0 && !rng_object) {
                rc = set_err(err, ecap, "%s %s schema action is not Include", table, name);
                goto done;
            }
            if (rng_object && (meta->action != 1 || strcmp(table, "writable") != 0)) {
                rc = set_err(err, ecap, "%s must be a skipped writable RNG object", name);
                goto done;
            }
            if (schema_section_match && strcmp(table, "unobserved_writable") == 0 && meta->action != 1) {
                rc = set_err(err, ecap, "unobserved_writable %s schema action is not Skip", name);
                goto done;
            }
        }
    }

    for (size_t i = 0; i < bind->u.arr.n; i++) {
        const jval_t *row = bind->u.arr.items[i];
        const char *name = j_obj_get(row, "name")->u.str.s;
        int sec = 0;
        jval_to_int(j_obj_get(row, "section"), &sec);

        if (!ks_has(&wr_keys, name, sec) && !ks_has(&un_keys, name, sec)) {
            rc = set_err(err, ecap, "bind %s section %d is not writable or unobserved", name, sec);
            goto done;
        }
        const jval_t *vkind = j_obj_get(row, "kind");
        const bind_type_spec_t *bt = (vkind && vkind->type == J_STR) ? find_bind_type(vkind->u.str.s) : NULL;
        if (!bt) {
            rc = set_err(err, ecap, "bind %s missing kind", name);
            goto done;
        }
        if (!j_obj_get(row, "count") || !j_obj_get(row, "field")) {
            rc = set_err(err, ecap, "bind %s missing count/field", name);
            goto done;
        }
        const schema_field_t *meta = schema_find(db, name);
        if (!meta) {
            rc = set_err(err, ecap, "bind %s lacks schema metadata", name);
            goto done;
        }
        uint8_t expected_action = ks_has(&wr_keys, name, sec) ? 0 : 1;
        if (sec == meta->section && meta->action != expected_action) {
            rc = set_err(err, ecap, "bind %s schema action %u does not match mapped class",
                         name, (unsigned)meta->action);
            goto done;
        }
        if (meta->kind != bt->schema_kind || strcmp(meta->clr, bt->clr) != 0) {
            rc = set_err(err, ecap, "bind %s type %s does not match schema kind=%u clr=%s",
                         name, vkind->u.str.s, (unsigned)meta->kind, meta->clr);
            goto done;
        }
    }

    for (size_t i = 0; i < un_keys.n; i++) {
        if (!ks_has(&bind_keys, un_keys.items[i].name, un_keys.items[i].section)) {
            rc = set_err(err, ecap, "unobserved %s section %d lacks a bind row",
                         un_keys.items[i].name, un_keys.items[i].section);
            goto done;
        }
    }

    const jval_t *audit = j_obj_get(mapping, "source_audit");
    if (!audit || audit->type != J_OBJ) {
        rc = set_err(err, ecap, "source_audit missing");
        goto done;
    }
    for (size_t a_i = 0; a_i < 3; a_i++) {
        const char *name = k_required_array_stores[a_i];
        const jval_t *ev = j_obj_get(audit, name);
        if (!ev || ev->type != J_OBJ) {
            rc = set_err(err, ecap, "source_audit missing for %s", name);
            goto done;
        }
        const jval_t *sk = j_obj_get(ev, "store_kind");
        if (!sk || sk->type != J_STR || strcmp(sk->u.str.s, "array_element_store") != 0) {
            rc = set_err(err, ecap, "source_audit %s must record array_element_store", name);
            goto done;
        }
        const jval_t *cw = j_obj_get(ev, "census_written");
        if (!cw || cw->type != J_BOOL || cw->u.b != 0) {
            rc = set_err(err, ecap, "source_audit %s must record census_written=false", name);
            goto done;
        }
        if (!jval_is_truthy(j_obj_get(ev, "stores"))) {
            rc = set_err(err, ecap, "source_audit %s missing stores", name);
            goto done;
        }
        size_t bind_hits = 0, wr_hits = 0, inv_hits = 0;
        for (size_t i = 0; i < bind->u.arr.n; i++) {
            const jval_t *r = bind->u.arr.items[i];
            if (strcmp(j_obj_get(r, "name")->u.str.s, name) == 0) bind_hits++;
        }
        for (size_t i = 0; i < writable->u.arr.n; i++) {
            const jval_t *r = writable->u.arr.items[i];
            if (strcmp(j_obj_get(r, "name")->u.str.s, name) == 0) wr_hits++;
        }
        for (size_t i = 0; i < invariant->u.arr.n; i++) {
            const jval_t *r = invariant->u.arr.items[i];
            if (strcmp(j_obj_get(r, "name")->u.str.s, name) == 0) inv_hits++;
        }
        if (bind_hits == 0 || wr_hits == 0) {
            rc = set_err(err, ecap, "%s must be writable and bound", name);
            goto done;
        }
        if (inv_hits > 0) {
            rc = set_err(err, ecap, "%s must not be invariant; census written=false is stale", name);
            goto done;
        }
        for (size_t i = 0; i < bind->u.arr.n; i++) {
            const jval_t *r = bind->u.arr.items[i];
            if (strcmp(j_obj_get(r, "name")->u.str.s, name) == 0) {
                const jval_t *vk = j_obj_get(r, "kind");
                if (!vk || vk->type != J_STR || strcmp(vk->u.str.s, "SB_I32_PTR_ARR") != 0) {
                    rc = set_err(err, ecap, "%s bind kind must be SB_I32_PTR_ARR", name);
                    goto done;
                }
            }
        }
    }

    for (size_t s_i = 0; s_i < 2; s_i++) {
        const skipped_packed_spec_t *sp = &k_skipped_packed_writable[s_i];
        const schema_field_t *meta = schema_find(db, sp->name);
        if (!meta) {
            rc = set_err(err, ecap, "skipped packed writable missing schema metadata %s", sp->name);
            goto done;
        }
        if (meta->action != 1) {
            rc = set_err(err, ecap, "%s must be schema-skipped (other_section)", sp->name);
            goto done;
        }
        if (strcmp(meta->section_name, sp->schema_section_name) != 0) {
            rc = set_err(err, ecap, "%s schema section %s is not %s",
                         sp->name, meta->section_name, sp->schema_section_name);
            goto done;
        }
        if (meta->kind != 14 || strcmp(meta->clr, sp->clr) != 0) {
            rc = set_err(err, ecap, "%s schema type kind=%u clr=%s",
                         sp->name, (unsigned)meta->kind, meta->clr);
            goto done;
        }
        const jval_t *first_bind = NULL, *first_un = NULL;
        size_t bind_hits = 0, wr_hits = 0, un_hits = 0, inv_hits = 0;
        for (size_t i = 0; i < bind->u.arr.n; i++) {
            const jval_t *r = bind->u.arr.items[i];
            if (strcmp(j_obj_get(r, "name")->u.str.s, sp->name) == 0) {
                if (!first_bind) first_bind = r;
                bind_hits++;
            }
        }
        for (size_t i = 0; i < writable->u.arr.n; i++) {
            if (strcmp(j_obj_get(writable->u.arr.items[i], "name")->u.str.s, sp->name) == 0) wr_hits++;
        }
        for (size_t i = 0; i < unobserved->u.arr.n; i++) {
            const jval_t *r = unobserved->u.arr.items[i];
            if (strcmp(j_obj_get(r, "name")->u.str.s, sp->name) == 0) {
                if (!first_un) first_un = r;
                un_hits++;
            }
        }
        for (size_t i = 0; i < invariant->u.arr.n; i++) {
            if (strcmp(j_obj_get(invariant->u.arr.items[i], "name")->u.str.s, sp->name) == 0) inv_hits++;
        }
        if (wr_hits > 0 || inv_hits > 0) {
            rc = set_err(err, ecap, "%s must not be a normal writable or invariant field", sp->name);
            goto done;
        }
        if (bind_hits == 0 || un_hits == 0) {
            rc = set_err(err, ecap, "%s must be an explicit skipped writable binding", sp->name);
            goto done;
        }
        if (bind_hits != 1 || un_hits != 1) {
            rc = set_err(err, ecap, "%s skipped writable rows must be unique", sp->name);
            goto done;
        }
        int bsec = -1, usec = -1;
        jval_to_int(j_obj_get(first_bind, "section"), &bsec);
        jval_to_int(j_obj_get(first_un, "section"), &usec);
        if (bsec != sp->bind_section) {
            rc = set_err(err, ecap, "%s bind section must be packed work (%d)", sp->name, sp->bind_section);
            goto done;
        }
        if (usec != sp->bind_section) {
            rc = set_err(err, ecap, "%s skipped writable section must be packed work (%d)", sp->name, sp->bind_section);
            goto done;
        }
        const jval_t *vk = j_obj_get(first_bind, "kind");
        if (!vk || vk->type != J_STR || strcmp(vk->u.str.s, sp->kind) != 0) {
            rc = set_err(err, ecap, "%s bind kind must be %s", sp->name, sp->kind);
            goto done;
        }
        if (packed && !ks_has(&packed->keys, sp->name, sp->bind_section)) {
            rc = set_err(err, ecap, "%s must be packed in section %d", sp->name, sp->bind_section);
            goto done;
        }
    }

    for (size_t o_i = 0; o_i < 4; o_i++) {
        const required_obj_bind_t *ob = &k_required_object_binds[o_i];
        const jval_t *first_bind = NULL;
        size_t bind_hits = 0, wr_hits = 0, inv_hits = 0;
        for (size_t i = 0; i < bind->u.arr.n; i++) {
            const jval_t *r = bind->u.arr.items[i];
            if (strcmp(j_obj_get(r, "name")->u.str.s, ob->name) == 0) {
                if (!first_bind) first_bind = r;
                bind_hits++;
            }
        }
        for (size_t i = 0; i < writable->u.arr.n; i++) {
            if (strcmp(j_obj_get(writable->u.arr.items[i], "name")->u.str.s, ob->name) == 0) wr_hits++;
        }
        for (size_t i = 0; i < invariant->u.arr.n; i++) {
            if (strcmp(j_obj_get(invariant->u.arr.items[i], "name")->u.str.s, ob->name) == 0) inv_hits++;
        }
        if (bind_hits == 0 || wr_hits == 0) {
            rc = set_err(err, ecap, "%s must be writable and bound", ob->name);
            goto done;
        }
        if (inv_hits > 0) {
            rc = set_err(err, ecap, "%s must not be invariant", ob->name);
            goto done;
        }
        int bsec = -1;
        jval_to_int(j_obj_get(first_bind, "section"), &bsec);
        if (bsec != ob->section) {
            rc = set_err(err, ecap, "%s bind section must be %d", ob->name, ob->section);
            goto done;
        }
        const jval_t *vk = j_obj_get(first_bind, "kind");
        if (!vk || vk->type != J_STR || strcmp(vk->u.str.s, ob->kind) != 0) {
            rc = set_err(err, ecap, "%s bind kind must be %s", ob->name, ob->kind);
            goto done;
        }
        if (packed && !ks_has(&packed->keys, ob->name, ob->section)) {
            rc = set_err(err, ecap, "%s must be packed in section %d", ob->name, ob->section);
            goto done;
        }
    }

    if (packed) {
        for (int s = 0; s < 6; s++) {
            for (size_t i = 0; i < packed->counts[s]; i++) {
                const char *nm = packed->names[s][i];
                if (!ks_has(&wr_keys, nm, s) && !ks_has(&inv_keys, nm, s) && !ks_has(&un_keys, nm, s)) {
                    rc = set_err(err, ecap, "packed field %s section %d has no mapping class", nm, s);
                    goto done;
                }
            }
        }
    }

done:
    ks_free(&bind_keys);
    ks_free(&wr_keys);
    ks_free(&un_keys);
    ks_free(&inv_keys);
    return rc;
}

/* ==== File emission ==== */

static void mkdir_p(const char *path)
{
    size_t len = strlen(path);
    char *tmp = malloc(len + 1);
    if (!tmp) die_msg("out of memory");
    memcpy(tmp, path, len + 1);
    for (char *p = tmp + 1; *p; p++) {
        if (*p == '/') {
            *p = 0;
            if (mkdir(tmp, 0755) != 0 && errno != EEXIST)
                die_msg("mkdir %s: %s", tmp, strerror(errno));
            *p = '/';
        }
    }
    if (mkdir(tmp, 0755) != 0 && errno != EEXIST)
        die_msg("mkdir %s: %s", tmp, strerror(errno));
    free(tmp);
}

static void write_atomic(const char *dir, const char *fname, const char *text, size_t len)
{
    size_t plen = strlen(dir) + 1 + strlen(fname) + 1;
    char *path = malloc(plen);
    char *tmp = malloc(plen + 4);
    if (!path || !tmp) die_msg("out of memory");
    snprintf(path, plen, "%s/%s", dir, fname);
    snprintf(tmp, plen + 4, "%s.tmp", path);

    FILE *f = fopen(tmp, "wb");
    if (!f) die_msg("cannot write %s: %s", tmp, strerror(errno));
    if (len > 0 && fwrite(text, 1, len, f) != len) die_msg("short write %s", tmp);
    if (fclose(f) != 0) die_msg("fclose %s: %s", tmp, strerror(errno));
    if (rename(tmp, path) != 0) die_msg("rename %s -> %s: %s", tmp, path, strerror(errno));
    free(tmp);
    free(path);
}

static void emit_named_rows(sbuf_t *b, const jval_t *rows)
{
    for (size_t i = 0; i < rows->u.arr.n; i++) {
        const jval_t *row = rows->u.arr.items[i];
        const char *name = j_obj_get(row, "name")->u.str.s;
        int sec = 0;
        jval_to_int(j_obj_get(row, "section"), &sec);
        if (i > 0) sb_append_ch(b, '\n');
        sb_append_str(b, "    {\"");
        sb_append_c_escaped(b, name);
        sb_appendf(b, "\", %d},", sec);
    }
}

static void emit_bind_rows(sbuf_t *b, const jval_t *rows)
{
    char cbuf[64], fbuf[256];
    for (size_t i = 0; i < rows->u.arr.n; i++) {
        const jval_t *row = rows->u.arr.items[i];
        const char *name = j_obj_get(row, "name")->u.str.s;
        int sec = 0;
        jval_to_int(j_obj_get(row, "section"), &sec);
        const char *kind = j_obj_get(row, "kind")->u.str.s;
        if (!find_bind_type(kind))
            die_msg("unknown bind kind %s for %s", kind, name);
        const char *count = jval_as_str(j_obj_get(row, "count"), cbuf, sizeof(cbuf));
        const char *field = jval_as_str(j_obj_get(row, "field"), fbuf, sizeof(fbuf));
        if (!field[0] || strpbrk(field, " \t;{}") != NULL)
            die_msg("bad bind field %s", field);
        if (i > 0) sb_append_ch(b, '\n');
        sb_append_str(b, "    {\"");
        sb_append_c_escaped(b, name);
        sb_appendf(b, "\", %d, %s, %s, SB_OFF(%s)},", sec, kind, count, field);
    }
}

static void emit_files(const jval_t *mapping, const char *outdir, const char *digest)
{
    const jval_t *bind = j_obj_get(mapping, "bind");
    const jval_t *writable = j_obj_get(mapping, "writable");
    const jval_t *unobserved = j_obj_get(mapping, "unobserved_writable");
    const jval_t *invariant = j_obj_get(mapping, "invariant");

    sbuf_t sb = {0};

    /* schema_bind.inc */
    sb_appendf(&sb,
        "/* Generated from schema_map.json. Do not hand-edit.\n"
        " * schema_sha256 %s\n"
        " * section is tr_checkpoint.bin_section index:\n"
        " *   0 world_globals, 1 generation_globals, 2 structures,\n"
        " *   3 collections, 4 work, 5 random.\n"
        " */\n"
        "enum {\n"
        "    SB_BOOL = 1,\n"
        "    SB_I32 = 2,\n"
        "    SB_U16 = 3,\n"
        "    SB_F32 = 4,\n"
        "    SB_F64 = 5,\n"
        "    SB_I32_ARR = 6,\n"
        "    SB_I32_PTR_ARR = 7,\n"
        "    SB_LIQUID_ARR = 8,\n"
        "    SB_LIQUID_BUFFER_ARR = 9,\n"
        "    SB_CHEST_ARR = 10,\n"
        "    SB_I32_2D = 11,\n"
        "    SB_DICT_POINT_BOOL = 12,\n"
        "    SB_NPC_ARR = 13,\n"
        "    SB_POINT_ARR = 14,\n"
        "    SB_I32_LIST = 15\n"
        "};\n"
        "\n"
        "typedef struct {\n"
        "    const char *name;\n"
        "    uint8_t section;\n"
        "    uint8_t kind;\n"
        "    uint16_t count;\n"
        "    size_t offset;\n"
        "} sb_row_t;\n"
        "\n"
        "#define SB_OFF(field) ((size_t)offsetof(tr_worldgen_sim_t, field))\n"
        "\n"
        "static const sb_row_t k_schema_bind[] = {\n",
        digest);
    emit_bind_rows(&sb, bind);
    sb_append_str(&sb,
        "\n};\n"
        "\n"
        "#undef SB_OFF\n"
        "\n"
        "enum { k_schema_bind_count = (int)(sizeof(k_schema_bind) / sizeof(k_schema_bind[0])) };\n");
    write_atomic(outdir, "schema_bind.inc", sb.data, sb.len);

    /* schema_writable.inc */
    sb.len = 0;
    sb_appendf(&sb,
        "/* Generated from schema_map.json. Do not hand-edit.\n"
        " * schema_sha256 %s\n"
        " * A listed field without a native binding fails closed before oracle\n"
        " * baseline comparison.\n"
        " */\n"
        "typedef struct {\n"
        "    const char *name;\n"
        "    uint8_t section;\n"
        "} sb_writable_t;\n"
        "\n"
        "static const sb_writable_t k_schema_writable[] = {\n",
        digest);
    emit_named_rows(&sb, writable);
    sb_append_str(&sb,
        "\n};\n"
        "\n"
        "enum { k_schema_writable_count =\n"
        "    (int)(sizeof(k_schema_writable) / sizeof(k_schema_writable[0])) };\n");
    write_atomic(outdir, "schema_writable.inc", sb.data, sb.len);

    /* schema_unobserved_writable.inc */
    sb.len = 0;
    sb_appendf(&sb,
        "/* Generated from schema_map.json. Do not hand-edit.\n"
        " * schema_sha256 %s\n"
        " * The schema excludes these pass-writable fields because the registered\n"
        " * pass closure never reads them. Native state and mutation tests remain\n"
        " * required. Oracle comparison is unavailable for these fields.\n"
        " */\n"
        "static const sb_writable_t k_schema_unobserved_writable[] = {\n",
        digest);
    emit_named_rows(&sb, unobserved);
    sb_append_str(&sb,
        "\n};\n"
        "\n"
        "enum { k_schema_unobserved_writable_count =\n"
        "    (int)(sizeof(k_schema_unobserved_writable)\n"
        "          / sizeof(k_schema_unobserved_writable[0])) };\n");
    write_atomic(outdir, "schema_unobserved_writable.inc", sb.data, sb.len);

    /* schema_invariant.inc */
    sb.len = 0;
    sb_appendf(&sb,
        "/* Generated from schema_map.json. Do not hand-edit.\n"
        " * schema_sha256 %s\n"
        " * A new field is unsupported until it receives an explicit classification.\n"
        " * Census written=false is not a classification.\n"
        " */\n"
        "typedef struct {\n"
        "    const char *name;\n"
        "    uint8_t section;\n"
        "} sb_invariant_t;\n"
        "\n"
        "static const sb_invariant_t k_schema_invariant[] = {\n",
        digest);
    emit_named_rows(&sb, invariant);
    sb_append_str(&sb,
        "\n};\n"
        "\n"
        "enum { k_schema_invariant_count =\n"
        "    (int)(sizeof(k_schema_invariant) / sizeof(k_schema_invariant[0])) };\n");
    write_atomic(outdir, "schema_invariant.inc", sb.data, sb.len);

    free(sb.data);
}

/* ==== Generate mode ==== */

static void cmd_generate(const char *map_path, const char *schema_bin,
                         const char *outdir, const char *packed_dir)
{
    jarena_t a = {0};
    size_t mlen = 0;
    char *mbuf = tg_read_file(map_path, &mlen);
    jval_t *mapping = j_parse(&a, mbuf);
    free(mbuf);

    schema_db_t db;
    load_schema_bin(&a, schema_bin, &db);

    packed_db_t pdb;
    const packed_db_t *pdb_ptr = NULL;
    if (packed_dir) {
        load_packed_dir(&a, packed_dir, &pdb);
        pdb_ptr = &pdb;
    }

    char err[1024];
    if (validate(mapping, &db, pdb_ptr, err, sizeof(err)) != 0) {
        fprintf(stderr, "%s\n", err);
        exit(1);
    }

    mkdir_p(outdir);
    emit_files(mapping, outdir, db.digest);

    printf("wrote schema_*.inc schema_sha256 %s bind=%zu writable=%zu unobserved=%zu invariant=%zu\n",
           db.digest,
           j_obj_get(mapping, "bind")->u.arr.n,
           j_obj_get(mapping, "writable")->u.arr.n,
           j_obj_get(mapping, "unobserved_writable")->u.arr.n,
           j_obj_get(mapping, "invariant")->u.arr.n);

    if (pdb_ptr) ks_free(&pdb.keys);
    jarena_free(&a);
}

/* ==== Selftest helpers & mutations ==== */

static jval_t *jval_clone(jarena_t *a, const jval_t *v)
{
    jval_t *c = jarena_alloc(a, sizeof(jval_t));
    memset(c, 0, sizeof(*c));
    c->type = v->type;
    switch (v->type) {
        case J_NULL: break;
        case J_BOOL: c->u.b = v->u.b; break;
        case J_INT:  c->u.i = v->u.i; break;
        case J_NUM:
        case J_STR:
            c->u.str.len = v->u.str.len;
            c->u.str.s = jarena_strndup(a, v->u.str.s, v->u.str.len);
            break;
        case J_ARR:
            c->u.arr.n = v->u.arr.n;
            if (v->u.arr.n > 0) {
                c->u.arr.items = jarena_alloc(a, v->u.arr.n * sizeof(jval_t *));
                for (size_t i = 0; i < v->u.arr.n; i++)
                    c->u.arr.items[i] = jval_clone(a, v->u.arr.items[i]);
            }
            break;
        case J_OBJ:
            c->u.obj.n = v->u.obj.n;
            if (v->u.obj.n > 0) {
                c->u.obj.kvs = jarena_alloc(a, v->u.obj.n * sizeof(jkv_t));
                for (size_t i = 0; i < v->u.obj.n; i++) {
                    c->u.obj.kvs[i].key = jarena_strndup(a, v->u.obj.kvs[i].key, strlen(v->u.obj.kvs[i].key));
                    c->u.obj.kvs[i].val = jval_clone(a, v->u.obj.kvs[i].val);
                }
            }
            break;
    }
    return c;
}

static jval_t *j_make_str(jarena_t *a, const char *s)
{
    jval_t *v = jarena_alloc(a, sizeof(jval_t));
    memset(v, 0, sizeof(*v));
    v->type = J_STR;
    v->u.str.len = strlen(s);
    v->u.str.s = jarena_strndup(a, s, v->u.str.len);
    return v;
}

static jval_t *j_make_int(jarena_t *a, int64_t x)
{
    jval_t *v = jarena_alloc(a, sizeof(jval_t));
    memset(v, 0, sizeof(*v));
    v->type = J_INT;
    v->u.i = x;
    return v;
}

static jval_t *j_make_bool(jarena_t *a, int b)
{
    jval_t *v = jarena_alloc(a, sizeof(jval_t));
    memset(v, 0, sizeof(*v));
    v->type = J_BOOL;
    v->u.b = b ? 1 : 0;
    return v;
}

static void j_obj_set(jarena_t *a, jval_t *obj, const char *key, jval_t *val)
{
    for (size_t i = 0; i < obj->u.obj.n; i++) {
        if (strcmp(obj->u.obj.kvs[i].key, key) == 0) {
            obj->u.obj.kvs[i].val = val;
            return;
        }
    }
    size_t n = obj->u.obj.n;
    jkv_t *nkvs = jarena_alloc(a, (n + 1) * sizeof(jkv_t));
    if (n > 0) memcpy(nkvs, obj->u.obj.kvs, n * sizeof(jkv_t));
    nkvs[n].key = jarena_strndup(a, key, strlen(key));
    nkvs[n].val = val;
    obj->u.obj.kvs = nkvs;
    obj->u.obj.n = n + 1;
}

static void j_arr_append(jarena_t *a, jval_t *arr, jval_t *item)
{
    size_t n = arr->u.arr.n;
    jval_t **nitems = jarena_alloc(a, (n + 1) * sizeof(jval_t *));
    if (n > 0) memcpy(nitems, arr->u.arr.items, n * sizeof(jval_t *));
    nitems[n] = item;
    arr->u.arr.items = nitems;
    arr->u.arr.n = n + 1;
}

static void j_arr_remove_by_name(jval_t *arr, const char *name)
{
    size_t w = 0;
    for (size_t i = 0; i < arr->u.arr.n; i++) {
        const jval_t *vn = j_obj_get(arr->u.arr.items[i], "name");
        if (vn && vn->type == J_STR && strcmp(vn->u.str.s, name) == 0)
            continue;
        arr->u.arr.items[w++] = arr->u.arr.items[i];
    }
    arr->u.arr.n = w;
}

static jval_t *j_make_named_row(jarena_t *a, const char *name, int section)
{
    jval_t *obj = jarena_alloc(a, sizeof(jval_t));
    memset(obj, 0, sizeof(*obj));
    obj->type = J_OBJ;
    j_obj_set(a, obj, "name", j_make_str(a, name));
    j_obj_set(a, obj, "section", j_make_int(a, section));
    return obj;
}

static const jval_t *find_row_by_name(const jval_t *arr, const char *name)
{
    for (size_t i = 0; i < arr->u.arr.n; i++) {
        const jval_t *vn = j_obj_get(arr->u.arr.items[i], "name");
        if (vn && vn->type == J_STR && strcmp(vn->u.str.s, name) == 0)
            return arr->u.arr.items[i];
    }
    return NULL;
}

static void expect_fail_with(const jval_t *bad, const schema_db_t *db, const packed_db_t *pdb,
                             const char *fail_msg, const char *sub1, const char *sub2)
{
    char err[1024] = {0};
    if (validate(bad, db, pdb, err, sizeof(err)) == 0)
        die_msg("%s", fail_msg);
    int ok = (sub1 && strstr(err, sub1) != NULL) || (sub2 && strstr(err, sub2) != NULL);
    if (!ok) {
        fprintf(stderr, "%s\n", err);
        exit(1);
    }
}

static void cmd_selftest(const char *map_path, const char *schema_bin, const char *packed_dir)
{
    jarena_t a = {0};
    size_t mlen = 0;
    char *mbuf = tg_read_file(map_path, &mlen);
    jval_t *mapping = j_parse(&a, mbuf);
    free(mbuf);

    schema_db_t db;
    load_schema_bin(&a, schema_bin, &db);

    packed_db_t pdb;
    load_packed_dir(&a, packed_dir, &pdb);

    char err[1024];
    if (validate(mapping, &db, &pdb, err, sizeof(err)) != 0) {
        fprintf(stderr, "%s\n", err);
        exit(1);
    }

    /* 1. duplicate bind */
    {
        jarena_t t = {0};
        jval_t *bad = jval_clone(&t, mapping);
        jval_t *b = j_obj_get(bad, "bind");
        j_arr_append(&t, b, jval_clone(&t, b->u.arr.items[0]));
        expect_fail_with(bad, &db, &pdb, "duplicate bind did not fail closed", "duplicate bind", NULL);
        jarena_free(&t);
    }

    /* 2. unknown bind name */
    {
        jarena_t t = {0};
        jval_t *bad = jval_clone(&t, mapping);
        jval_t *b = j_obj_get(bad, "bind");
        j_obj_set(&t, b->u.arr.items[0], "name", j_make_str(&t, "DoesNot.Exist"));
        expect_fail_with(bad, &db, &pdb, "unknown bind name did not fail closed", "unknown schema name", NULL);
        jarena_free(&t);
    }

    /* 3. census inference */
    {
        jarena_t t = {0};
        jval_t *bad = jval_clone(&t, mapping);
        j_obj_set(&t, bad, "infer_invariant_from_census_written", j_make_bool(&t, 1));
        expect_fail_with(bad, &db, &pdb, "census inference did not fail closed", "infer invariant", NULL);
        jarena_free(&t);
    }

    /* 4. stale written=false invariant (GenVars.tunnelX) */
    {
        jarena_t t = {0};
        jval_t *bad = jval_clone(&t, mapping);
        j_arr_remove_by_name(j_obj_get(bad, "writable"), "GenVars.tunnelX");
        j_arr_append(&t, j_obj_get(bad, "invariant"), j_make_named_row(&t, "GenVars.tunnelX", 1));
        j_arr_remove_by_name(j_obj_get(bad, "bind"), "GenVars.tunnelX");
        expect_fail_with(bad, &db, &pdb, "stale written=false invariant did not fail closed",
                         "must not be invariant", "must be writable and bound");
        jarena_free(&t);
    }

    /* 5. wrong schema section */
    {
        jarena_t t = {0};
        jval_t *bad = jval_clone(&t, mapping);
        jval_t *b0 = j_obj_get(bad, "bind")->u.arr.items[0];
        int sec = 0;
        jval_to_int(j_obj_get(b0, "section"), &sec);
        j_obj_set(&t, b0, "section", j_make_int(&t, (sec + 1) % 6));
        expect_fail_with(bad, &db, &pdb, "wrong schema section did not fail closed", "matches neither schema", NULL);
        jarena_free(&t);
    }

    /* 6. wrong bind type */
    {
        jarena_t t = {0};
        jval_t *bad = jval_clone(&t, mapping);
        jval_t *b0 = j_obj_get(bad, "bind")->u.arr.items[0];
        j_obj_set(&t, b0, "kind", j_make_str(&t, "SB_F64"));
        expect_fail_with(bad, &db, &pdb, "wrong bind type did not fail closed", "does not match schema", NULL);
        jarena_free(&t);
    }

    /* Liquid checks */
    const jval_t *bind_arr = j_obj_get(mapping, "bind");
    const jval_t *liquid_bind = find_row_by_name(bind_arr, "Main.liquid");
    const jval_t *buffer_bind = find_row_by_name(bind_arr, "Main.liquidBuffer");
    if (!liquid_bind || !buffer_bind)
        die_msg("Main.liquid and Main.liquidBuffer must be bound");
    const char *lk = j_obj_get(liquid_bind, "kind")->u.str.s;
    const char *bk = j_obj_get(buffer_bind, "kind")->u.str.s;
    if (strcmp(lk, bk) == 0)
        die_msg("liquid array bind kinds must stay distinct");
    if (strcmp(find_bind_type(lk)->clr, "Terraria.Liquid[]") != 0)
        die_msg("Main.liquid bind kind must validate Terraria.Liquid[]");
    if (strcmp(find_bind_type(bk)->clr, "Terraria.LiquidBuffer[]") != 0)
        die_msg("Main.liquidBuffer bind kind must validate Terraria.LiquidBuffer[]");

    /* 7. Main.liquid wrong kind */
    {
        jarena_t t = {0};
        jval_t *bad = jval_clone(&t, mapping);
        jval_t *r = (jval_t *)find_row_by_name(j_obj_get(bad, "bind"), "Main.liquid");
        j_obj_set(&t, r, "kind", j_make_str(&t, "SB_LIQUID_BUFFER_ARR"));
        expect_fail_with(bad, &db, &pdb, "Main.liquid LiquidBuffer[] kind did not fail closed",
                         "does not match schema", "bind kind must be SB_LIQUID_ARR");
        jarena_free(&t);
    }

    /* 8. Main.liquidBuffer wrong kind */
    {
        jarena_t t = {0};
        jval_t *bad = jval_clone(&t, mapping);
        jval_t *r = (jval_t *)find_row_by_name(j_obj_get(bad, "bind"), "Main.liquidBuffer");
        j_obj_set(&t, r, "kind", j_make_str(&t, "SB_LIQUID_ARR"));
        expect_fail_with(bad, &db, &pdb, "Main.liquidBuffer Liquid[] kind did not fail closed",
                         "does not match schema", "bind kind must be SB_LIQUID_BUFFER_ARR");
        jarena_free(&t);
    }

    /* 9. Main.liquid invariant fallback */
    {
        jarena_t t = {0};
        jval_t *bad = jval_clone(&t, mapping);
        j_arr_remove_by_name(j_obj_get(bad, "unobserved_writable"), "Main.liquid");
        j_arr_append(&t, j_obj_get(bad, "invariant"), j_make_named_row(&t, "Main.liquid", 4));
        j_arr_remove_by_name(j_obj_get(bad, "bind"), "Main.liquid");
        expect_fail_with(bad, &db, &pdb, "Main.liquid invariant fallback did not fail closed",
                         "explicit skipped writable", "must not be a normal writable or invariant");
        jarena_free(&t);
    }

    /* Object bind checks */
    const jval_t *chest_bind = find_row_by_name(bind_arr, "Main.chest");
    const jval_t *npc_bind = find_row_by_name(bind_arr, "Main.npc");
    const jval_t *trap_bind = find_row_by_name(bind_arr, "WorldGen.trapDiag");
    const jval_t *counted_bind = find_row_by_name(bind_arr, "WorldGen.CountedTiles");
    const jval_t *heart_bind = find_row_by_name(bind_arr, "WorldGen.heartPos");

    if (!chest_bind) die_msg("Main.chest must be bound");
    if (strcmp(j_obj_get(chest_bind, "kind")->u.str.s, "SB_CHEST_ARR") != 0)
        die_msg("Main.chest bind kind must be SB_CHEST_ARR");
    if (strcmp(find_bind_type("SB_CHEST_ARR")->clr, "Terraria.Chest[]") != 0)
        die_msg("Main.chest bind kind must validate Terraria.Chest[]");

    if (!npc_bind) die_msg("Main.npc must be bound");
    if (strcmp(j_obj_get(npc_bind, "kind")->u.str.s, "SB_NPC_ARR") != 0)
        die_msg("Main.npc bind kind must be SB_NPC_ARR");
    if (strcmp(find_bind_type("SB_NPC_ARR")->clr, "Terraria.NPC[]") != 0)
        die_msg("Main.npc bind kind must validate Terraria.NPC[]");

    if (!trap_bind) die_msg("WorldGen.trapDiag must be bound");
    if (strcmp(j_obj_get(trap_bind, "kind")->u.str.s, "SB_I32_2D") != 0)
        die_msg("WorldGen.trapDiag bind kind must be SB_I32_2D");
    if (strcmp(find_bind_type("SB_I32_2D")->clr, "System.Int32[,]") != 0)
        die_msg("WorldGen.trapDiag bind kind must validate System.Int32[,]");

    if (!counted_bind) die_msg("WorldGen.CountedTiles must be bound");
    if (strcmp(j_obj_get(counted_bind, "kind")->u.str.s, "SB_DICT_POINT_BOOL") != 0)
        die_msg("WorldGen.CountedTiles bind kind must be SB_DICT_POINT_BOOL");
    if (strcmp(find_bind_type("SB_DICT_POINT_BOOL")->clr, COUNTED_TILES_CLR) != 0)
        die_msg("WorldGen.CountedTiles bind kind must validate Dictionary<Point,bool>");

    if (!heart_bind) die_msg("WorldGen.heartPos must be bound");
    if (strcmp(j_obj_get(heart_bind, "kind")->u.str.s, "SB_POINT_ARR") != 0)
        die_msg("WorldGen.heartPos bind kind must be SB_POINT_ARR");
    if (strcmp(find_bind_type("SB_POINT_ARR")->clr, "Microsoft.Xna.Framework.Point[]") != 0)
        die_msg("WorldGen.heartPos bind kind must validate Microsoft.Xna.Framework.Point[]");

    /* 10. Main.chest wrong kind */
    {
        jarena_t t = {0};
        jval_t *bad = jval_clone(&t, mapping);
        jval_t *r = (jval_t *)find_row_by_name(j_obj_get(bad, "bind"), "Main.chest");
        j_obj_set(&t, r, "kind", j_make_str(&t, "SB_LIQUID_ARR"));
        expect_fail_with(bad, &db, &pdb, "Main.chest Liquid[] kind did not fail closed",
                         "does not match schema", "bind kind must be SB_CHEST_ARR");
        jarena_free(&t);
    }

    /* 11. WorldGen.trapDiag wrong kind */
    {
        jarena_t t = {0};
        jval_t *bad = jval_clone(&t, mapping);
        jval_t *r = (jval_t *)find_row_by_name(j_obj_get(bad, "bind"), "WorldGen.trapDiag");
        j_obj_set(&t, r, "kind", j_make_str(&t, "SB_I32_ARR"));
        expect_fail_with(bad, &db, &pdb, "WorldGen.trapDiag Int32[] kind did not fail closed",
                         "does not match schema", "bind kind must be SB_I32_2D");
        jarena_free(&t);
    }

    /* 12. Main.chest invariant fallback */
    {
        jarena_t t = {0};
        jval_t *bad = jval_clone(&t, mapping);
        j_arr_remove_by_name(j_obj_get(bad, "writable"), "Main.chest");
        j_arr_append(&t, j_obj_get(bad, "invariant"), j_make_named_row(&t, "Main.chest", 3));
        j_arr_remove_by_name(j_obj_get(bad, "bind"), "Main.chest");
        expect_fail_with(bad, &db, &pdb, "Main.chest invariant fallback did not fail closed",
                         "must not be invariant", "must be writable and bound");
        jarena_free(&t);
    }

    /* 13. WorldGen.heartPos wrong kind */
    {
        jarena_t t = {0};
        jval_t *bad = jval_clone(&t, mapping);
        jval_t *r = (jval_t *)find_row_by_name(j_obj_get(bad, "bind"), "WorldGen.heartPos");
        j_obj_set(&t, r, "kind", j_make_str(&t, "SB_I32_ARR"));
        expect_fail_with(bad, &db, &pdb, "WorldGen.heartPos Int32[] kind did not fail closed",
                         "does not match schema", "bind kind must be SB_POINT_ARR");
        jarena_free(&t);
    }

    /* 14. WorldGen.CountedTiles wrong kind */
    {
        jarena_t t = {0};
        jval_t *bad = jval_clone(&t, mapping);
        jval_t *r = (jval_t *)find_row_by_name(j_obj_get(bad, "bind"), "WorldGen.CountedTiles");
        j_obj_set(&t, r, "kind", j_make_str(&t, "SB_I32_ARR"));
        expect_fail_with(bad, &db, &pdb, "WorldGen.CountedTiles Int32[] kind did not fail closed",
                         "does not match schema", "bind kind must be SB_DICT_POINT_BOOL");
        jarena_free(&t);
    }

    /* 15. WorldGen.CountedTiles invariant fallback */
    {
        jarena_t t = {0};
        jval_t *bad = jval_clone(&t, mapping);
        j_arr_remove_by_name(j_obj_get(bad, "writable"), "WorldGen.CountedTiles");
        j_arr_append(&t, j_obj_get(bad, "invariant"), j_make_named_row(&t, "WorldGen.CountedTiles", 0));
        j_arr_remove_by_name(j_obj_get(bad, "bind"), "WorldGen.CountedTiles");
        expect_fail_with(bad, &db, &pdb, "WorldGen.CountedTiles invariant fallback did not fail closed",
                         "must not be invariant", "must be writable and bound");
        jarena_free(&t);
    }

    /* 16. Main.npc wrong kind */
    {
        jarena_t t = {0};
        jval_t *bad = jval_clone(&t, mapping);
        jval_t *r = (jval_t *)find_row_by_name(j_obj_get(bad, "bind"), "Main.npc");
        j_obj_set(&t, r, "kind", j_make_str(&t, "SB_CHEST_ARR"));
        expect_fail_with(bad, &db, &pdb, "Main.npc Chest[] kind did not fail closed",
                         "does not match schema", "bind kind must be SB_NPC_ARR");
        jarena_free(&t);
    }

    /* 17. Main.npc invariant fallback */
    {
        jarena_t t = {0};
        jval_t *bad = jval_clone(&t, mapping);
        j_arr_remove_by_name(j_obj_get(bad, "writable"), "Main.npc");
        j_arr_append(&t, j_obj_get(bad, "invariant"), j_make_named_row(&t, "Main.npc", 3));
        j_arr_remove_by_name(j_obj_get(bad, "bind"), "Main.npc");
        expect_fail_with(bad, &db, &pdb, "Main.npc invariant fallback did not fail closed",
                         "must not be invariant", "must be writable and bound");
        jarena_free(&t);
    }

    puts("PASS gen_schema_inc selftest");
    ks_free(&pdb.keys);
    jarena_free(&a);
}

int main(int argc, char **argv)
{
    if (argc >= 2 && strcmp(argv[1], "selftest") == 0) {
        if (argc != 5)
            die_msg("usage: gen_wg_schema selftest MAP.json SCHEMA.bin PACKED_DIR");
        cmd_selftest(argv[2], argv[3], argv[4]);
        return 0;
    }
    if (argc != 4 && argc != 5)
        die_msg("usage: gen_wg_schema MAP.json SCHEMA.bin OUTDIR [PACKED_DIR]");
    cmd_generate(argv[1], argv[2], argv[3], argc == 5 ? argv[4] : NULL);
    return 0;
}
