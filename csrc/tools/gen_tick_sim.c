/* gen_tick_sim.c: standalone C11 port of csrc/sim/tick/gen_tick_sim_inc.py.
 *
 * Emits tick_sim_layout.inc and tick_sim_bind.inc from luminite-tick.schema.json
 * (format 3) and a packed harvest directory.
 *
 * Usage:
 *   gen_tick_sim SCHEMA.json OUTDIR PACKED_DIR
 *   gen_tick_sim selftest SCHEMA.json PACKED_DIR
 */
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif

#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#endif
#include "jdom.h"
#include "tg_util.h"
#if defined(__GNUC__) || defined(__clang__)
#pragma GCC diagnostic pop
#endif

#include <stdarg.h>
#include <stdbool.h>
#include <sys/stat.h>

#define MAX_ARRAY_ELEMS (512 * 1024)
#define MAX_VALUE_ARRAY 64

#define WORLD_SECTION 0
#define PLAYER_SECTION 8
#define NPC_SECTION 9
#define PROJ_SECTION 10
#define ITEM_SECTION 11
#define URAND_SECTION 12

#define SCHEMA_MAGIC 0x53544D4Cu
#define SCHEMA_FORMAT 3u
#define SCHEMA_VERSION 1u
#define PACKED_MAGIC 0x31474D4Cu

static void die_fmt(const char *fmt, ...)
{
    va_list ap;
    fputs("FAIL gen_tick_sim_inc: ", stderr);
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fputc('\n', stderr);
    exit(1);
}

static void *xmalloc(size_t n)
{
    void *p = malloc(n ? n : 1);
    if (!p) die_fmt("out of memory");
    return p;
}

static void *xcalloc(size_t nm, size_t sz)
{
    void *p = calloc(nm ? nm : 1, sz ? sz : 1);
    if (!p) die_fmt("out of memory");
    return p;
}

static void *xrealloc(void *p, size_t n)
{
    void *q = realloc(p, n ? n : 1);
    if (!q) die_fmt("out of memory");
    return q;
}

static char *xstrndup(const char *s, size_t n)
{
    char *d = xmalloc(n + 1);
    if (n > 0) memcpy(d, s, n);
    d[n] = 0;
    return d;
}

static char *xstrdup(const char *s)
{
    return xstrndup(s, strlen(s));
}

/* ---------------- Growable string buffer ---------------- */

typedef struct {
    char *data;
    size_t len;
    size_t cap;
} sbuf_t;

static void sb_init(sbuf_t *b)
{
    b->cap = 256;
    b->len = 0;
    b->data = xmalloc(b->cap);
    b->data[0] = 0;
}

static void sb_free(sbuf_t *b)
{
    free(b->data);
    b->data = NULL;
    b->len = 0;
    b->cap = 0;
}

static void sb_reserve(sbuf_t *b, size_t extra)
{
    if (b->len + extra + 1 <= b->cap) return;
    size_t ncap = b->cap ? b->cap : 256;
    while (ncap < b->len + extra + 1) ncap *= 2;
    b->data = xrealloc(b->data, ncap);
    b->cap = ncap;
}

static void sb_putc(sbuf_t *b, char c)
{
    sb_reserve(b, 1);
    b->data[b->len++] = c;
    b->data[b->len] = 0;
}

static void sb_putn(sbuf_t *b, const char *s, size_t n)
{
    if (n == 0) return;
    sb_reserve(b, n);
    memcpy(b->data + b->len, s, n);
    b->len += n;
    b->data[b->len] = 0;
}

static void sb_puts(sbuf_t *b, const char *s)
{
    sb_putn(b, s, strlen(s));
}

static void sb_printf(sbuf_t *b, const char *fmt, ...)
{
    va_list ap, ap2;
    va_start(ap, fmt);
    va_copy(ap2, ap);
    int need = vsnprintf(NULL, 0, fmt, ap);
    va_end(ap);
    if (need < 0) die_fmt("vsnprintf failed");
    sb_reserve(b, (size_t)need);
    vsnprintf(b->data + b->len, (size_t)need + 1, fmt, ap2);
    va_end(ap2);
    b->len += (size_t)need;
}

static void sb_put_c_escaped(sbuf_t *b, const char *s)
{
    for (const char *p = s; *p; p++) {
        if (*p == '\\') sb_putn(b, "\\\\", 2);
        else if (*p == '"') sb_putn(b, "\\\"", 2);
        else sb_putc(b, *p);
    }
}

static void sb_put_comment(sbuf_t *b, const char *s)
{
    for (const char *p = s; *p; p++) {
        if (p[0] == '*' && p[1] == '/') {
            sb_putn(b, "* /", 3);
            p++;
        } else {
            sb_putc(b, *p);
        }
    }
}

/* ---------------- Open-addressing string hash table ---------------- */

static uint64_t fnv1a_str(const char *s)
{
    uint64_t h = UINT64_C(14695981039346656037);
    for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
        h ^= (uint64_t)(*p);
        h *= UINT64_C(1099511628211);
    }
    return h;
}

typedef struct {
    char *key;
    void *val;
    int64_t ival;
} smap_slot_t;

typedef struct {
    smap_slot_t *slots;
    size_t cap;
    size_t len;
} smap_t;

static void smap_init(smap_t *m, size_t initial_cap)
{
    size_t cap = 16;
    while (cap < initial_cap) cap *= 2;
    m->slots = xcalloc(cap, sizeof(smap_slot_t));
    m->cap = cap;
    m->len = 0;
}

static void smap_free(smap_t *m, bool free_keys)
{
    if (free_keys && m->slots) {
        for (size_t i = 0; i < m->cap; i++)
            free(m->slots[i].key);
    }
    free(m->slots);
    m->slots = NULL;
    m->cap = 0;
    m->len = 0;
}

static void smap_grow(smap_t *m)
{
    size_t ncap = m->cap ? m->cap * 2 : 16;
    smap_slot_t *nslots = xcalloc(ncap, sizeof(smap_slot_t));
    size_t mask = ncap - 1;
    for (size_t i = 0; i < m->cap; i++) {
        if (!m->slots[i].key) continue;
        size_t idx = (size_t)fnv1a_str(m->slots[i].key) & mask;
        while (nslots[idx].key) idx = (idx + 1) & mask;
        nslots[idx] = m->slots[i];
    }
    free(m->slots);
    m->slots = nslots;
    m->cap = ncap;
}

static smap_slot_t *smap_find(const smap_t *m, const char *key)
{
    if (!m->slots || m->cap == 0) return NULL;
    size_t mask = m->cap - 1;
    size_t idx = (size_t)fnv1a_str(key) & mask;
    while (m->slots[idx].key) {
        if (strcmp(m->slots[idx].key, key) == 0)
            return &m->slots[idx];
        idx = (idx + 1) & mask;
    }
    return NULL;
}

/* Inserts key (duplicating if dup_key) if absent; returns slot and sets *inserted. */
static smap_slot_t *smap_upsert(smap_t *m, const char *key, bool dup_key, bool *inserted)
{
    if (!m->slots || (m->len + 1) * 10 >= m->cap * 7)
        smap_grow(m);
    size_t mask = m->cap - 1;
    size_t idx = (size_t)fnv1a_str(key) & mask;
    while (m->slots[idx].key) {
        if (strcmp(m->slots[idx].key, key) == 0) {
            if (inserted) *inserted = false;
            return &m->slots[idx];
        }
        idx = (idx + 1) & mask;
    }
    m->slots[idx].key = dup_key ? xstrdup(key) : (char *)key;
    m->slots[idx].val = NULL;
    m->slots[idx].ival = 0;
    m->len++;
    if (inserted) *inserted = true;
    return &m->slots[idx];
}

/* ---------------- Path / FS helpers ---------------- */

static char *path_with_sibling(const char *path, const char *sibling)
{
    const char *slash = strrchr(path, '/');
    if (!slash) return xstrdup(sibling);
    size_t dir_len = (size_t)(slash - path + 1);
    size_t sib_len = strlen(sibling);
    char *out = xmalloc(dir_len + sib_len + 1);
    memcpy(out, path, dir_len);
    memcpy(out + dir_len, sibling, sib_len + 1);
    return out;
}

static char *path_join(const char *dir, const char *name)
{
    size_t dl = strlen(dir);
    size_t nl = strlen(name);
    int need_slash = (dl > 0 && dir[dl - 1] != '/');
    char *out = xmalloc(dl + (size_t)need_slash + nl + 1);
    memcpy(out, dir, dl);
    if (need_slash) out[dl++] = '/';
    memcpy(out + dl, name, nl + 1);
    return out;
}

static bool is_regular_file(const char *path)
{
    struct stat st;
    return stat(path, &st) == 0 && S_ISREG(st.st_mode);
}

static bool is_directory(const char *path)
{
    struct stat st;
    return stat(path, &st) == 0 && S_ISDIR(st.st_mode);
}

static void mkdir_p(const char *path)
{
    char *tmp = xstrdup(path);
    size_t len = strlen(tmp);
    while (len > 1 && tmp[len - 1] == '/') tmp[--len] = 0;
    for (char *p = tmp + 1; *p; p++) {
        if (*p == '/') {
            *p = 0;
            if (mkdir(tmp, 0777) != 0 && errno != EEXIST)
                die_fmt("cannot mkdir %s: %s", tmp, strerror(errno));
            *p = '/';
        }
    }
    if (mkdir(tmp, 0777) != 0 && errno != EEXIST)
        die_fmt("cannot mkdir %s: %s", tmp, strerror(errno));
    free(tmp);
}

static void write_atomic(const char *path, const char *text, size_t len)
{
    size_t plen = strlen(path);
    char *tmp = xmalloc(plen + 5);
    snprintf(tmp, plen + 5, "%s.tmp", path);
    FILE *f = fopen(tmp, "wb");
    if (!f) die_fmt("cannot write %s: %s", tmp, strerror(errno));
    if (len > 0 && fwrite(text, 1, len, f) != len)
        die_fmt("short write %s", tmp);
    if (fclose(f) != 0) die_fmt("fclose %s", tmp);
    if (rename(tmp, path) != 0) die_fmt("rename %s -> %s: %s", tmp, path, strerror(errno));
    free(tmp);
}

/* ---------------- Binary readers ---------------- */

static uint32_t rd_u32(const unsigned char *data, size_t len, size_t *o, const char *ctx)
{
    if (*o + 4 > len) die_fmt("truncated u32 in %s", ctx);
    const unsigned char *p = data + *o;
    *o += 4;
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static int32_t rd_i32(const unsigned char *data, size_t len, size_t *o, const char *ctx)
{
    return (int32_t)rd_u32(data, len, o, ctx);
}

static uint8_t rd_u8(const unsigned char *data, size_t len, size_t *o, const char *ctx)
{
    if (*o >= len) die_fmt("truncated u8 in %s", ctx);
    return data[(*o)++];
}

/* Reads length-prefixed string. Returns NULL if n < 0 (when allow_null is true). */
static const char *rd_str_view(const unsigned char *data, size_t len, size_t *o,
                               size_t *out_slen, bool allow_null, const char *ctx)
{
    int32_t n = rd_i32(data, len, o, ctx);
    if (n < 0) {
        if (!allow_null) die_fmt("truncated string in %s", ctx);
        if (out_slen) *out_slen = 0;
        return NULL;
    }
    if (*o + (size_t)n > len) die_fmt("truncated string in %s", ctx);
    const char *s = (const char *)(data + *o);
    *o += (size_t)n;
    if (out_slen) *out_slen = (size_t)n;
    return s;
}

static void skip_str(const unsigned char *data, size_t len, size_t *o, bool allow_null, const char *ctx)
{
    (void)rd_str_view(data, len, o, NULL, allow_null, ctx);
}

/* ---------------- Schema validation & schema.bin verification ---------------- */

static const char *const SECTION_ORDER[8] = {
    "identity",
    "tiles",
    "world_globals",
    "generation_globals",
    "structures",
    "collections",
    "work",
    "random",
};

typedef struct {
    const char *name;
    int code;
} kind_map_entry_t;

static const kind_map_entry_t KIND_MAP_REQUIRED[] = {
    {"null", 0}, {"bool", 1}, {"i8", 2}, {"u8", 3}, {"i16", 4}, {"u16", 5},
    {"i32", 6}, {"u32", 7}, {"i64", 8}, {"u64", 9}, {"f32", 10}, {"f64", 11},
    {"string", 12}, {"enum", 13}, {"array", 14}, {"list", 15}, {"queue", 16},
    {"hashset", 17}, {"dict", 18}, {"object", 19}, {"point", 20}, {"point16", 21},
    {"rect", 22}, {"vec2", 23}, {"vec2d", 24}, {"color", 25}, {"nullable", 26},
    {"tuple2", 27}, {"guid", 28}, {"datetime", 29}, {"slot_handle", 30},
    {"unsupported", 255},
};

static int64_t j_get_int_def(const jval_t *o, const char *key, int64_t def)
{
    const jval_t *v = j_obj_get(o, key);
    if (!v) return def;
    if (v->type == J_INT) return v->u.i;
    if (v->type == J_BOOL) return v->u.b ? 1 : 0;
    return def;
}

static const char *j_get_str(const jval_t *o, const char *key)
{
    const jval_t *v = j_obj_get(o, key);
    if (!v || v->type != J_STR) return NULL;
    return v->u.str.s;
}

static bool j_get_bool(const jval_t *o, const char *key)
{
    const jval_t *v = j_obj_get(o, key);
    if (!v) return false;
    if (v->type == J_BOOL) return v->u.b != 0;
    if (v->type == J_INT) return v->u.i != 0;
    return false;
}

static bool is_valid_section(const char *s)
{
    if (!s) return false;
    if (strcmp(s, "instance") == 0) return true;
    for (size_t i = 0; i < 8; i++) {
        if (strcmp(s, SECTION_ORDER[i]) == 0) return true;
    }
    return false;
}

static void validate_schema(const jval_t *schema, const char *digest)
{
    if (!schema || schema->type != J_OBJ) die_fmt("schema root must be object");
    if (j_get_int_def(schema, "schema_version", -1) != 1) die_fmt("schema_version must be 1");
    if (j_get_int_def(schema, "format_version", -1) != (int64_t)SCHEMA_FORMAT)
        die_fmt("format_version must be 3");
    const char *magic = j_get_str(schema, "magic");
    if (!magic || strcmp(magic, "LMTS") != 0) die_fmt("magic must be LMTS");
    if (j_get_int_def(schema, "unknown_count", -1) != 0) die_fmt("unknown_count must be 0");

    const jval_t *fields = j_obj_get(schema, "fields");
    const jval_t *layouts = j_obj_get(schema, "object_layouts");
    const jval_t *kind_map = j_obj_get(schema, "kind_map");
    const jval_t *sections = j_obj_get(schema, "sections");
    const jval_t *tile = j_obj_get(schema, "tile");

    if (!fields || fields->type != J_ARR || !layouts || layouts->type != J_ARR)
        die_fmt("fields/object_layouts must be arrays");
    if (!kind_map || kind_map->type != J_OBJ) die_fmt("kind_map missing");
    if (!sections || sections->type != J_ARR || sections->u.arr.n != 8)
        die_fmt("sections order mismatch");
    for (size_t i = 0; i < 8; i++) {
        const jval_t *si = sections->u.arr.items[i];
        if (si->type != J_STR || strcmp(si->u.str.s, SECTION_ORDER[i]) != 0)
            die_fmt("sections order mismatch");
    }
    if (!tile || tile->type != J_OBJ) die_fmt("tile block missing");
    if (j_get_int_def(tile, "bytes", -1) != 15 || j_get_int_def(tile, "chunk_size", -1) != 64)
        die_fmt("tile bytes/chunk_size mismatch");

    size_t km_req_n = sizeof(KIND_MAP_REQUIRED) / sizeof(KIND_MAP_REQUIRED[0]);
    for (size_t i = 0; i < km_req_n; i++) {
        if (j_get_int_def(kind_map, KIND_MAP_REQUIRED[i].name, -1) != KIND_MAP_REQUIRED[i].code)
            die_fmt("kind_map.%s want %d", KIND_MAP_REQUIRED[i].name, KIND_MAP_REQUIRED[i].code);
    }
    if (kind_map->u.obj.n != km_req_n) {
        for (size_t i = 0; i < kind_map->u.obj.n; i++) {
            const char *k = kind_map->u.obj.kvs[i].key;
            bool found = false;
            for (size_t j = 0; j < km_req_n; j++) {
                if (strcmp(k, KIND_MAP_REQUIRED[j].name) == 0) { found = true; break; }
            }
            if (!found) die_fmt("unknown kind_map key %s", k);
        }
    }

    if ((int64_t)fields->u.arr.n != j_get_int_def(schema, "field_count", -1))
        die_fmt("field_count does not match fields array");
    if ((int64_t)layouts->u.arr.n != j_get_int_def(schema, "object_layout_count", -1))
        die_fmt("object_layout_count does not match object_layouts array");

    int64_t include = 0, skip = 0, unknown = 0;
    smap_t seen;
    smap_init(&seen, fields->u.arr.n * 2 + 16);
    for (size_t i = 0; i < fields->u.arr.n; i++) {
        const jval_t *f = fields->u.arr.items[i];
        if (!f || f->type != J_OBJ) die_fmt("fields[%zu] is not an object", i);
        const char *path = j_get_str(f, "path");
        if (!path || !path[0]) die_fmt("fields[%zu] missing path", i);
        bool ins = false;
        smap_upsert(&seen, path, false, &ins);
        if (!ins) die_fmt("duplicate schema path %s", path);
        int64_t kind = j_get_int_def(f, "kind", -1);
        const char *action = j_get_str(f, "action");
        const char *reason = j_get_str(f, "reason_code");
        if (!reason) reason = "";
        if (action && strcmp(action, "include") == 0) {
            include++;
            if (reason[0]) die_fmt("include field has reason_code %s", path);
            if (kind == 255) die_fmt("unsupported kind on included field %s", path);
            if (kind < 0 || kind > 30) die_fmt("out-of-range kind on included field %s", path);
        } else if (action && strcmp(action, "skip") == 0) {
            skip++;
            if (strcmp(reason, "unknown_unencodable") == 0) unknown++;
            if (kind != 255 && (kind < 0 || kind > 30))
                die_fmt("out-of-range kind on skipped field %s", path);
        } else {
            die_fmt("fields[%zu] bad action", i);
        }
        const char *sec = j_get_str(f, "section");
        if (!is_valid_section(sec)) die_fmt("fields[%zu] bad section %s", i, sec ? sec : "null");
    }
    smap_free(&seen, false);

    if (include != j_get_int_def(schema, "include_count", -1) ||
        skip != j_get_int_def(schema, "skip_count", -1))
        die_fmt("include/skip counts do not match classified fields");
    if (unknown != j_get_int_def(schema, "unknown_count", -1))
        die_fmt("unknown_count does not match unknown_unencodable skips");

    smap_t seen_wire;
    smap_init(&seen_wire, layouts->u.arr.n * 2 + 16);
    for (size_t i = 0; i < layouts->u.arr.n; i++) {
        const jval_t *lay = layouts->u.arr.items[i];
        if (!lay || lay->type != J_OBJ) die_fmt("object_layouts[%zu] is not an object", i);
        const char *wire = j_get_str(lay, "wire_type");
        if (!wire || !wire[0]) die_fmt("object_layouts[%zu] missing wire_type", i);
        bool ins = false;
        smap_upsert(&seen_wire, wire, false, &ins);
        if (!ins) die_fmt("duplicate object layout %s", wire);
        const jval_t *lfields = j_obj_get(lay, "fields");
        if (!lfields || lfields->type != J_ARR) die_fmt("layout %s fields missing", wire);
        if (j_get_int_def(lay, "field_count", -1) != (int64_t)lfields->u.arr.n)
            die_fmt("layout %s field_count mismatch", wire);
        smap_t names;
        smap_init(&names, lfields->u.arr.n * 2 + 16);
        for (size_t j = 0; j < lfields->u.arr.n; j++) {
            const jval_t *lf = lfields->u.arr.items[j];
            const char *nm = j_get_str(lf, "name");
            if (!nm || !nm[0]) die_fmt("layout %s missing field name", wire);
            bool nins = false;
            smap_upsert(&names, nm, false, &nins);
            if (!nins) die_fmt("duplicate layout field %s.%s", wire, nm);
            int64_t kind = j_get_int_def(lf, "kind", -1);
            if (kind == 255) die_fmt("unsupported kind on layout field %s.%s", wire, nm);
            if (kind < 0 || kind > 30) die_fmt("out-of-range kind on layout field %s.%s", wire, nm);
        }
        smap_free(&names, false);
    }
    smap_free(&seen_wire, false);

    if (!digest || !digest[0]) die_fmt("schema digest missing");
}

static void verify_schema_bin(const char *schema_bin, const char *digest, const jval_t *schema)
{
    size_t len = 0;
    char *raw = tg_read_file(schema_bin, &len);
    char got[65];
    tg_sha256_hex(raw, len, got);
    if (strcmp(got, digest) != 0) die_fmt("schema.bin sha256 %s want %s", got, digest);

    const unsigned char *data = (const unsigned char *)raw;
    size_t o = 0;
    const char *ctx = "schema.bin";
    uint32_t magic = rd_u32(data, len, &o, ctx);
    uint32_t fmt = rd_u32(data, len, &o, ctx);
    uint32_t ver = rd_u32(data, len, &o, ctx);
    uint32_t field_count = rd_u32(data, len, &o, ctx);
    uint32_t include_count = rd_u32(data, len, &o, ctx);
    uint32_t skip_count = rd_u32(data, len, &o, ctx);
    uint32_t unknown_count = rd_u32(data, len, &o, ctx);
    if (magic != SCHEMA_MAGIC || fmt != SCHEMA_FORMAT || ver != SCHEMA_VERSION)
        die_fmt("bad schema.bin header");
    if ((int64_t)field_count != j_get_int_def(schema, "field_count", -1))
        die_fmt("schema.bin field_count mismatch");
    if ((int64_t)include_count != j_get_int_def(schema, "include_count", -1))
        die_fmt("schema.bin include_count mismatch");
    if ((int64_t)skip_count != j_get_int_def(schema, "skip_count", -1))
        die_fmt("schema.bin skip_count mismatch");
    if ((int64_t)unknown_count != j_get_int_def(schema, "unknown_count", -1))
        die_fmt("schema.bin unknown_count mismatch");

    for (uint32_t i = 0; i < field_count; i++) {
        skip_str(data, len, &o, false, ctx); /* path */
        skip_str(data, len, &o, false, ctx); /* section */
        skip_str(data, len, &o, false, ctx); /* decl */
        skip_str(data, len, &o, false, ctx); /* name */
        skip_str(data, len, &o, false, ctx); /* clr */
        (void)rd_u8(data, len, &o, ctx);     /* kind */
        (void)rd_u8(data, len, &o, ctx);     /* action */
        (void)rd_u8(data, len, &o, ctx);     /* static */
        skip_str(data, len, &o, false, ctx); /* reason */
        skip_str(data, len, &o, false, ctx); /* evidence */
    }
    uint32_t layout_count = rd_u32(data, len, &o, ctx);
    if ((int64_t)layout_count != j_get_int_def(schema, "object_layout_count", -1))
        die_fmt("schema.bin object_layout_count mismatch");
    for (uint32_t i = 0; i < layout_count; i++) {
        skip_str(data, len, &o, false, ctx); /* wire */
        skip_str(data, len, &o, false, ctx); /* base */
        uint32_t nfields = rd_u32(data, len, &o, ctx);
        for (uint32_t f = 0; f < nfields; f++) {
            skip_str(data, len, &o, false, ctx); /* decl */
            skip_str(data, len, &o, false, ctx); /* name */
            (void)rd_u8(data, len, &o, ctx);     /* kind */
            skip_str(data, len, &o, false, ctx); /* clr */
        }
    }
    if (o != len) die_fmt("trailing schema.bin bytes");
    free(raw);
}

/* ---------------- Packed harvest parser ---------------- */

static size_t skip_value(const unsigned char *data, size_t len, size_t o)
{
    const char *ctx = "packed harvest";
    if (o >= len) die_fmt("truncated value in packed harvest");
    uint8_t kind = data[o++];
    switch (kind) {
        case 0: return o;
        case 1: case 2: case 3:
            if (o + 1 > len) die_fmt("truncated value in packed harvest");
            return o + 1;
        case 4: case 5:
            if (o + 2 > len) die_fmt("truncated value in packed harvest");
            return o + 2;
        case 6: case 7: case 10: case 21: case 25:
            if (o + 4 > len) die_fmt("truncated value in packed harvest");
            return o + 4;
        case 8: case 9: case 11: case 20: case 23:
            if (o + 8 > len) die_fmt("truncated value in packed harvest");
            return o + 8;
        case 12:
            skip_str(data, len, &o, true, ctx);
            return o;
        case 13:
            skip_str(data, len, &o, true, ctx);
            if (o + 4 > len) die_fmt("truncated value in packed harvest");
            return o + 4;
        case 14: case 15: case 16: case 17: {
            skip_str(data, len, &o, true, ctx);
            int64_t count = 0;
            if (kind == 14) {
                int32_t rank = rd_i32(data, len, &o, ctx);
                count = 1;
                for (int32_t i = 0; i < rank; i++) {
                    int32_t ln = rd_i32(data, len, &o, ctx);
                    count *= (int64_t)ln;
                }
            } else {
                count = (int64_t)rd_i32(data, len, &o, ctx);
            }
            for (int64_t i = 0; i < count; i++)
                o = skip_value(data, len, o);
            return o;
        }
        case 18: {
            skip_str(data, len, &o, true, ctx);
            int32_t n = rd_i32(data, len, &o, ctx);
            for (int32_t i = 0; i < n; i++) {
                o = skip_value(data, len, o);
                o = skip_value(data, len, o);
            }
            return o;
        }
        case 19: {
            skip_str(data, len, &o, true, ctx);
            int32_t n = rd_i32(data, len, &o, ctx);
            for (int32_t i = 0; i < n; i++) {
                skip_str(data, len, &o, true, ctx);
                o = skip_value(data, len, o);
            }
            return o;
        }
        case 22: case 24: case 28:
            if (o + 16 > len) die_fmt("truncated value in packed harvest");
            return o + 16;
        case 26:
            return skip_value(data, len, o);
        case 27:
            skip_str(data, len, &o, true, ctx);
            o = skip_value(data, len, o);
            return skip_value(data, len, o);
        case 29:
            if (o + 12 > len) die_fmt("truncated value in packed harvest");
            return o + 12;
        case 30:
            if (o + 5 > len) die_fmt("truncated value in packed harvest");
            return o + 5;
        default:
            die_fmt("unknown packed kind %u", (unsigned)kind);
            return o;
    }
}

typedef struct {
    int n;
    int rank;
    int dims[8];
} arr_harvest_t;

static bool peek_array_14(const unsigned char *data, size_t len, size_t o, arr_harvest_t *out)
{
    if (o >= len || data[o] != 14) return false;
    const char *ctx = "packed harvest";
    size_t oo = o + 1;
    skip_str(data, len, &oo, true, ctx);
    int32_t rank = rd_i32(data, len, &oo, ctx);
    if (rank < 0 || rank > 8) die_fmt("unsupported array rank %d", rank);
    int64_t total = 1;
    out->rank = (int)rank;
    for (int32_t i = 0; i < rank; i++) {
        int32_t ln = rd_i32(data, len, &oo, ctx);
        out->dims[i] = (int)ln;
        total *= (ln > 0 ? (int64_t)ln : 0);
    }
    out->n = (int)total;
    return true;
}

static void arrmap_put(smap_t *m, const char *key, const arr_harvest_t *hv)
{
    bool ins = false;
    smap_slot_t *sl = smap_upsert(m, key, true, &ins);
    arr_harvest_t *dst = sl->val ? (arr_harvest_t *)sl->val : xmalloc(sizeof(arr_harvest_t));
    *dst = *hv;
    sl->val = dst;
}

static const arr_harvest_t *arrmap_get(const smap_t *m, const char *key)
{
    if (!m) return NULL;
    smap_slot_t *sl = smap_find(m, key);
    return sl ? (const arr_harvest_t *)sl->val : NULL;
}

static void arrmap_free(smap_t *m)
{
    if (m->slots) {
        for (size_t i = 0; i < m->cap; i++) {
            free(m->slots[i].key);
            free(m->slots[i].val);
        }
    }
    free(m->slots);
    m->slots = NULL;
    m->cap = 0;
    m->len = 0;
}

static bool harvest_object_arrays(const unsigned char *payload, size_t plen, smap_t *out)
{
    smap_init(out, 16);
    if (!payload || plen == 0 || payload[0] != 19) return false;
    const char *ctx = "packed harvest";
    size_t o = 1;
    skip_str(payload, plen, &o, true, ctx);
    int32_t n = rd_i32(payload, plen, &o, ctx);
    for (int32_t i = 0; i < n; i++) {
        size_t slen = 0;
        const char *nm = rd_str_view(payload, plen, &o, &slen, true, ctx);
        arr_harvest_t hv;
        if (peek_array_14(payload, plen, o, &hv)) {
            char *k = nm ? xstrndup(nm, slen) : xstrdup("");
            arrmap_put(out, k, &hv);
            free(k);
        }
        o = skip_value(payload, plen, o);
    }
    return out->len > 0;
}

static bool first_object_payload(const unsigned char *payload, size_t plen,
                                 const unsigned char **out_ptr, size_t *out_len)
{
    if (!payload || plen == 0 || payload[0] != 14) return false;
    const char *ctx = "packed harvest";
    size_t o = 1;
    skip_str(payload, plen, &o, true, ctx);
    int32_t rank = rd_i32(payload, plen, &o, ctx);
    int64_t total = 1;
    for (int32_t i = 0; i < rank; i++) {
        int32_t ln = rd_i32(payload, plen, &o, ctx);
        total *= (int64_t)ln;
    }
    for (int64_t i = 0; i < total; i++) {
        if (o >= plen) break;
        if (payload[o] == 19) {
            size_t start = o;
            size_t end = skip_value(payload, plen, o);
            *out_ptr = payload + start;
            *out_len = end - start;
            return true;
        }
        o = skip_value(payload, plen, o);
    }
    return false;
}

typedef struct {
    int player;
    int npc;
    int projectile;
    int item;
} pool_caps_t;

static void harvest_world_section(const char *packed_dir, smap_t *world_arr, smap_t *world_objs)
{
    smap_init(world_arr, 256);
    smap_init(world_objs, 32);
    char *path = path_join(packed_dir, "world_globals.bin");
    size_t len = 0;
    char *raw = tg_read_file(path, &len);
    const unsigned char *data = (const unsigned char *)raw;
    size_t o = 0;
    uint32_t mag = rd_u32(data, len, &o, path);
    uint32_t ver = rd_u32(data, len, &o, path);
    int32_t cnt = rd_i32(data, len, &o, path);
    if (mag != PACKED_MAGIC || ver != 1 || cnt < 0)
        die_fmt("bad packed section %s", path);
    for (int32_t i = 0; i < cnt; i++) {
        size_t nlen = 0;
        const char *nm = rd_str_view(data, len, &o, &nlen, true, path);
        int32_t plen = rd_i32(data, len, &o, path);
        if (plen < 0 || o + (size_t)plen > len) die_fmt("bad packed payload %s", path);
        if (!nm) die_fmt("null packed name");
        const unsigned char *payload = data + o;
        o += (size_t)plen;

        char *name = xstrndup(nm, nlen);
        arr_harvest_t hv;
        if (peek_array_14(payload, (size_t)plen, 0, &hv)) {
            arrmap_put(world_arr, name, &hv);
        }
        smap_t nested;
        if (harvest_object_arrays(payload, (size_t)plen, &nested)) {
            smap_t *box = xmalloc(sizeof(smap_t));
            *box = nested;
            bool ins = false;
            smap_slot_t *sl = smap_upsert(world_objs, name, true, &ins);
            if (!ins && sl->val) {
                arrmap_free((smap_t *)sl->val);
                free(sl->val);
            }
            sl->val = box;
        } else {
            arrmap_free(&nested);
        }
        free(name);
    }
    free(raw);
    free(path);
}

static void harvest_collections_and_random(const char *packed_dir, pool_caps_t *caps, smap_t *layout_arr)
{
    memset(caps, 0, sizeof(*caps));
    bool has_p = false, has_n = false, has_pr = false, has_i = false;
    smap_init(layout_arr, 16);

    char *cpath = path_join(packed_dir, "collections.bin");
    size_t clen = 0;
    char *craw = tg_read_file(cpath, &clen);
    const unsigned char *cdata = (const unsigned char *)craw;
    size_t o = 0;
    uint32_t mag = rd_u32(cdata, clen, &o, cpath);
    uint32_t ver = rd_u32(cdata, clen, &o, cpath);
    int32_t cnt = rd_i32(cdata, clen, &o, cpath);
    if (mag != PACKED_MAGIC || ver != 1 || cnt < 0)
        die_fmt("bad packed section %s", cpath);

    for (int32_t i = 0; i < cnt; i++) {
        size_t nlen = 0;
        const char *nm = rd_str_view(cdata, clen, &o, &nlen, true, cpath);
        int32_t plen = rd_i32(cdata, clen, &o, cpath);
        if (plen < 0 || o + (size_t)plen > clen) die_fmt("bad packed payload %s", cpath);
        if (!nm) die_fmt("null packed name");
        const unsigned char *payload = cdata + o;
        o += (size_t)plen;

        const char *wire = NULL;
        int *cap_dst = NULL;
        bool *has_dst = NULL;
        if (nlen == 11 && memcmp(nm, "Main.player", 11) == 0) {
            wire = "Terraria.Player"; cap_dst = &caps->player; has_dst = &has_p;
        } else if (nlen == 8 && memcmp(nm, "Main.npc", 8) == 0) {
            wire = "Terraria.NPC"; cap_dst = &caps->npc; has_dst = &has_n;
        } else if (nlen == 15 && memcmp(nm, "Main.projectile", 15) == 0) {
            wire = "Terraria.Projectile"; cap_dst = &caps->projectile; has_dst = &has_pr;
        } else if (nlen == 9 && memcmp(nm, "Main.item", 9) == 0) {
            wire = "Terraria.Item"; cap_dst = &caps->item; has_dst = &has_i;
        }
        if (!wire) continue;

        arr_harvest_t hv;
        if (!peek_array_14(payload, (size_t)plen, 0, &hv))
            die_fmt("entity array %.*s is not rank-1 in packed collections", (int)nlen, nm);
        if (hv.n <= 0)
            die_fmt("entity array %.*s has no slots", (int)nlen, nm);
        *cap_dst = hv.n;
        *has_dst = true;

        smap_t *obj_map = xmalloc(sizeof(smap_t));
        const unsigned char *obj_ptr = NULL;
        size_t obj_len = 0;
        if (first_object_payload(payload, (size_t)plen, &obj_ptr, &obj_len)) {
            (void)harvest_object_arrays(obj_ptr, obj_len, obj_map);
        } else {
            smap_init(obj_map, 8);
        }
        bool ins = false;
        smap_slot_t *sl = smap_upsert(layout_arr, wire, true, &ins);
        if (!ins && sl->val) {
            arrmap_free((smap_t *)sl->val);
            free(sl->val);
        }
        sl->val = obj_map;
    }
    free(craw);
    free(cpath);

    if (!has_p) die_fmt("missing entity array harvest for player");
    if (!has_n) die_fmt("missing entity array harvest for npc");
    if (!has_pr) die_fmt("missing entity array harvest for projectile");
    if (!has_i) die_fmt("missing entity array harvest for item");

    char *rpath = path_join(packed_dir, "random.bin");
    size_t rlen = 0;
    char *rraw = tg_read_file(rpath, &rlen);
    const unsigned char *rdata = (const unsigned char *)rraw;
    o = 0;
    mag = rd_u32(rdata, rlen, &o, rpath);
    ver = rd_u32(rdata, rlen, &o, rpath);
    cnt = rd_i32(rdata, rlen, &o, rpath);
    if (mag != PACKED_MAGIC || ver != 1 || cnt < 0)
        die_fmt("bad packed section %s", rpath);
    for (int32_t i = 0; i < cnt; i++) {
        size_t nlen = 0;
        const char *nm = rd_str_view(rdata, rlen, &o, &nlen, true, rpath);
        int32_t plen = rd_i32(rdata, rlen, &o, rpath);
        if (plen < 0 || o + (size_t)plen > rlen) die_fmt("bad packed payload %s", rpath);
        if (!nm) die_fmt("null packed name");
        const unsigned char *payload = rdata + o;
        o += (size_t)plen;
        if (nlen == 10 && memcmp(nm, "Main._rand", 10) == 0 && plen > 0 && payload[0] == 19) {
            smap_t *obj_map = xmalloc(sizeof(smap_t));
            (void)harvest_object_arrays(payload, (size_t)plen, obj_map);
            bool ins = false;
            smap_slot_t *sl = smap_upsert(layout_arr, "Terraria.Utilities.UnifiedRandom", true, &ins);
            if (!ins && sl->val) {
                arrmap_free((smap_t *)sl->val);
                free(sl->val);
            }
            sl->val = obj_map;
        }
    }
    free(rraw);
    free(rpath);
}

/* ---------------- Naming & CLR type tables ---------------- */

static bool is_scalar_kind(int k)
{
    return (k >= 1 && k <= 11) || k == 13 || (k >= 20 && k <= 25) || k == 28 || k == 29;
}

static const char *kind_c_type(int k)
{
    switch (k) {
        case 1: return "uint8_t";
        case 2: return "int8_t";
        case 3: return "uint8_t";
        case 4: return "int16_t";
        case 5: return "uint16_t";
        case 6: return "int32_t";
        case 7: return "uint32_t";
        case 8: return "int64_t";
        case 9: return "uint64_t";
        case 10: return "float";
        case 11: return "double";
        case 12: return "int32_t";
        case 13: return "int32_t";
        case 20: return "tr_tick_point_t";
        case 21: return "tr_tick_point16_t";
        case 22: return "tr_tick_rect_t";
        case 23: return "tr_tick_vec2_t";
        case 24: return "tr_tick_vec2d_t";
        case 25: return "tr_tick_color_t";
        case 28: return "tr_tick_guid_t";
        case 29: return "tr_tick_datetime_t";
        case 30: return "tr_tick_slot_t";
        default: return NULL;
    }
}

static const char *tsb_name(int k)
{
    switch (k) {
        case 1: return "TSB_BOOL";
        case 2: return "TSB_I8";
        case 3: return "TSB_U8";
        case 4: return "TSB_I16";
        case 5: return "TSB_U16";
        case 6: return "TSB_I32";
        case 7: return "TSB_U32";
        case 8: return "TSB_I64";
        case 9: return "TSB_U64";
        case 10: return "TSB_F32";
        case 11: return "TSB_F64";
        case 12: return "TSB_STRING";
        case 13: return "TSB_ENUM";
        case 20: return "TSB_POINT";
        case 21: return "TSB_POINT16";
        case 22: return "TSB_RECT";
        case 23: return "TSB_VEC2";
        case 24: return "TSB_VEC2D";
        case 25: return "TSB_COLOR";
        case 28: return "TSB_GUID";
        case 29: return "TSB_DATETIME";
        case 30: return "TSB_SLOT";
        default: die_fmt("no TSB_NAME for kind %d", k); return "";
    }
}

static bool str_in_list(const char *s, const char *const *list, size_t n)
{
    for (size_t i = 0; i < n; i++) {
        if (strcmp(s, list[i]) == 0) return true;
    }
    return false;
}

static const char *const ENTITY_CLR[] = {
    "Terraria.Player", "Terraria.NPC", "Terraria.Projectile",
    "Terraria.Item", "Terraria.Entity", "Terraria.Gore", "Terraria.Dust",
};

static const char *const WORLD_FLATTEN_CLR[] = {
    "Terraria.GameContent.CoinLossRevengeSystem",
    "Terraria.GameContent.TeleportPylonsSystem",
    "Terraria.GameContent.Events.MysticLogFairiesEvent",
    "Terraria.DataStructures.TileObjectPreviewData",
    "Terraria.SceneMetrics",
};

static const char *const PLAYER_FLATTEN_CLR[] = {
    "Terraria.Mount",
};

static const char *const PLAYER_ITEM_ARRAY_FIELDS[] = {
    "inventory",
};

static const char *const PLAYER_NESTED_ITEM_FIELDS[] = {
    "lastVisualizedSelectedItem",
};

static const char *const VALUE_ARRAY_FLATTEN_CLR[] = {
    "Terraria.DataStructures.ExtraJumpState",
};

static const char *const C_KEYWORDS[] = {
    "auto", "break", "case", "char", "const", "continue", "default", "do",
    "double", "else", "enum", "extern", "float", "for", "goto", "if",
    "inline", "int", "long", "register", "restrict", "return", "short",
    "signed", "sizeof", "static", "struct", "switch", "typedef", "union",
    "unsigned", "void", "volatile", "while", "_alignas", "_alignof",
    "_atomic", "_bool", "_complex", "_generic", "_imaginary", "_noreturn",
    "_static_assert", "_thread_local", "true", "false",
};

static const char *const PREFIX_STRIP[] = {
    "Terraria.GameContent.Events.",
    "Terraria.GameContent.",
    "Terraria.",
    "Main.",
};

static const char *const ARMOR_SUBFIELDS[] = {
    "type", "stack", "dye", "headSlot", "bodySlot", "legSlot",
    "handOnSlot", "handOffSlot", "backSlot", "frontSlot", "shoeSlot",
    "waistSlot", "shieldSlot", "neckSlot", "faceSlot", "beardSlot",
    "balloonSlot", "wingSlot", "stringColor",
};

static const char *const DYE_SUBFIELDS[] = {
    "type", "stack", "dye",
};

static bool get_player_item_scalar_subfields(const char *name, const char *const **out_list, size_t *out_n)
{
    if (strcmp(name, "armor") == 0) {
        *out_list = ARMOR_SUBFIELDS;
        *out_n = sizeof(ARMOR_SUBFIELDS) / sizeof(ARMOR_SUBFIELDS[0]);
        return true;
    }
    if (strcmp(name, "dye") == 0 || strcmp(name, "miscDyes") == 0) {
        *out_list = DYE_SUBFIELDS;
        *out_n = sizeof(DYE_SUBFIELDS) / sizeof(DYE_SUBFIELDS[0]);
        return true;
    }
    return false;
}

static int get_player_chest_item_count(const char *name)
{
    if (strcmp(name, "bank4") == 0) return 40;
    return 0;
}

static bool is_two_row(const char *ident)
{
    return strcmp(ident, "projectile_identity") == 0;
}

static char *str_replace_all(const char *s, const char *from, const char *to)
{
    size_t flen = strlen(from);
    size_t tlen = strlen(to);
    sbuf_t b;
    sb_init(&b);
    const char *p = s;
    while (*p) {
        const char *hit = strstr(p, from);
        if (!hit) {
            sb_puts(&b, p);
            break;
        }
        sb_putn(&b, p, (size_t)(hit - p));
        sb_putn(&b, to, tlen);
        p = hit + flen;
    }
    return b.data;
}

static char *protect_acronyms(const char *name)
{
    static const struct { const char *a; const char *b; } repl[] = {
        {"NPCs", "Npcs"}, {"NPC", "Npc"}, {"IDs", "Ids"}, {"ID", "Id"},
        {"BGs", "Bgs"}, {"BG", "Bg"}, {"AI", "Ai"}, {"UI", "Ui"},
        {"HP", "Hp"}, {"DD2", "Dd2"},
    };
    char *cur = xstrdup(name);
    for (size_t i = 0; i < sizeof(repl) / sizeof(repl[0]); i++) {
        char *next = str_replace_all(cur, repl[i].a, repl[i].b);
        free(cur);
        cur = next;
    }
    return cur;
}

static char *camel_to_snake(const char *raw)
{
    while (*raw == '_') raw++;
    char *name = protect_acronyms(raw);
    size_t n = strlen(name);
    sbuf_t b;
    sb_init(&b);
    for (size_t i = 0; i < n; i++) {
        unsigned char ch = (unsigned char)name[i];
        if (isupper(ch)) {
            if (i > 0 && (islower((unsigned char)name[i - 1]) || isdigit((unsigned char)name[i - 1]))) {
                sb_putc(&b, '_');
            } else if (i > 0 && i + 1 < n && islower((unsigned char)name[i + 1]) && isupper((unsigned char)name[i - 1])) {
                sb_putc(&b, '_');
            }
        }
        if (ch == '+' || ch == '.' || ch == '`') {
            sb_putc(&b, '_');
        } else if (isalnum(ch) || ch == '_') {
            sb_putc(&b, (char)tolower(ch));
        } else {
            sb_putc(&b, '_');
        }
    }
    free(name);
    /* Collapse "__" -> "_" and strip leading/trailing '_' */
    char *out = xmalloc(b.len + 1);
    size_t w = 0;
    for (size_t i = 0; i < b.len; i++) {
        char c = b.data[i];
        if (c == '_' && w > 0 && out[w - 1] == '_') continue;
        out[w++] = c;
    }
    size_t start = 0;
    while (start < w && out[start] == '_') start++;
    while (w > start && out[w - 1] == '_') w--;
    memmove(out, out + start, w - start);
    out[w - start] = 0;
    sb_free(&b);
    return out;
}

static char *ident_ok(const char *raw)
{
    char *name = (!raw || !raw[0]) ? xstrdup("field") : xstrdup(raw);
    if (isdigit((unsigned char)name[0])) {
        size_t l = strlen(name);
        char *p = xmalloc(l + 3);
        p[0] = 'f'; p[1] = '_';
        memcpy(p + 2, name, l + 1);
        free(name);
        name = p;
    }
    if (str_in_list(name, C_KEYWORDS, sizeof(C_KEYWORDS) / sizeof(C_KEYWORDS[0]))) {
        size_t l = strlen(name);
        char *p = xmalloc(l + 3);
        memcpy(p, name, l);
        p[l] = '_'; p[l + 1] = 'v'; p[l + 2] = 0;
        free(name);
        name = p;
    }
    return name;
}

static char *world_ident(const char *path)
{
    const char *p = path;
    for (size_t i = 0; i < sizeof(PREFIX_STRIP) / sizeof(PREFIX_STRIP[0]); i++) {
        size_t pl = strlen(PREFIX_STRIP[i]);
        if (strncmp(p, PREFIX_STRIP[i], pl) == 0) {
            p += pl;
            break;
        }
    }
    sbuf_t joined;
    sb_init(&joined);
    bool first = true;
    while (*p) {
        const char *dot = strchr(p, '.');
        size_t slen = dot ? (size_t)(dot - p) : strlen(p);
        if (slen > 0) {
            char *part = xstrndup(p, slen);
            char *sn = camel_to_snake(part);
            free(part);
            if (sn[0]) {
                if (!first) sb_putc(&joined, '_');
                sb_puts(&joined, sn);
                first = false;
            }
            free(sn);
        }
        if (!dot) break;
        p = dot + 1;
    }
    char *res = ident_ok(joined.data);
    sb_free(&joined);
    return res;
}

static char *field_ident(const char *name)
{
    char *sn = camel_to_snake(name);
    char *res = ident_ok(sn);
    free(sn);
    return res;
}

static char *layout_ident(const char *wire)
{
    const char *comma = strchr(wire, ',');
    char *s = comma ? xstrndup(wire, (size_t)(comma - wire)) : xstrdup(wire);
    for (char *p = s; *p; p++) {
        if (*p == '+') *p = '.';
    }
    /* Split on '.' */
    size_t cap = 8, n = 0;
    const char **parts = xmalloc(cap * sizeof(char *));
    char *p = s;
    for (;;) {
        if (n == cap) { cap *= 2; parts = xrealloc(parts, cap * sizeof(char *)); }
        parts[n++] = p;
        char *dot = strchr(p, '.');
        if (!dot) break;
        *dot = 0;
        p = dot + 1;
    }
    const char *tail = n > 0 ? parts[n - 1] : "obj";
    char *res = NULL;
    if (n >= 2 && (strcmp(tail, "Player") == 0 || strcmp(tail, "NPC") == 0 ||
                   strcmp(tail, "Projectile") == 0 || strcmp(tail, "Item") == 0)) {
        if (strcmp(parts[n - 2], "Terraria") != 0) {
            sbuf_t b;
            sb_init(&b);
            sb_printf(&b, "%s_%s", parts[n - 2], tail);
            char *sn = camel_to_snake(b.data);
            res = ident_ok(sn);
            free(sn);
            sb_free(&b);
        } else {
            char *sn = camel_to_snake(tail);
            res = ident_ok(sn);
            free(sn);
        }
    } else {
        char *sn = camel_to_snake(tail);
        res = ident_ok(sn);
        free(sn);
    }
    free(parts);
    free(s);
    return res;
}

static char *strip_assembly(const char *clr)
{
    int depth = 0;
    size_t end = strlen(clr);
    for (size_t i = 0; clr[i]; i++) {
        if (clr[i] == '[') depth++;
        else if (clr[i] == ']') depth--;
        else if (clr[i] == ',' && depth == 0) { end = i; break; }
    }
    size_t start = 0;
    while (start < end && isspace((unsigned char)clr[start])) start++;
    while (end > start && isspace((unsigned char)clr[end - 1])) end--;
    return xstrndup(clr + start, end - start);
}

static char *peel_array(const char *clr, int *out_rank)
{
    char *s = strip_assembly(clr);
    size_t l = strlen(s);
    if (l >= 3 && strcmp(s + l - 3, "[,]") == 0) {
        s[l - 3] = 0;
        if (out_rank) *out_rank = 2;
        return s;
    }
    if (l >= 4 && strcmp(s + l - 4, "[,,]") == 0) {
        s[l - 4] = 0;
        if (out_rank) *out_rank = 3;
        return s;
    }
    if (l >= 2 && strcmp(s + l - 2, "[]") == 0) {
        s[l - 2] = 0;
        if (out_rank) *out_rank = 1;
        return s;
    }
    if (out_rank) *out_rank = 0;
    return s;
}

static int kind_from_clr(const char *clr)
{
    static const struct { const char *name; int kind; } tbl[] = {
        {"System.Boolean", 1}, {"System.SByte", 2}, {"System.Byte", 3},
        {"System.Int16", 4}, {"System.UInt16", 5}, {"System.Int32", 6},
        {"System.UInt32", 7}, {"System.Int64", 8}, {"System.UInt64", 9},
        {"System.Single", 10}, {"System.Double", 11}, {"System.String", 12},
        {"Microsoft.Xna.Framework.Point", 20}, {"Terraria.DataStructures.Point16", 21},
        {"Microsoft.Xna.Framework.Rectangle", 22}, {"Microsoft.Xna.Framework.Vector2", 23},
        {"Microsoft.Xna.Framework.Vector2D", 24}, {"Microsoft.Xna.Framework.Color", 25},
        {"System.Guid", 28}, {"System.DateTime", 29},
    };
    char *s = strip_assembly(clr);
    int res = 19;
    bool matched = false;
    for (size_t i = 0; i < sizeof(tbl) / sizeof(tbl[0]); i++) {
        if (strcmp(s, tbl[i].name) == 0) { res = tbl[i].kind; matched = true; break; }
    }
    if (!matched) {
        size_t l = strlen(s);
        if ((l >= 2 && strcmp(s + l - 2, "[]") == 0) || strstr(s, "[,") != NULL) res = 14;
        else if (strncmp(s, "System.Collections.Generic.List`", 32) == 0) res = 15;
        else if (strncmp(s, "System.Collections.Generic.Queue`", 33) == 0) res = 16;
        else if (strncmp(s, "System.Collections.Generic.HashSet`", 35) == 0) res = 17;
        else if (strncmp(s, "System.Collections.Generic.Dictionary`", 38) == 0) res = 18;
    }
    free(s);
    return res;
}

static bool is_value_layout(const jval_t *layout)
{
    const char *bt = j_get_str(layout, "base_type");
    return bt && strcmp(bt, "System.ValueType") == 0;
}

/* ---------------- Plan structures ---------------- */

typedef struct {
    char *ident;
    char *ctype;
    int dims[8];
    int ndims;
    char *comment;
} member_t;

typedef struct {
    int section;
    char *name;
    char *sub; /* NULL if none */
    char *kind;
    int elem_kind;
    int count;
    char *offset_expr;
    int layout_index;
} bind_row_t;

typedef struct {
    char *layout;
    char *name;
    char *reason;
} unbound_row_t;

typedef struct {
    char *wire;
    char *ident;
    member_t *members;
    size_t nmembers, cmember;
    bind_row_t *binds;
    size_t nbinds, cbind;
    unbound_row_t *unbound;
    size_t nunbound, cunbound;
    char **used_nested;
    size_t nused, cused;
} layout_plan_t;

static layout_plan_t *plan_new(const char *wire, const char *ident)
{
    layout_plan_t *p = xcalloc(1, sizeof(layout_plan_t));
    p->wire = xstrdup(wire);
    p->ident = xstrdup(ident);
    return p;
}

static void plan_free(layout_plan_t *p)
{
    if (!p) return;
    free(p->wire);
    free(p->ident);
    for (size_t i = 0; i < p->nmembers; i++) {
        free(p->members[i].ident);
        free(p->members[i].ctype);
        free(p->members[i].comment);
    }
    free(p->members);
    for (size_t i = 0; i < p->nbinds; i++) {
        free(p->binds[i].name);
        free(p->binds[i].sub);
        free(p->binds[i].kind);
        free(p->binds[i].offset_expr);
    }
    free(p->binds);
    for (size_t i = 0; i < p->nunbound; i++) {
        free(p->unbound[i].layout);
        free(p->unbound[i].name);
        free(p->unbound[i].reason);
    }
    free(p->unbound);
    for (size_t i = 0; i < p->nused; i++) free(p->used_nested[i]);
    free(p->used_nested);
    free(p);
}

static void plan_add_member(layout_plan_t *p, const char *ident, const char *ctype,
                            const int *dims, int ndims, const char *comment)
{
    if (p->nmembers == p->cmember) {
        p->cmember = p->cmember ? p->cmember * 2 : 32;
        p->members = xrealloc(p->members, p->cmember * sizeof(member_t));
    }
    member_t *m = &p->members[p->nmembers++];
    m->ident = xstrdup(ident);
    m->ctype = xstrdup(ctype);
    m->ndims = ndims;
    for (int i = 0; i < ndims; i++) m->dims[i] = dims[i];
    m->comment = xstrdup(comment);
}

static void plan_add_bind(layout_plan_t *p, int section, const char *name, const char *sub,
                          const char *kind, int elem_kind, int count,
                          const char *offset_expr, int layout_index)
{
    if (p->nbinds == p->cbind) {
        p->cbind = p->cbind ? p->cbind * 2 : 32;
        p->binds = xrealloc(p->binds, p->cbind * sizeof(bind_row_t));
    }
    bind_row_t *b = &p->binds[p->nbinds++];
    b->section = section;
    b->name = xstrdup(name);
    b->sub = sub ? xstrdup(sub) : NULL;
    b->kind = xstrdup(kind);
    b->elem_kind = elem_kind;
    b->count = count;
    b->offset_expr = xstrdup(offset_expr);
    b->layout_index = layout_index;
}

static void plan_add_unbound(layout_plan_t *p, const char *layout, const char *name, const char *reason)
{
    if (p->nunbound == p->cunbound) {
        p->cunbound = p->cunbound ? p->cunbound * 2 : 16;
        p->unbound = xrealloc(p->unbound, p->cunbound * sizeof(unbound_row_t));
    }
    unbound_row_t *u = &p->unbound[p->nunbound++];
    u->layout = xstrdup(layout);
    u->name = xstrdup(name);
    u->reason = xstrdup(reason);
}

static void plan_add_used(layout_plan_t *p, const char *wire)
{
    for (size_t i = 0; i < p->nused; i++) {
        if (strcmp(p->used_nested[i], wire) == 0) return;
    }
    if (p->nused == p->cused) {
        p->cused = p->cused ? p->cused * 2 : 8;
        p->used_nested = xrealloc(p->used_nested, p->cused * sizeof(char *));
    }
    p->used_nested[p->nused++] = xstrdup(wire);
}

/* ---------------- Classification ---------------- */

typedef enum {
    ARR_UNBOUND = 0,
    ARR_SCALAR,
    ARR_ITEM_ARRAY,
    ARR_VALUE_ARRAY,
} arr_mode_t;

static arr_mode_t classify_array(const char *clr, const arr_harvest_t *hv,
                                 const smap_t *layouts, const char *name,
                                 char **out_reason)
{
    *out_reason = NULL;
    int rank = 0;
    char *elem = peel_array(clr, &rank);
    int ek = kind_from_clr(elem);
    if (!hv) {
        free(elem);
        *out_reason = xstrdup("array length not in packed schema evidence");
        return ARR_UNBOUND;
    }
    if (hv->n <= 0) {
        free(elem);
        *out_reason = xstrdup("zero-length array");
        return ARR_UNBOUND;
    }
    if (hv->n > MAX_ARRAY_ELEMS) {
        sbuf_t b;
        sb_init(&b);
        sb_printf(&b, "array too large (%d)", hv->n);
        free(elem);
        *out_reason = b.data;
        return ARR_UNBOUND;
    }
    if (is_scalar_kind(ek) || ek == 12) {
        free(elem);
        return ARR_SCALAR;
    }
    if (ek == 19) {
        if (name && str_in_list(name, PLAYER_ITEM_ARRAY_FIELDS,
                                sizeof(PLAYER_ITEM_ARRAY_FIELDS) / sizeof(PLAYER_ITEM_ARRAY_FIELDS[0])) &&
            strcmp(elem, "Terraria.Item") == 0) {
            free(elem);
            return ARR_ITEM_ARRAY;
        }
        smap_slot_t *sl = smap_find(layouts, elem);
        const jval_t *lay = sl ? (const jval_t *)sl->val : NULL;
        if (lay && is_value_layout(lay) && hv->n <= MAX_VALUE_ARRAY &&
            j_get_int_def(lay, "field_count", 0) > 0) {
            free(elem);
            return ARR_VALUE_ARRAY;
        }
        sbuf_t b;
        sb_init(&b);
        sb_printf(&b, "array of %s not flattened", elem);
        free(elem);
        *out_reason = b.data;
        return ARR_UNBOUND;
    }
    sbuf_t b;
    sb_init(&b);
    sb_printf(&b, "array element kind %d not flattened", ek);
    free(elem);
    *out_reason = b.data;
    return ARR_UNBOUND;
}

static bool flattenable_object(const char *clr, const smap_t *layouts, bool allow_world, char **out_reason)
{
    *out_reason = NULL;
    if (str_in_list(clr, ENTITY_CLR, sizeof(ENTITY_CLR) / sizeof(ENTITY_CLR[0]))) {
        *out_reason = xstrdup("entity reference");
        return false;
    }
    smap_slot_t *sl = smap_find(layouts, clr);
    const jval_t *lay = sl ? (const jval_t *)sl->val : NULL;
    if (!lay) {
        sbuf_t b;
        sb_init(&b);
        sb_printf(&b, "unknown object layout %s", clr);
        *out_reason = b.data;
        return false;
    }
    if (j_get_int_def(lay, "field_count", 0) == 0) {
        *out_reason = xstrdup("empty object layout");
        return false;
    }
    if (is_value_layout(lay)) return true;
    if (allow_world && str_in_list(clr, WORLD_FLATTEN_CLR,
                                   sizeof(WORLD_FLATTEN_CLR) / sizeof(WORLD_FLATTEN_CLR[0])))
        return true;
    if (str_in_list(clr, PLAYER_FLATTEN_CLR,
                    sizeof(PLAYER_FLATTEN_CLR) / sizeof(PLAYER_FLATTEN_CLR[0])))
        return true;
    *out_reason = xstrdup("class reference not flattened");
    return false;
}

/* ---------------- Planning ---------------- */

static layout_plan_t *plan_layout(const char *wire, const jval_t *layout,
                                  const smap_t *layouts, const smap_t *harvest,
                                  int section, bool allow_world_flatten,
                                  smap_t *nested_plans, int depth)
{
    char *ident = NULL;
    if (strcmp(wire, "Terraria.Player") == 0) ident = xstrdup("player");
    else if (strcmp(wire, "Terraria.NPC") == 0) ident = xstrdup("npc");
    else if (strcmp(wire, "Terraria.Projectile") == 0) ident = xstrdup("projectile");
    else if (strcmp(wire, "Terraria.Item") == 0) ident = xstrdup("item");
    else if (strcmp(wire, "Terraria.Utilities.UnifiedRandom") == 0) ident = xstrdup("unified_random");
    else ident = layout_ident(wire);

    layout_plan_t *plan = plan_new(wire, ident);
    const jval_t *fields = j_obj_get(layout, "fields");
    size_t nf = fields->u.arr.n;

    /* unique_idents over all fields up front */
    char **idents = xmalloc((nf ? nf : 1) * sizeof(char *));
    smap_t seen;
    smap_init(&seen, nf * 2 + 16);
    for (size_t i = 0; i < nf; i++) {
        const jval_t *f = fields->u.arr.items[i];
        char *base = field_ident(j_get_str(f, "name"));
        bool ins = false;
        smap_slot_t *sl = smap_upsert(&seen, base, true, &ins);
        int64_t n = ins ? 0 : sl->ival;
        sl->ival = n + 1;
        if (n > 0) {
            sbuf_t b;
            sb_init(&b);
            sb_printf(&b, "%s_%lld", base, (long long)n);
            idents[i] = ident_ok(b.data);
            sb_free(&b);
            free(base);
        } else {
            idents[i] = base;
        }
    }
    smap_free(&seen, true);

    for (size_t idx = 0; idx < nf; idx++) {
        const jval_t *f = fields->u.arr.items[idx];
        int kind = (int)j_get_int_def(f, "kind", -1);
        const char *clr = j_get_str(f, "clr_type");
        const char *name = j_get_str(f, "name");
        const char *member_ident = idents[idx];

        sbuf_t path_sb;
        sb_init(&path_sb);
        sb_printf(&path_sb, "%s.%s", wire, name);
        const char *path = path_sb.data;

        if (is_scalar_kind(kind)) {
            plan_add_member(plan, member_ident, kind_c_type(kind), NULL, 0, path);
            plan_add_bind(plan, section, name, NULL, tsb_name(kind), 0, 1, member_ident, (int)idx);
            sb_free(&path_sb);
            continue;
        }
        if (kind == 12) {
            sbuf_t cm; sb_init(&cm); sb_printf(&cm, "%s string pool index", path);
            plan_add_member(plan, member_ident, "int32_t", NULL, 0, cm.data);
            plan_add_bind(plan, section, name, NULL, "TSB_STRING", 0, 1, member_ident, (int)idx);
            sb_free(&cm); sb_free(&path_sb);
            continue;
        }
        if (kind == 30) {
            plan_add_member(plan, member_ident, "tr_tick_slot_t", NULL, 0, path);
            plan_add_bind(plan, section, name, NULL, "TSB_SLOT", 0, 1, member_ident, (int)idx);
            sb_free(&path_sb);
            continue;
        }
        if (kind == 15 || kind == 16 || kind == 17) {
            sbuf_t cm; sb_init(&cm); sb_printf(&cm, "%s collection count", path);
            plan_add_member(plan, member_ident, "int32_t", NULL, 0, cm.data);
            plan_add_bind(plan, section, name, NULL, "TSB_SEQ_COUNT", kind, 1, member_ident, (int)idx);
            plan_add_unbound(plan, wire, name, "collection elements remain in checkpoint tree");
            sb_free(&cm); sb_free(&path_sb);
            continue;
        }
        if (kind == 14) {
            const arr_harvest_t *hv = arrmap_get(harvest, name);
            int rank = 0;
            char *elem_clr = peel_array(clr, &rank);
            char *elem_stripped = strip_assembly(elem_clr);

            if (strcmp(wire, "Terraria.Player") == 0 &&
                strcmp(name, "inventory") == 0 &&
                strcmp(elem_stripped, "Terraria.Item") == 0 &&
                hv != NULL) {
                if (hv->n <= 0 || hv->n > MAX_VALUE_ARRAY) {
                    sbuf_t r; sb_init(&r);
                    sb_printf(&r, "Player.inventory length %d not flattened", hv->n);
                    plan_add_unbound(plan, wire, name, r.data);
                    sb_free(&r);
                } else {
                    int fallback_d[1] = {hv->n};
                    const int *dims = hv->rank > 0 ? hv->dims : fallback_d;
                    int ndims = hv->rank > 0 ? hv->rank : 1;
                    plan_add_member(plan, member_ident, "tr_tick_item_t", dims, ndims, path);
                    plan_add_bind(plan, section, name, NULL, "TSB_OBJECT_ARRAY",
                                  ITEM_SECTION, hv->n, member_ident, (int)idx);
                }
                free(elem_stripped); free(elem_clr); sb_free(&path_sb);
                continue;
            }

            const char *const *subfields = NULL;
            size_t nsub = 0;
            if (strcmp(elem_stripped, "Terraria.Item") == 0 &&
                get_player_item_scalar_subfields(name, &subfields, &nsub) &&
                hv != NULL) {
                smap_slot_t *isl = smap_find(layouts, "Terraria.Item");
                const jval_t *item_lay = isl ? (const jval_t *)isl->val : NULL;
                if (!item_lay) die_fmt("missing Terraria.Item layout for %s", name);
                if (hv->n <= 0) {
                    plan_add_unbound(plan, wire, name, "zero-length Item array");
                } else {
                    const jval_t *ifields = j_obj_get(item_lay, "fields");
                    char *name_fi = field_ident(name);
                    int fallback_d[1] = {hv->n};
                    const int *dims = hv->rank > 0 ? hv->dims : fallback_d;
                    int ndims = hv->rank > 0 ? hv->rank : 1;
                    for (size_t s = 0; s < nsub; s++) {
                        const char *subname = subfields[s];
                        const jval_t *sf = NULL;
                        for (size_t k = 0; k < ifields->u.arr.n; k++) {
                            const jval_t *cand = ifields->u.arr.items[k];
                            if (strcmp(j_get_str(cand, "name"), subname) == 0) { sf = cand; break; }
                        }
                        if (!sf) die_fmt("Item field %s missing for %s", subname, name);
                        int sk = (int)j_get_int_def(sf, "kind", -1);
                        if (!is_scalar_kind(sk))
                            die_fmt("Item field %s kind %d not scalar for %s", subname, sk, name);
                        char *sub_fi = field_ident(subname);
                        sbuf_t mn; sb_init(&mn);
                        sb_printf(&mn, "%s_%s", name_fi, sub_fi);
                        char *member_name = ident_ok(mn.data);
                        sb_free(&mn); free(sub_fi);

                        sbuf_t cm; sb_init(&cm);
                        sb_printf(&cm, "%s.%s", path, subname);
                        plan_add_member(plan, member_name, kind_c_type(sk), dims, ndims, cm.data);
                        plan_add_bind(plan, section, name, subname, "TSB_ARRAY", sk, hv->n,
                                      member_name, (int)idx);
                        sb_free(&cm); free(member_name);
                    }
                    free(name_fi);
                }
                free(elem_stripped); free(elem_clr); sb_free(&path_sb);
                continue;
            }
            free(elem_stripped);

            char *reason = NULL;
            arr_mode_t mode = classify_array(clr, hv, layouts, name, &reason);
            if (mode == ARR_SCALAR && hv != NULL) {
                int ek = kind_from_clr(elem_clr);
                const char *ctype = (ek != 12 && kind_c_type(ek)) ? kind_c_type(ek) : "int32_t";
                plan_add_member(plan, member_ident, ctype, hv->dims, hv->rank, path);
                plan_add_bind(plan, section, name, NULL, "TSB_ARRAY", ek, hv->n, member_ident, (int)idx);
                free(reason); free(elem_clr); sb_free(&path_sb);
                continue;
            }
            if (mode == ARR_ITEM_ARRAY && hv != NULL) {
                plan_add_member(plan, member_ident, "tr_tick_item_t", hv->dims, hv->rank, path);
                plan_add_bind(plan, section, name, NULL, "TSB_ITEM_LAYOUT", 0, hv->n, member_ident, (int)idx);
                free(reason); free(elem_clr); sb_free(&path_sb);
                continue;
            }
            if (mode == ARR_VALUE_ARRAY) {
                if (!str_in_list(elem_clr, VALUE_ARRAY_FLATTEN_CLR,
                                 sizeof(VALUE_ARRAY_FLATTEN_CLR) / sizeof(VALUE_ARRAY_FLATTEN_CLR[0])) ||
                    hv == NULL) {
                    plan_add_unbound(plan, wire, name, "array of value-type objects not flattened");
                    free(reason); free(elem_clr); sb_free(&path_sb);
                    continue;
                }
                smap_slot_t *nsl = smap_find(nested_plans, elem_clr);
                layout_plan_t *nplan = nsl ? (layout_plan_t *)nsl->val : NULL;
                if (!nplan) {
                    smap_slot_t *lsl = smap_find(layouts, elem_clr);
                    nplan = plan_layout(elem_clr, (const jval_t *)lsl->val, layouts,
                                        NULL, section, false, nested_plans, depth + 1);
                    bool ins = false;
                    smap_slot_t *wsl = smap_upsert(nested_plans, elem_clr, true, &ins);
                    wsl->val = nplan;
                }
                plan_add_used(plan, elem_clr);
                sbuf_t ct; sb_init(&ct);
                sb_printf(&ct, "tr_tick_%s_t", nplan->ident);
                int d1[1] = {hv->n};
                plan_add_member(plan, member_ident, ct.data, d1, 1, path);
                sb_free(&ct);
                for (int i = 0; i < hv->n; i++) {
                    for (size_t b = 0; b < nplan->nbinds; b++) {
                        const bind_row_t *brow = &nplan->binds[b];
                        if (brow->sub != NULL) {
                            sbuf_t un; sb_init(&un);
                            sb_printf(&un, "%s[%d].%s.%s", name, i, brow->name, brow->sub);
                            plan_add_unbound(plan, wire, un.data, "nested depth");
                            sb_free(&un);
                            continue;
                        }
                        sbuf_t off; sb_init(&off);
                        sb_printf(&off,
                                  "(offsetof(tr_tick_%s_t, %s) + (size_t)%d * sizeof(tr_tick_%s_t) + offsetof(tr_tick_%s_t, %s))",
                                  ident, member_ident, i, nplan->ident, nplan->ident, brow->offset_expr);
                        plan_add_bind(plan, section, name, brow->name, brow->kind,
                                      brow->elem_kind, i, off.data, (int)idx);
                        sb_free(&off);
                    }
                }
                free(reason); free(elem_clr); sb_free(&path_sb);
                continue;
            }
            plan_add_unbound(plan, wire, name, (reason && reason[0]) ? reason : "array not flattened");
            free(reason); free(elem_clr); sb_free(&path_sb);
            continue;
        }
        if (kind == 19) {
            if (str_in_list(name, PLAYER_NESTED_ITEM_FIELDS,
                            sizeof(PLAYER_NESTED_ITEM_FIELDS) / sizeof(PLAYER_NESTED_ITEM_FIELDS[0])) &&
                strcmp(clr, "Terraria.Item") == 0) {
                plan_add_member(plan, member_ident, "tr_tick_item_t", NULL, 0, path);
                plan_add_bind(plan, section, name, NULL, "TSB_ITEM_LAYOUT", 0, 1, member_ident, (int)idx);
                sb_free(&path_sb);
                continue;
            }
            int chest_n = get_player_chest_item_count(name);
            if (strcmp(wire, "Terraria.Player") == 0 && chest_n > 0) {
                char *clr_stripped = strip_assembly(clr);
                bool is_chest = (strcmp(clr_stripped, "Terraria.Chest") == 0);
                free(clr_stripped);
                if (is_chest) {
                    char *name_fi = field_ident(name);
                    sbuf_t ci; sb_init(&ci); sb_printf(&ci, "%s_item", name_fi);
                    char *chest_ident = ident_ok(ci.data);
                    sb_free(&ci); free(name_fi);
                    sbuf_t cm; sb_init(&cm); sb_printf(&cm, "%s.item", path);
                    int d1[1] = {chest_n};
                    plan_add_member(plan, chest_ident, "tr_tick_item_t", d1, 1, cm.data);
                    plan_add_bind(plan, section, name, "item", "TSB_OBJECT_ARRAY",
                                  ITEM_SECTION, chest_n, chest_ident, (int)idx);
                    sb_free(&cm); free(chest_ident); sb_free(&path_sb);
                    continue;
                }
            }
            char *reason = NULL;
            if (!flattenable_object(clr, layouts, allow_world_flatten && depth == 0, &reason)) {
                plan_add_unbound(plan, wire, name, reason);
                free(reason); sb_free(&path_sb);
                continue;
            }
            smap_slot_t *nsl = smap_find(nested_plans, clr);
            layout_plan_t *nplan = nsl ? (layout_plan_t *)nsl->val : NULL;
            if (!nplan) {
                smap_slot_t *lsl = smap_find(layouts, clr);
                nplan = plan_layout(clr, (const jval_t *)lsl->val, layouts,
                                    NULL, section, false, nested_plans, depth + 1);
                bool ins = false;
                smap_slot_t *wsl = smap_upsert(nested_plans, clr, true, &ins);
                wsl->val = nplan;
            }
            plan_add_used(plan, clr);
            sbuf_t ct; sb_init(&ct);
            sb_printf(&ct, "tr_tick_%s_t", nplan->ident);
            plan_add_member(plan, member_ident, ct.data, NULL, 0, path);
            sb_free(&ct);
            for (size_t b = 0; b < nplan->nbinds; b++) {
                const bind_row_t *brow = &nplan->binds[b];
                sbuf_t off; sb_init(&off);
                sb_printf(&off, "%s.%s", member_ident, brow->offset_expr);
                if (brow->sub != NULL) {
                    sbuf_t sub; sb_init(&sub);
                    sb_printf(&sub, "%s.%s", brow->name, brow->sub);
                    plan_add_bind(plan, section, name, sub.data, brow->kind,
                                  brow->elem_kind, brow->count, off.data, (int)idx);
                    sb_free(&sub);
                } else {
                    plan_add_bind(plan, section, name, brow->name, brow->kind,
                                  brow->elem_kind, brow->count, off.data, (int)idx);
                }
                sb_free(&off);
            }
            for (size_t u = 0; u < nplan->nunbound; u++) {
                sbuf_t un; sb_init(&un);
                sb_printf(&un, "%s.%s", name, nplan->unbound[u].name);
                plan_add_unbound(plan, wire, un.data, nplan->unbound[u].reason);
                sb_free(&un);
            }
            sb_free(&path_sb);
            continue;
        }
        sbuf_t r; sb_init(&r);
        sb_printf(&r, "kind %d not flattened", kind);
        plan_add_unbound(plan, wire, name, r.data);
        sb_free(&r);
        sb_free(&path_sb);
    }

    for (size_t i = 0; i < nf; i++) free(idents[i]);
    free(idents);
    free(ident);
    return plan;
}

static int cmp_field_by_path(const void *a, const void *b)
{
    const jval_t *fa = *(const jval_t *const *)a;
    const jval_t *fb = *(const jval_t *const *)b;
    return strcmp(j_get_str(fa, "path"), j_get_str(fb, "path"));
}

static layout_plan_t *plan_world(const jval_t *schema, const smap_t *layouts,
                                 const smap_t *harvest, smap_t *nested_plans,
                                 const smap_t *object_harvest)
{
    layout_plan_t *plan = plan_new("world_globals", "world");
    const jval_t *all_fields = j_obj_get(schema, "fields");
    const jval_t **wfields = xmalloc((all_fields->u.arr.n ? all_fields->u.arr.n : 1) * sizeof(jval_t *));
    size_t nw = 0;
    for (size_t i = 0; i < all_fields->u.arr.n; i++) {
        const jval_t *f = all_fields->u.arr.items[i];
        const char *act = j_get_str(f, "action");
        const char *sec = j_get_str(f, "section");
        if (act && strcmp(act, "include") == 0 && j_get_bool(f, "static") &&
            sec && strcmp(sec, "world_globals") == 0) {
            wfields[nw++] = f;
        }
    }
    qsort(wfields, nw, sizeof(jval_t *), cmp_field_by_path);

    smap_t used;
    smap_init(&used, nw * 2 + 16);

    for (size_t i = 0; i < nw; i++) {
        const jval_t *field = wfields[i];
        const char *path = j_get_str(field, "path");
        int kind = (int)j_get_int_def(field, "kind", -1);
        const char *clr = j_get_str(field, "clr_type");

        char *base = world_ident(path);
        bool ins = false;
        smap_slot_t *usl = smap_upsert(&used, base, true, &ins);
        int64_t n = ins ? 0 : usl->ival;
        usl->ival = n + 1;
        char *member_ident = NULL;
        if (n == 0) {
            member_ident = ident_ok(base);
        } else {
            sbuf_t mb; sb_init(&mb);
            sb_printf(&mb, "%s_%lld", base, (long long)n);
            member_ident = ident_ok(mb.data);
            sb_free(&mb);
        }
        free(base);

        if (is_scalar_kind(kind)) {
            plan_add_member(plan, member_ident, kind_c_type(kind), NULL, 0, path);
            plan_add_bind(plan, WORLD_SECTION, path, NULL, tsb_name(kind), 0, 1, member_ident, -1);
            free(member_ident);
            continue;
        }
        if (kind == 12) {
            sbuf_t cm; sb_init(&cm); sb_printf(&cm, "%s string", path);
            plan_add_member(plan, member_ident, "int32_t", NULL, 0, cm.data);
            plan_add_bind(plan, WORLD_SECTION, path, NULL, "TSB_STRING", 0, 1, member_ident, -1);
            sb_free(&cm); free(member_ident);
            continue;
        }
        if (kind == 30) {
            plan_add_member(plan, member_ident, "tr_tick_slot_t", NULL, 0, path);
            plan_add_bind(plan, WORLD_SECTION, path, NULL, "TSB_SLOT", 0, 1, member_ident, -1);
            free(member_ident);
            continue;
        }
        if (kind == 15 || kind == 16 || kind == 17) {
            sbuf_t cm; sb_init(&cm); sb_printf(&cm, "%s count", path);
            plan_add_member(plan, member_ident, "int32_t", NULL, 0, cm.data);
            plan_add_bind(plan, WORLD_SECTION, path, NULL, "TSB_SEQ_COUNT", kind, 1, member_ident, -1);
            plan_add_unbound(plan, "world_globals", path, "collection elements remain in checkpoint tree");
            sb_free(&cm); free(member_ident);
            continue;
        }
        if (kind == 14) {
            const arr_harvest_t *hv = arrmap_get(harvest, path);
            char *reason = NULL;
            arr_mode_t mode = classify_array(clr, hv, layouts, "", &reason);
            if (mode == ARR_SCALAR && hv != NULL) {
                int rank = 0;
                char *elem = peel_array(clr, &rank);
                int ek = kind_from_clr(elem);
                const char *ctype = (ek != 12 && kind_c_type(ek)) ? kind_c_type(ek) : "int32_t";
                plan_add_member(plan, member_ident, ctype, hv->dims, hv->rank, path);
                plan_add_bind(plan, WORLD_SECTION, path, NULL, "TSB_ARRAY", ek, hv->n, member_ident, -1);
                free(elem); free(reason); free(member_ident);
                continue;
            }
            plan_add_unbound(plan, "world_globals", path, (reason && reason[0]) ? reason : "array not flattened");
            free(reason); free(member_ident);
            continue;
        }
        if (kind == 19) {
            char *clr_stripped = strip_assembly(clr);
            bool is_mouse_item = (strcmp(path, "Main.mouseItem") == 0 &&
                                  strcmp(clr_stripped, "Terraria.Item") == 0);
            free(clr_stripped);
            if (is_mouse_item) {
                plan_add_member(plan, member_ident, "tr_tick_item_t", NULL, 0, path);
                plan_add_bind(plan, WORLD_SECTION, path, NULL, "TSB_ITEM_LAYOUT", 0, 1, member_ident, -1);
                free(member_ident);
                continue;
            }
            char *reason = NULL;
            if (!flattenable_object(clr, layouts, true, &reason)) {
                plan_add_unbound(plan, "world_globals", path, reason);
                free(reason); free(member_ident);
                continue;
            }
            const smap_t *obj_hv = NULL;
            if (object_harvest) {
                smap_slot_t *osl = smap_find(object_harvest, path);
                if (osl) obj_hv = (const smap_t *)osl->val;
            }
            bool has_obj_hv = (obj_hv && obj_hv->len > 0);
            smap_slot_t *nsl = smap_find(nested_plans, clr);
            layout_plan_t *nplan = nsl ? (layout_plan_t *)nsl->val : NULL;
            if (!nplan || has_obj_hv) {
                smap_slot_t *lsl = smap_find(layouts, clr);
                layout_plan_t *fresh = plan_layout(clr, (const jval_t *)lsl->val, layouts,
                                                   obj_hv, WORLD_SECTION, true, nested_plans, 1);
                bool nins = false;
                smap_slot_t *wsl = smap_upsert(nested_plans, clr, true, &nins);
                if (!nins && wsl->val) plan_free((layout_plan_t *)wsl->val);
                wsl->val = fresh;
                nplan = fresh;
            }
            plan_add_used(plan, clr);
            sbuf_t ct; sb_init(&ct);
            sb_printf(&ct, "tr_tick_%s_t", nplan->ident);
            plan_add_member(plan, member_ident, ct.data, NULL, 0, path);
            sb_free(&ct);
            for (size_t b = 0; b < nplan->nbinds; b++) {
                const bind_row_t *brow = &nplan->binds[b];
                if (brow->sub != NULL) {
                    sbuf_t un; sb_init(&un);
                    sb_printf(&un, "%s.%s", path, brow->name);
                    plan_add_unbound(plan, "world_globals", un.data, "nested depth");
                    sb_free(&un);
                    continue;
                }
                sbuf_t off; sb_init(&off);
                sb_printf(&off, "%s.%s", member_ident, brow->offset_expr);
                plan_add_bind(plan, WORLD_SECTION, path, brow->name, brow->kind,
                              brow->elem_kind, brow->count, off.data, -1);
                sb_free(&off);
            }
            for (size_t u = 0; u < nplan->nunbound; u++) {
                sbuf_t un; sb_init(&un);
                sb_printf(&un, "%s.%s", path, nplan->unbound[u].name);
                plan_add_unbound(plan, "world_globals", un.data, nplan->unbound[u].reason);
                sb_free(&un);
            }
            free(member_ident);
            continue;
        }
        sbuf_t r; sb_init(&r);
        sb_printf(&r, "kind %d not flattened", kind);
        plan_add_unbound(plan, "world_globals", path, r.data);
        sb_free(&r);
        free(member_ident);
    }

    smap_free(&used, true);
    free(wfields);
    return plan;
}

/* ---------------- Topological sort & emission ---------------- */

typedef struct {
    const smap_t *nested_plans;
    smap_t seen;
    layout_plan_t **order;
    size_t norder, corder;
} topo_ctx_t;

static void topo_walk(topo_ctx_t *ctx, const char *wire)
{
    if (smap_find(&ctx->seen, wire)) return;
    bool ins = false;
    smap_upsert(&ctx->seen, wire, true, &ins);
    smap_slot_t *sl = smap_find(ctx->nested_plans, wire);
    if (!sl || !sl->val) return;
    layout_plan_t *plan = (layout_plan_t *)sl->val;

    if (plan->nused > 0) {
        const char **deps = xmalloc(plan->nused * sizeof(char *));
        for (size_t i = 0; i < plan->nused; i++) deps[i] = plan->used_nested[i];
        qsort(deps, plan->nused, sizeof(char *), tg_cmp_str);
        for (size_t i = 0; i < plan->nused; i++) topo_walk(ctx, deps[i]);
        free(deps);
    }
    if (ctx->norder == ctx->corder) {
        ctx->corder = ctx->corder ? ctx->corder * 2 : 16;
        ctx->order = xrealloc(ctx->order, ctx->corder * sizeof(layout_plan_t *));
    }
    ctx->order[ctx->norder++] = plan;
}

static void emit_member(sbuf_t *b, const member_t *m)
{
    sb_printf(b, "    %s %s", m->ctype, m->ident);
    if (is_two_row(m->ident) && m->ndims == 2) {
        sb_printf(b, "[2][%d]", m->dims[1]);
    } else {
        for (int i = 0; i < m->ndims; i++) sb_printf(b, "[%d]", m->dims[i]);
    }
    sb_puts(b, "; /* ");
    sb_put_comment(b, m->comment);
    sb_puts(b, " */");
}

static void emit_struct(sbuf_t *b, const layout_plan_t *plan, const char *tname)
{
    sb_puts(b, "typedef struct {\n");
    if (plan->nmembers == 0) {
        sb_puts(b, "    uint8_t _pad;\n");
    } else {
        for (size_t i = 0; i < plan->nmembers; i++) {
            emit_member(b, &plan->members[i]);
            sb_putc(b, '\n');
        }
    }
    sb_printf(b, "} %s;\n", tname);
}

static void emit_binds(sbuf_t *b, const layout_plan_t *plan, const char *off_macro)
{
    if (plan->nbinds == 0) {
        sb_puts(b, "    {0, 0, 0, 0, -1, 0, NULL, NULL},");
        return;
    }
    for (size_t i = 0; i < plan->nbinds; i++) {
        const bind_row_t *r = &plan->binds[i];
        if (i > 0) sb_putc(b, '\n');
        int count = is_two_row(r->offset_expr) ? (2 * (r->count / 256)) : r->count;
        sb_printf(b, "    {%d, %s, %d, %d, %d, ",
                  r->section, r->kind, r->elem_kind, count, r->layout_index);
        if (strstr(r->offset_expr, "offsetof(") || strstr(r->offset_expr, "sizeof(")) {
            sb_puts(b, r->offset_expr);
        } else {
            sb_printf(b, "%s(%s)", off_macro, r->offset_expr);
        }
        sb_puts(b, ", \"");
        sb_put_c_escaped(b, r->name);
        sb_puts(b, "\", ");
        if (!r->sub || !r->sub[0]) {
            sb_puts(b, "NULL");
        } else {
            sb_putc(b, '"');
            sb_put_c_escaped(b, r->sub);
            sb_putc(b, '"');
        }
        sb_puts(b, "},");
    }
}

static void emit_files(const char *digest,
                       const layout_plan_t *world,
                       const layout_plan_t *player,
                       const layout_plan_t *npc,
                       const layout_plan_t *proj,
                       const layout_plan_t *item,
                       const layout_plan_t *urand,
                       const smap_t *nested_plans,
                       const pool_caps_t *caps,
                       sbuf_t *layout_out,
                       sbuf_t *bind_out)
{
    /* Collect union of used_nested across world, player, npc, proj, item minus Terraria.Item */
    smap_t used_set;
    smap_init(&used_set, 32);
    const layout_plan_t *roots[5] = {world, player, npc, proj, item};
    for (int r = 0; r < 5; r++) {
        for (size_t i = 0; i < roots[r]->nused; i++) {
            const char *w = roots[r]->used_nested[i];
            if (strcmp(w, "Terraria.Item") == 0) continue;
            bool ins = false;
            smap_upsert(&used_set, w, false, &ins);
        }
    }
    const char **used_list = xmalloc((used_set.len ? used_set.len : 1) * sizeof(char *));
    size_t nused = 0;
    for (size_t i = 0; i < used_set.cap; i++) {
        if (used_set.slots[i].key) used_list[nused++] = used_set.slots[i].key;
    }
    qsort(used_list, nused, sizeof(char *), tg_cmp_str);

    topo_ctx_t tctx = {0};
    tctx.nested_plans = nested_plans;
    smap_init(&tctx.seen, 32);
    for (size_t i = 0; i < nused; i++) topo_walk(&tctx, used_list[i]);
    free(used_list);
    smap_free(&used_set, false);
    smap_free(&tctx.seen, true);

    /* layout_txt */
    sb_init(layout_out);
    sb_printf(layout_out,
              "/* Generated from luminite-tick.schema.json format 3.\n"
              " * schema_sha256 %s\n"
              " * Do not hand-edit.\n"
              " */\n"
              "#define TR_TICK_SIM_WORLD_BOUND %zu\n"
              "#define TR_TICK_SIM_WORLD_UNBOUND %zu\n"
              "#define TR_TICK_SIM_PLAYER_BOUND %zu\n"
              "#define TR_TICK_SIM_PLAYER_UNBOUND %zu\n"
              "#define TR_TICK_SIM_NPC_BOUND %zu\n"
              "#define TR_TICK_SIM_NPC_UNBOUND %zu\n"
              "#define TR_TICK_SIM_PROJECTILE_BOUND %zu\n"
              "#define TR_TICK_SIM_PROJECTILE_UNBOUND %zu\n"
              "#define TR_TICK_SIM_ITEM_BOUND %zu\n"
              "#define TR_TICK_SIM_ITEM_UNBOUND %zu\n"
              "#define TR_TICK_SIM_URAND_BOUND %zu\n"
              "#define TR_TICK_SIM_URAND_UNBOUND %zu\n"
              "#define TR_TICK_SIM_PLAYER_CAP %d\n"
              "#define TR_TICK_SIM_NPC_CAP %d\n"
              "#ifdef TR_SLIM_CAPS\n"
              "#define TR_TICK_SIM_PROJECTILE_CAP 256\n"
              "#else\n"
              "#define TR_TICK_SIM_PROJECTILE_CAP %d\n"
              "#endif\n"
              "#define TR_TICK_SIM_ITEM_CAP %d\n"
              "#define TR_TICK_SIM_STR_CAP 2048\n"
              "#define TR_TICK_SIM_STR_BYTES 65536\n"
              "typedef struct { int32_t x, y; } tr_tick_point_t;\n"
              "typedef struct { int16_t x, y; } tr_tick_point16_t;\n"
              "typedef struct { int32_t x, y, w, h; } tr_tick_rect_t;\n"
              "typedef struct { float x, y; } tr_tick_vec2_t;\n"
              "typedef struct { double x, y; } tr_tick_vec2d_t;\n"
              "typedef struct { uint8_t r, g, b, a; } tr_tick_color_t;\n"
              "typedef struct { uint8_t b[16]; } tr_tick_guid_t;\n"
              "typedef struct { int64_t ticks; int32_t kind; } tr_tick_datetime_t;\n"
              "typedef struct { uint8_t pool; int32_t slot; } tr_tick_slot_t;\n\n",
              digest,
              world->nbinds, world->nunbound,
              player->nbinds, player->nunbound,
              npc->nbinds, npc->nunbound,
              proj->nbinds, proj->nunbound,
              item->nbinds, item->nunbound,
              urand->nbinds, urand->nunbound,
              caps->player, caps->npc, caps->projectile, caps->item);

    for (size_t i = 0; i < tctx.norder; i++) {
        if (i > 0) sb_putc(layout_out, '\n');
        sbuf_t tn; sb_init(&tn);
        sb_printf(&tn, "tr_tick_%s_t", tctx.order[i]->ident);
        emit_struct(layout_out, tctx.order[i], tn.data);
        sb_free(&tn);
    }
    free(tctx.order);
    sb_putc(layout_out, '\n');
    emit_struct(layout_out, item, "tr_tick_item_t");
    sb_putc(layout_out, '\n');
    emit_struct(layout_out, world, "tr_tick_world_t");
    sb_putc(layout_out, '\n');
    emit_struct(layout_out, player, "tr_tick_player_t");
    sb_putc(layout_out, '\n');
    emit_struct(layout_out, npc, "tr_tick_npc_t");
    sb_putc(layout_out, '\n');
    emit_struct(layout_out, proj, "tr_tick_projectile_t");
    sb_putc(layout_out, '\n');

    /* bind_txt */
    sb_init(bind_out);
    sb_printf(bind_out,
              "/* Generated from luminite-tick.schema.json format 3.\n"
              " * schema_sha256 %s\n"
              " * Bind table used once at load/store. Do not hand-edit.\n"
              " */\n"
              "enum {\n"
              "    TSB_BOOL = 1,\n"
              "    TSB_I8 = 2,\n"
              "    TSB_U8 = 3,\n"
              "    TSB_I16 = 4,\n"
              "    TSB_U16 = 5,\n"
              "    TSB_I32 = 6,\n"
              "    TSB_U32 = 7,\n"
              "    TSB_I64 = 8,\n"
              "    TSB_U64 = 9,\n"
              "    TSB_F32 = 10,\n"
              "    TSB_F64 = 11,\n"
              "    TSB_STRING = 12,\n"
              "    TSB_ENUM = 13,\n"
              "    TSB_POINT = 20,\n"
              "    TSB_POINT16 = 21,\n"
              "    TSB_RECT = 22,\n"
              "    TSB_VEC2 = 23,\n"
              "    TSB_VEC2D = 24,\n"
              "    TSB_COLOR = 25,\n"
              "    TSB_GUID = 28,\n"
              "    TSB_DATETIME = 29,\n"
              "    TSB_SLOT = 30,\n"
              "    TSB_ARRAY = 40,\n"
              "    TSB_SEQ_COUNT = 41,\n"
              "    TSB_OBJECT_ARRAY = 42,\n"
              "    TSB_ITEM_LAYOUT = 43\n"
              "};\n\n"
              "enum {\n"
              "    TSB_SEC_WORLD = 0,\n"
              "    TSB_SEC_PLAYER = 8,\n"
              "    TSB_SEC_NPC = 9,\n"
              "    TSB_SEC_PROJ = 10,\n"
              "    TSB_SEC_ITEM = 11,\n"
              "    TSB_SEC_URAND = 12\n"
              "};\n\n"
              "typedef struct {\n"
              "    uint8_t section;\n"
              "    uint8_t kind;\n"
              "    uint8_t elem_kind;\n"
              "    uint32_t count;\n"
              "    int32_t layout_index;\n"
              "    size_t offset;\n"
              "    const char *name;\n"
              "    const char *sub;\n"
              "} tr_tick_sim_bind_row_t;\n\n"
              "typedef struct {\n"
              "    const char *layout;\n"
              "    const char *name;\n"
              "    const char *reason;\n"
              "} tr_tick_sim_unbound_row_t;\n\n"
              "#define TSB_OFF_WORLD(m) ((size_t)offsetof(tr_tick_world_t, m))\n"
              "#define TSB_OFF_PLAYER(m) ((size_t)offsetof(tr_tick_player_t, m))\n"
              "#define TSB_OFF_NPC(m) ((size_t)offsetof(tr_tick_npc_t, m))\n"
              "#define TSB_OFF_PROJ(m) ((size_t)offsetof(tr_tick_projectile_t, m))\n"
              "#define TSB_OFF_ITEM(m) ((size_t)offsetof(tr_tick_item_t, m))\n\n",
              digest);

    sb_puts(bind_out, "static const tr_tick_sim_bind_row_t k_tick_sim_world_bind[] = {\n");
    emit_binds(bind_out, world, "TSB_OFF_WORLD");
    sb_puts(bind_out, "\n};\nenum { k_tick_sim_world_bind_count = (int)(sizeof(k_tick_sim_world_bind) / sizeof(k_tick_sim_world_bind[0])) };\n\n");

    sb_puts(bind_out, "static const tr_tick_sim_bind_row_t k_tick_sim_player_bind[] = {\n");
    emit_binds(bind_out, player, "TSB_OFF_PLAYER");
    sb_puts(bind_out, "\n};\nenum { k_tick_sim_player_bind_count = (int)(sizeof(k_tick_sim_player_bind) / sizeof(k_tick_sim_player_bind[0])) };\n\n");

    sb_puts(bind_out, "static const tr_tick_sim_bind_row_t k_tick_sim_npc_bind[] = {\n");
    emit_binds(bind_out, npc, "TSB_OFF_NPC");
    sb_puts(bind_out, "\n};\nenum { k_tick_sim_npc_bind_count = (int)(sizeof(k_tick_sim_npc_bind) / sizeof(k_tick_sim_npc_bind[0])) };\n\n");

    sb_puts(bind_out, "static const tr_tick_sim_bind_row_t k_tick_sim_proj_bind[] = {\n");
    emit_binds(bind_out, proj, "TSB_OFF_PROJ");
    sb_puts(bind_out, "\n};\nenum { k_tick_sim_proj_bind_count = (int)(sizeof(k_tick_sim_proj_bind) / sizeof(k_tick_sim_proj_bind[0])) };\n\n");

    sb_puts(bind_out, "static const tr_tick_sim_bind_row_t k_tick_sim_item_bind[] = {\n");
    emit_binds(bind_out, item, "TSB_OFF_ITEM");
    sb_puts(bind_out, "\n};\nenum { k_tick_sim_item_bind_count = (int)(sizeof(k_tick_sim_item_bind) / sizeof(k_tick_sim_item_bind[0])) };\n\n");

    sb_puts(bind_out, "static const tr_tick_sim_unbound_row_t k_tick_sim_unbound[] = {\n");
    const layout_plan_t *uplans[6] = {world, player, npc, proj, item, urand};
    size_t total_u = 0;
    for (int p = 0; p < 6; p++) total_u += uplans[p]->nunbound;
    if (total_u == 0) {
        sb_puts(bind_out, "    {\"\", \"\", \"\"},");
    } else {
        bool first = true;
        for (int p = 0; p < 6; p++) {
            for (size_t i = 0; i < uplans[p]->nunbound; i++) {
                const unbound_row_t *u = &uplans[p]->unbound[i];
                if (!first) sb_putc(bind_out, '\n');
                first = false;
                sb_puts(bind_out, "    {\"");
                sb_put_c_escaped(bind_out, u->layout);
                sb_puts(bind_out, "\", \"");
                sb_put_c_escaped(bind_out, u->name);
                sb_puts(bind_out, "\", \"");
                sb_put_c_escaped(bind_out, u->reason);
                sb_puts(bind_out, "\"},");
            }
        }
    }
    sb_printf(bind_out,
              "\n};\n"
              "enum { k_tick_sim_unbound_count = %zu };\n\n"
              "#undef TSB_OFF_WORLD\n"
              "#undef TSB_OFF_PLAYER\n"
              "#undef TSB_OFF_NPC\n"
              "#undef TSB_OFF_PROJ\n"
              "#undef TSB_OFF_ITEM\n",
              total_u);
}

/* ---------------- Top-level generate & selftest ---------------- */

static void build_layout_map(const jval_t *schema, smap_t *layouts)
{
    const jval_t *arr = j_obj_get(schema, "object_layouts");
    smap_init(layouts, arr->u.arr.n * 2 + 16);
    for (size_t i = 0; i < arr->u.arr.n; i++) {
        const jval_t *l = arr->u.arr.items[i];
        const char *wire = j_get_str(l, "wire_type");
        bool ins = false;
        smap_slot_t *sl = smap_upsert(layouts, wire, false, &ins);
        sl->val = (void *)l;
    }
}

static void free_nested_plans(smap_t *m)
{
    if (m->slots) {
        for (size_t i = 0; i < m->cap; i++) {
            if (m->slots[i].key) {
                free(m->slots[i].key);
                plan_free((layout_plan_t *)m->slots[i].val);
            }
        }
    }
    free(m->slots);
    m->slots = NULL;
    m->cap = 0;
    m->len = 0;
}

static void free_map_of_arrmaps(smap_t *m)
{
    if (m->slots) {
        for (size_t i = 0; i < m->cap; i++) {
            if (m->slots[i].key) {
                free(m->slots[i].key);
                if (m->slots[i].val) {
                    arrmap_free((smap_t *)m->slots[i].val);
                    free(m->slots[i].val);
                }
            }
        }
    }
    free(m->slots);
    m->slots = NULL;
    m->cap = 0;
    m->len = 0;
}

static const smap_t *get_sub_arrmap(const smap_t *m, const char *key)
{
    smap_slot_t *sl = smap_find(m, key);
    return sl ? (const smap_t *)sl->val : NULL;
}

static void cmd_generate(const char *schema_json_path, const char *outdir, const char *packed_dir)
{
    jarena_t arena = {0};
    size_t jlen = 0;
    char *jbuf = tg_read_file(schema_json_path, &jlen);
    jval_t *schema = j_parse(&arena, jbuf);
    free(jbuf);

    char *schema_bin = path_with_sibling(schema_json_path, "luminite-tick.schema.bin");
    char *digest_file = path_with_sibling(schema_json_path, "luminite-tick.schema.sha256");
    if (!is_regular_file(schema_bin)) die_fmt("schema.bin missing: %s", schema_bin);

    size_t blen = 0;
    char *bbuf = tg_read_file(schema_bin, &blen);
    char digest[65];
    tg_sha256_hex(bbuf, blen, digest);
    free(bbuf);

    if (is_regular_file(digest_file)) {
        size_t dlen = 0;
        char *dbuf = tg_read_file(digest_file, &dlen);
        char *p = dbuf;
        while (*p && isspace((unsigned char)*p)) p++;
        size_t l = strlen(p);
        while (l > 0 && isspace((unsigned char)p[l - 1])) p[--l] = 0;
        if (strcmp(p, digest) != 0) die_fmt("schema.sha256 file %s want %s", p, digest);
        free(dbuf);
    }

    validate_schema(schema, digest);
    verify_schema_bin(schema_bin, digest, schema);
    free(schema_bin);
    free(digest_file);

    if (!is_directory(packed_dir)) die_fmt("packed dir missing %s", packed_dir);

    smap_t layouts;
    build_layout_map(schema, &layouts);
    static const char *const req[] = {
        "Terraria.Player", "Terraria.NPC", "Terraria.Projectile",
        "Terraria.Item", "Terraria.Utilities.UnifiedRandom",
    };
    for (size_t i = 0; i < sizeof(req) / sizeof(req[0]); i++) {
        if (!smap_find(&layouts, req[i])) die_fmt("missing object layout %s", req[i]);
    }

    smap_t world_arr, world_objs, layout_arr;
    pool_caps_t caps;
    harvest_world_section(packed_dir, &world_arr, &world_objs);
    harvest_collections_and_random(packed_dir, &caps, &layout_arr);

    smap_t nested_plans;
    smap_init(&nested_plans, 32);

    layout_plan_t *world = plan_world(schema, &layouts, &world_arr, &nested_plans, &world_objs);
    layout_plan_t *player = plan_layout("Terraria.Player",
                                        (const jval_t *)smap_find(&layouts, "Terraria.Player")->val,
                                        &layouts, get_sub_arrmap(&layout_arr, "Terraria.Player"),
                                        PLAYER_SECTION, false, &nested_plans, 0);
    layout_plan_t *npc = plan_layout("Terraria.NPC",
                                     (const jval_t *)smap_find(&layouts, "Terraria.NPC")->val,
                                     &layouts, get_sub_arrmap(&layout_arr, "Terraria.NPC"),
                                     NPC_SECTION, false, &nested_plans, 0);
    layout_plan_t *proj = plan_layout("Terraria.Projectile",
                                      (const jval_t *)smap_find(&layouts, "Terraria.Projectile")->val,
                                      &layouts, get_sub_arrmap(&layout_arr, "Terraria.Projectile"),
                                      PROJ_SECTION, false, &nested_plans, 0);
    layout_plan_t *item = plan_layout("Terraria.Item",
                                      (const jval_t *)smap_find(&layouts, "Terraria.Item")->val,
                                      &layouts, get_sub_arrmap(&layout_arr, "Terraria.Item"),
                                      ITEM_SECTION, false, &nested_plans, 0);

    smap_t urand_fallback;
    const smap_t *urand_hv = get_sub_arrmap(&layout_arr, "Terraria.Utilities.UnifiedRandom");
    bool used_urand_fallback = false;
    if (!urand_hv || urand_hv->len == 0) {
        smap_init(&urand_fallback, 8);
        arr_harvest_t sa = {56, 1, {56}};
        arrmap_put(&urand_fallback, "SeedArray", &sa);
        urand_hv = &urand_fallback;
        used_urand_fallback = true;
    }
    layout_plan_t *urand = plan_layout("Terraria.Utilities.UnifiedRandom",
                                       (const jval_t *)smap_find(&layouts, "Terraria.Utilities.UnifiedRandom")->val,
                                       &layouts, urand_hv,
                                       URAND_SECTION, false, &nested_plans, 0);
    if (used_urand_fallback) arrmap_free(&urand_fallback);

    mkdir_p(outdir);
    sbuf_t layout_txt, bind_txt;
    emit_files(digest, world, player, npc, proj, item, urand, &nested_plans, &caps,
               &layout_txt, &bind_txt);

    char *lpath = path_join(outdir, "tick_sim_layout.inc");
    char *bpath = path_join(outdir, "tick_sim_bind.inc");
    write_atomic(lpath, layout_txt.data, layout_txt.len);
    write_atomic(bpath, bind_txt.data, bind_txt.len);
    free(lpath);
    free(bpath);
    sb_free(&layout_txt);
    sb_free(&bind_txt);

    printf("wrote tick_sim_*.inc schema_sha256 %s world=%zu/%zu player=%zu/%zu npc=%zu/%zu "
           "projectile=%zu/%zu item=%zu/%zu urand=%zu/%zu caps p=%d n=%d pr=%d i=%d\n",
           digest,
           world->nbinds, world->nunbound,
           player->nbinds, player->nunbound,
           npc->nbinds, npc->nunbound,
           proj->nbinds, proj->nunbound,
           item->nbinds, item->nunbound,
           urand->nbinds, urand->nunbound,
           caps.player, caps.npc, caps.projectile, caps.item);

    static const char *const want[] = {
        "Main.bloodMoon",
        "Main.time",
        "Main.dayRate",
        "NPC.MoonLordCountdown",
        "Terraria.GameContent.Events.LanternNight.GenuineLanterns",
        "Terraria.GameContent.Events.BirthdayParty.CelebratingNPCs",
        "WorldGen.mysticLogsEvent",
        "Main.PylonSystem",
        "WorldGen.spawnEye",
        "WorldGen.spawnHardBoss",
    };
    for (size_t i = 0; i < sizeof(want) / sizeof(want[0]); i++) {
        const char *found = "?";
        size_t wlen = strlen(want[i]);
        for (size_t m = 0; m < world->nmembers; m++) {
            const char *cm = world->members[m].comment;
            if (strncmp(cm, want[i], wlen) == 0 && (cm[wlen] == 0 || cm[wlen] == ' ')) {
                found = world->members[m].ident;
                break;
            }
        }
        printf("map %s -> %s\n", want[i], found);
    }

    plan_free(world);
    plan_free(player);
    plan_free(npc);
    plan_free(proj);
    plan_free(item);
    plan_free(urand);
    free_nested_plans(&nested_plans);
    arrmap_free(&world_arr);
    free_map_of_arrmaps(&world_objs);
    free_map_of_arrmaps(&layout_arr);
    smap_free(&layouts, false);
    jarena_free(&arena);
}

static bool plan_has_bind_name(const layout_plan_t *p, const char *name)
{
    for (size_t i = 0; i < p->nbinds; i++) {
        if (strcmp(p->binds[i].name, name) == 0) return true;
    }
    return false;
}

static void cmd_selftest(const char *schema_json_path, const char *packed_dir)
{
    jarena_t arena = {0};
    size_t jlen = 0;
    char *jbuf = tg_read_file(schema_json_path, &jlen);
    jval_t *schema = j_parse(&arena, jbuf);
    free(jbuf);

    char *schema_bin = path_with_sibling(schema_json_path, "luminite-tick.schema.bin");
    size_t blen = 0;
    char *bbuf = tg_read_file(schema_bin, &blen);
    char digest[65];
    tg_sha256_hex(bbuf, blen, digest);
    free(bbuf);
    free(schema_bin);

    validate_schema(schema, digest);
    smap_t layouts;
    build_layout_map(schema, &layouts);
    if (!smap_find(&layouts, "Terraria.Player")) die_fmt("selftest missing Player");

    smap_t world_arr, world_objs, layout_arr;
    pool_caps_t caps;
    harvest_world_section(packed_dir, &world_arr, &world_objs);
    harvest_collections_and_random(packed_dir, &caps, &layout_arr);

    if (caps.player < 255 || caps.npc < 200) die_fmt("selftest pool caps too small");
    if (arrmap_get(&world_arr, "Main.bloodMoon") != NULL)
        die_fmt("selftest bloodMoon is not an array");

    smap_t nested;
    smap_init(&nested, 32);
    layout_plan_t *world = plan_world(schema, &layouts, &world_arr, &nested, &world_objs);
    if (!plan_has_bind_name(world, "Main.bloodMoon"))
        die_fmt("selftest Main.bloodMoon not bound");
    if (!plan_has_bind_name(world, "Main.time"))
        die_fmt("selftest Main.time not bound");

    layout_plan_t *player = plan_layout("Terraria.Player",
                                        (const jval_t *)smap_find(&layouts, "Terraria.Player")->val,
                                        &layouts, get_sub_arrmap(&layout_arr, "Terraria.Player"),
                                        PLAYER_SECTION, false, &nested, 0);
    if (!plan_has_bind_name(player, "active") || !plan_has_bind_name(player, "consumedLifeCrystals"))
        die_fmt("selftest player fields not bound");

    puts("PASS gen_tick_sim_inc selftest");

    plan_free(world);
    plan_free(player);
    free_nested_plans(&nested);
    arrmap_free(&world_arr);
    free_map_of_arrmaps(&world_objs);
    free_map_of_arrmaps(&layout_arr);
    smap_free(&layouts, false);
    jarena_free(&arena);
}

int main(int argc, char **argv)
{
    if (argc >= 2 && strcmp(argv[1], "selftest") == 0) {
        if (argc != 4) die_fmt("usage: gen_tick_sim selftest SCHEMA.json PACKED_DIR");
        cmd_selftest(argv[2], argv[3]);
        return 0;
    }
    if (argc != 4) die_fmt("usage: gen_tick_sim SCHEMA.json OUTDIR PACKED_DIR");
    cmd_generate(argv[1], argv[2], argv[3]);
    return 0;
}
