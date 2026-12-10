/* gen_tick_schema.c: Standalone C11 port of csrc/sim/tick/gen_tick_schema_inc.py.
 * Emits tick_schema_header.inc, tick_schema_fields.inc, and tick_schema_layouts.inc
 * from format-3 luminite-tick.schema.json (byte-identical to the Python generator).
 *
 * Usage:
 *   gen_tick_schema SCHEMA.json OUTDIR [PACKED_DIR]
 *   gen_tick_schema selftest SCHEMA.json PACKED_DIR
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

#define SCHEMA_MAGIC   0x53544D4Cu
#define SCHEMA_FORMAT  3u
#define SCHEMA_VERSION 1u
#define PACKED_MAGIC   0x31474D4Cu
#define PACKED_VERSION 1u

static const char *const k_section_order[8] = {
    "identity",
    "tiles",
    "world_globals",
    "generation_globals",
    "structures",
    "collections",
    "work",
    "random"
};

static const char *const k_bin_sections[6] = {
    "world_globals",
    "generation_globals",
    "structures",
    "collections",
    "work",
    "random"
};

static const char *const k_extras_structures[] = {
    "GenVars.structures",
    NULL
};

static const char *const k_extras_collections[] = {
    "Main.chest",
    "Main.sign",
    "Main.npc",
    "Main.item",
    "Main.projectile",
    "Main.player",
    "Main.dust",
    "Main.gore",
    NULL
};

static const char *const k_extras_work[] = {
    "Main.liquid",
    "Main.liquidBuffer",
    NULL
};

static const char *const k_extras_random[] = {
    "Main._rand",
    "WorldGen._genRand",
    "WorldGen._lastSeed",
    NULL
};

static const char *const *packed_extras_for(const char *section)
{
    if (strcmp(section, "structures") == 0) return k_extras_structures;
    if (strcmp(section, "collections") == 0) return k_extras_collections;
    if (strcmp(section, "work") == 0) return k_extras_work;
    if (strcmp(section, "random") == 0) return k_extras_random;
    return NULL;
}

typedef struct {
    const char *name;
    int code;
} kind_req_t;

static const kind_req_t k_kind_map_required[] = {
    { "null", 0 },
    { "bool", 1 },
    { "i8", 2 },
    { "u8", 3 },
    { "i16", 4 },
    { "u16", 5 },
    { "i32", 6 },
    { "u32", 7 },
    { "i64", 8 },
    { "u64", 9 },
    { "f32", 10 },
    { "f64", 11 },
    { "string", 12 },
    { "enum", 13 },
    { "array", 14 },
    { "list", 15 },
    { "queue", 16 },
    { "hashset", 17 },
    { "dict", 18 },
    { "object", 19 },
    { "point", 20 },
    { "point16", 21 },
    { "rect", 22 },
    { "vec2", 23 },
    { "vec2d", 24 },
    { "color", 25 },
    { "nullable", 26 },
    { "tuple2", 27 },
    { "guid", 28 },
    { "datetime", 29 },
    { "slot_handle", 30 },
    { "unsupported", 255 }
};

enum { k_kind_map_required_n = (int)(sizeof(k_kind_map_required) / sizeof(k_kind_map_required[0])) };

static void fail_fmt(const char *fmt, ...)
{
    va_list ap;
    fputs("FAIL gen_tick_schema_inc: ", stderr);
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fputc('\n', stderr);
    exit(1);
}

static void set_err(char *err, size_t cap, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(err, cap, fmt, ap);
    va_end(ap);
}

static int is_reg_file(const char *path)
{
    struct stat st;
    if (stat(path, &st) != 0) return 0;
    return S_ISREG(st.st_mode);
}

static void mkdir_p(const char *path)
{
    size_t len = strlen(path);
    if (len == 0) return;
    char *tmp = malloc(len + 1);
    if (!tmp) fail_fmt("out of memory");
    memcpy(tmp, path, len + 1);
    for (size_t i = 1; i < len; i++) {
        if (tmp[i] == '/') {
            tmp[i] = 0;
            if (mkdir(tmp, 0755) != 0 && errno != EEXIST) {
                int e = errno;
                free(tmp);
                fail_fmt("mkdir %s: %s", path, strerror(e));
            }
            tmp[i] = '/';
        }
    }
    if (mkdir(tmp, 0755) != 0 && errno != EEXIST) {
        int e = errno;
        free(tmp);
        fail_fmt("mkdir %s: %s", path, strerror(e));
    }
    free(tmp);
}

static char *sibling_path(const char *base_path, const char *name)
{
    const char *slash = strrchr(base_path, '/');
    size_t dir_len = slash ? (size_t)(slash - base_path + 1) : 0;
    size_t name_len = strlen(name);
    char *out = malloc(dir_len + name_len + 1);
    if (!out) fail_fmt("out of memory");
    if (dir_len > 0) memcpy(out, base_path, dir_len);
    memcpy(out + dir_len, name, name_len + 1);
    return out;
}

static char *join_path(const char *dir, const char *name)
{
    size_t dlen = strlen(dir);
    size_t nlen = strlen(name);
    int need_slash = (dlen > 0 && dir[dlen - 1] != '/');
    char *out = malloc(dlen + (size_t)need_slash + nlen + 1);
    if (!out) fail_fmt("out of memory");
    memcpy(out, dir, dlen);
    if (need_slash) out[dlen++] = '/';
    memcpy(out + dlen, name, nlen + 1);
    return out;
}

static char *read_file_bytes(const char *path, size_t *out_len)
{
    FILE *f = fopen(path, "rb");
    if (!f) fail_fmt("cannot open %s: %s", path, strerror(errno));
    if (fseek(f, 0, SEEK_END) != 0) fail_fmt("seek %s", path);
    long n = ftell(f);
    if (n < 0) fail_fmt("tell %s", path);
    rewind(f);
    char *buf = malloc((size_t)n + 1);
    if (!buf) fail_fmt("out of memory");
    if (n > 0 && fread(buf, 1, (size_t)n, f) != (size_t)n) fail_fmt("short read %s", path);
    buf[n] = 0;
    fclose(f);
    if (out_len) *out_len = (size_t)n;
    return buf;
}

/* ---- Dynamic string buffer for code generation ---- */

typedef struct {
    char *data;
    size_t len;
    size_t cap;
} sbuf_t;

static void sb_init(sbuf_t *sb, size_t cap)
{
    sb->data = malloc(cap ? cap : 4096);
    if (!sb->data) fail_fmt("out of memory");
    sb->len = 0;
    sb->cap = cap ? cap : 4096;
    sb->data[0] = 0;
}

static void sb_reserve(sbuf_t *sb, size_t extra)
{
    if (sb->len + extra + 1 <= sb->cap) return;
    size_t ncap = sb->cap * 2;
    while (ncap < sb->len + extra + 1) ncap *= 2;
    char *nd = realloc(sb->data, ncap);
    if (!nd) fail_fmt("out of memory");
    sb->data = nd;
    sb->cap = ncap;
}

static void sb_puts(sbuf_t *sb, const char *s)
{
    size_t n = strlen(s);
    sb_reserve(sb, n);
    memcpy(sb->data + sb->len, s, n);
    sb->len += n;
    sb->data[sb->len] = 0;
}

static void sb_putc(sbuf_t *sb, char c)
{
    sb_reserve(sb, 1);
    sb->data[sb->len++] = c;
    sb->data[sb->len] = 0;
}

static void sb_printf(sbuf_t *sb, const char *fmt, ...)
{
    va_list ap, ap2;
    va_start(ap, fmt);
    va_copy(ap2, ap);
    int n = vsnprintf(NULL, 0, fmt, ap);
    va_end(ap);
    if (n < 0) fail_fmt("vsnprintf error");
    sb_reserve(sb, (size_t)n);
    vsnprintf(sb->data + sb->len, (size_t)n + 1, fmt, ap2);
    va_end(ap2);
    sb->len += (size_t)n;
}

static void sb_put_c_escaped(sbuf_t *sb, const char *s)
{
    for (const char *p = s; *p; p++) {
        if (*p == '\\') {
            sb_puts(sb, "\\\\");
        } else if (*p == '"') {
            sb_puts(sb, "\\\"");
        } else {
            sb_putc(sb, *p);
        }
    }
}

/* ---- Binary readers ---- */

static uint32_t rd_u32(const unsigned char *data, size_t len, size_t *o)
{
    if (*o + 4 > len) fail_fmt("truncated u32 in schema.bin");
    const unsigned char *p = data + *o;
    *o += 4;
    return (uint32_t)p[0]
        | ((uint32_t)p[1] << 8)
        | ((uint32_t)p[2] << 16)
        | ((uint32_t)p[3] << 24);
}

static int32_t rd_i32(const unsigned char *data, size_t len, size_t *o)
{
    if (*o + 4 > len) fail_fmt("truncated i32 in schema.bin");
    uint32_t u = rd_u32(data, len, o);
    int32_t v;
    memcpy(&v, &u, sizeof(v));
    return v;
}

static uint8_t rd_u8(const unsigned char *data, size_t len, size_t *o)
{
    if (*o >= len) fail_fmt("truncated u8 in schema.bin");
    return data[(*o)++];
}

static char *rd_str_alloc(const unsigned char *data, size_t len, size_t *o)
{
    int32_t n = rd_i32(data, len, o);
    if (n < 0 || (size_t)n > len - *o) fail_fmt("truncated string in schema.bin");
    char *s = malloc((size_t)n + 1);
    if (!s) fail_fmt("out of memory");
    if (n > 0) memcpy(s, data + *o, (size_t)n);
    s[n] = 0;
    *o += (size_t)n;
    return s;
}

static void rd_str_skip(const unsigned char *data, size_t len, size_t *o)
{
    int32_t n = rd_i32(data, len, o);
    if (n < 0 || (size_t)n > len - *o) fail_fmt("truncated string in schema.bin");
    *o += (size_t)n;
}

/* ---- JSON helpers ---- */

static int j_get_i64(const jval_t *o, const char *key, int64_t def)
{
    const jval_t *v = j_obj_get(o, key);
    if (!v || v->type != J_INT) return (int)def;
    return (int)v->u.i;
}

static int64_t j_req_i64(const jval_t *o, const char *key)
{
    const jval_t *v = j_obj_get(o, key);
    if (!v || v->type != J_INT) fail_fmt("missing integer field %s", key);
    return v->u.i;
}

static int is_valid_section(const char *s)
{
    for (int i = 0; i < 8; i++) {
        if (strcmp(s, k_section_order[i]) == 0) return 1;
    }
    return 0;
}

static int is_required_kind_name(const char *s)
{
    for (int i = 0; i < k_kind_map_required_n; i++) {
        if (strcmp(s, k_kind_map_required[i].name) == 0) return 1;
    }
    return 0;
}

/* ---- Validation ---- */

static int validate_schema(const jval_t *schema, const char *digest, char *err, size_t err_cap)
{
    if (!schema || schema->type != J_OBJ) {
        set_err(err, err_cap, "schema root must be an object");
        return -1;
    }
    if (j_get_i64(schema, "schema_version", -1) != 1) {
        set_err(err, err_cap, "schema_version must be 1");
        return -1;
    }
    if (j_get_i64(schema, "format_version", -1) != (int)SCHEMA_FORMAT) {
        set_err(err, err_cap, "format_version must be 3");
        return -1;
    }
    const jval_t *magic = j_obj_get(schema, "magic");
    if (!magic || magic->type != J_STR || strcmp(magic->u.str.s, "LMTS") != 0) {
        set_err(err, err_cap, "magic must be LMTS");
        return -1;
    }
    if (j_get_i64(schema, "unknown_count", -1) != 0) {
        set_err(err, err_cap, "unknown_count must be 0");
        return -1;
    }

    const jval_t *fields = j_obj_get(schema, "fields");
    const jval_t *layouts = j_obj_get(schema, "object_layouts");
    const jval_t *kind_map = j_obj_get(schema, "kind_map");
    const jval_t *sections = j_obj_get(schema, "sections");
    const jval_t *tile = j_obj_get(schema, "tile");

    if (!fields || fields->type != J_ARR || !layouts || layouts->type != J_ARR) {
        set_err(err, err_cap, "fields/object_layouts must be arrays");
        return -1;
    }
    if (!kind_map || kind_map->type != J_OBJ) {
        set_err(err, err_cap, "kind_map missing");
        return -1;
    }
    if (!sections || sections->type != J_ARR || sections->u.arr.n != 8) {
        set_err(err, err_cap, "sections order mismatch");
        return -1;
    }
    for (int i = 0; i < 8; i++) {
        const jval_t *sec = sections->u.arr.items[i];
        if (!sec || sec->type != J_STR || strcmp(sec->u.str.s, k_section_order[i]) != 0) {
            set_err(err, err_cap, "sections order mismatch");
            return -1;
        }
    }
    if (!tile || tile->type != J_OBJ) {
        set_err(err, err_cap, "tile block missing");
        return -1;
    }
    if (j_get_i64(tile, "bytes", -1) != 15 || j_get_i64(tile, "chunk_size", -1) != 64) {
        set_err(err, err_cap, "tile bytes/chunk_size mismatch");
        return -1;
    }

    for (int i = 0; i < k_kind_map_required_n; i++) {
        if (j_get_i64(kind_map, k_kind_map_required[i].name, -1) != k_kind_map_required[i].code) {
            set_err(err, err_cap, "kind_map.%s want %d",
                    k_kind_map_required[i].name, k_kind_map_required[i].code);
            return -1;
        }
    }
    for (size_t i = 0; i < kind_map->u.obj.n; i++) {
        if (!is_required_kind_name(kind_map->u.obj.kvs[i].key)) {
            set_err(err, err_cap, "unknown kind_map key %s", kind_map->u.obj.kvs[i].key);
            return -1;
        }
    }

    const jval_t *fc_v = j_obj_get(schema, "field_count");
    if (!fc_v || fc_v->type != J_INT || (int64_t)fields->u.arr.n != fc_v->u.i) {
        set_err(err, err_cap, "field_count does not match fields array");
        return -1;
    }
    const jval_t *lc_v = j_obj_get(schema, "object_layout_count");
    if (!lc_v || lc_v->type != J_INT || (int64_t)layouts->u.arr.n != lc_v->u.i) {
        set_err(err, err_cap, "object_layout_count does not match object_layouts array");
        return -1;
    }

    int64_t include_cnt = 0;
    int64_t skip_cnt = 0;
    int64_t unknown_cnt = 0;

    size_t nf = fields->u.arr.n;
    const char **paths = nf > 0 ? malloc(nf * sizeof(const char *)) : NULL;
    if (nf > 0 && !paths) fail_fmt("out of memory");

    for (size_t i = 0; i < nf; i++) {
        const jval_t *field = fields->u.arr.items[i];
        if (!field || field->type != J_OBJ) {
            free(paths);
            set_err(err, err_cap, "fields[%zu] is not an object", i);
            return -1;
        }
        const jval_t *path_v = j_obj_get(field, "path");
        if (!path_v || path_v->type != J_STR || path_v->u.str.len == 0) {
            free(paths);
            set_err(err, err_cap, "fields[%zu] missing path", i);
            return -1;
        }
        const char *path = path_v->u.str.s;
        paths[i] = path;

        int kind = j_get_i64(field, "kind", -1);
        const jval_t *act_v = j_obj_get(field, "action");
        const char *action = (act_v && act_v->type == J_STR) ? act_v->u.str.s : "";
        const jval_t *rsn_v = j_obj_get(field, "reason_code");
        const char *reason = (rsn_v && rsn_v->type == J_STR) ? rsn_v->u.str.s : "";

        if (strcmp(action, "include") == 0) {
            include_cnt++;
            if (reason[0] != 0) {
                free(paths);
                set_err(err, err_cap, "include field has reason_code %s", path);
                return -1;
            }
            if (kind == 255) {
                free(paths);
                set_err(err, err_cap, "unsupported kind on included field %s", path);
                return -1;
            }
            if (kind < 0 || kind > 30) {
                free(paths);
                set_err(err, err_cap, "out-of-range kind on included field %s", path);
                return -1;
            }
        } else if (strcmp(action, "skip") == 0) {
            skip_cnt++;
            if (strcmp(reason, "unknown_unencodable") == 0) unknown_cnt++;
            if (kind != 255 && (kind < 0 || kind > 30)) {
                free(paths);
                set_err(err, err_cap, "out-of-range kind on skipped field %s", path);
                return -1;
            }
        } else {
            free(paths);
            set_err(err, err_cap, "fields[%zu] bad action", i);
            return -1;
        }

        const jval_t *sec_v = j_obj_get(field, "section");
        const char *sec = (sec_v && sec_v->type == J_STR) ? sec_v->u.str.s : "";
        if (!is_valid_section(sec) && strcmp(sec, "instance") != 0) {
            free(paths);
            set_err(err, err_cap, "fields[%zu] bad section %s", i, sec);
            return -1;
        }
    }

    if (nf > 1) {
        qsort(paths, nf, sizeof(const char *), tg_cmp_str);
        for (size_t i = 1; i < nf; i++) {
            if (strcmp(paths[i - 1], paths[i]) == 0) {
                const char *dup = paths[i];
                free(paths);
                set_err(err, err_cap, "duplicate schema path %s", dup);
                return -1;
            }
        }
    }
    free(paths);

    const jval_t *ic_v = j_obj_get(schema, "include_count");
    const jval_t *sc_v = j_obj_get(schema, "skip_count");
    const jval_t *uc_v = j_obj_get(schema, "unknown_count");
    if (!ic_v || ic_v->type != J_INT || include_cnt != ic_v->u.i ||
        !sc_v || sc_v->type != J_INT || skip_cnt != sc_v->u.i) {
        set_err(err, err_cap, "include/skip counts do not match classified fields");
        return -1;
    }
    if (!uc_v || uc_v->type != J_INT || unknown_cnt != uc_v->u.i) {
        set_err(err, err_cap, "unknown_count does not match unknown_unencodable skips");
        return -1;
    }

    size_t nl = layouts->u.arr.n;
    const char **wires = nl > 0 ? malloc(nl * sizeof(const char *)) : NULL;
    if (nl > 0 && !wires) fail_fmt("out of memory");

    for (size_t i = 0; i < nl; i++) {
        const jval_t *layout = layouts->u.arr.items[i];
        if (!layout || layout->type != J_OBJ) {
            free(wires);
            set_err(err, err_cap, "object_layouts[%zu] is not an object", i);
            return -1;
        }
        const jval_t *wire_v = j_obj_get(layout, "wire_type");
        if (!wire_v || wire_v->type != J_STR || wire_v->u.str.len == 0) {
            free(wires);
            set_err(err, err_cap, "object_layouts[%zu] missing wire_type", i);
            return -1;
        }
        const char *wire = wire_v->u.str.s;
        wires[i] = wire;

        const jval_t *lfields = j_obj_get(layout, "fields");
        if (!lfields || lfields->type != J_ARR) {
            free(wires);
            set_err(err, err_cap, "layout %s fields missing", wire);
            return -1;
        }
        if (j_get_i64(layout, "field_count", -1) != (int)lfields->u.arr.n) {
            free(wires);
            set_err(err, err_cap, "layout %s field_count mismatch", wire);
            return -1;
        }

        size_t nlf = lfields->u.arr.n;
        const char **lnames = nlf > 0 ? malloc(nlf * sizeof(const char *)) : NULL;
        if (nlf > 0 && !lnames) fail_fmt("out of memory");

        for (size_t j = 0; j < nlf; j++) {
            const jval_t *f = lfields->u.arr.items[j];
            if (!f || f->type != J_OBJ) {
                free(lnames);
                free(wires);
                set_err(err, err_cap, "layout %s missing field name", wire);
                return -1;
            }
            const jval_t *nv = j_obj_get(f, "name");
            if (!nv || nv->type != J_STR || nv->u.str.len == 0) {
                free(lnames);
                free(wires);
                set_err(err, err_cap, "layout %s missing field name", wire);
                return -1;
            }
            const char *fname = nv->u.str.s;
            lnames[j] = fname;

            int kind = j_get_i64(f, "kind", -1);
            if (kind == 255) {
                free(lnames);
                free(wires);
                set_err(err, err_cap, "unsupported kind on layout field %s.%s", wire, fname);
                return -1;
            }
            if (kind < 0 || kind > 30) {
                free(lnames);
                free(wires);
                set_err(err, err_cap, "out-of-range kind on layout field %s.%s", wire, fname);
                return -1;
            }
        }

        if (nlf > 1) {
            qsort(lnames, nlf, sizeof(const char *), tg_cmp_str);
            for (size_t j = 1; j < nlf; j++) {
                if (strcmp(lnames[j - 1], lnames[j]) == 0) {
                    const char *dup = lnames[j];
                    free(lnames);
                    free(wires);
                    set_err(err, err_cap, "duplicate layout field %s.%s", wire, dup);
                    return -1;
                }
            }
        }
        free(lnames);
    }

    if (nl > 1) {
        qsort(wires, nl, sizeof(const char *), tg_cmp_str);
        for (size_t i = 1; i < nl; i++) {
            if (strcmp(wires[i - 1], wires[i]) == 0) {
                const char *dup = wires[i];
                free(wires);
                set_err(err, err_cap, "duplicate object layout %s", dup);
                return -1;
            }
        }
    }
    free(wires);

    if (!digest || digest[0] == 0) {
        set_err(err, err_cap, "schema digest missing");
        return -1;
    }
    return 0;
}

static void verify_schema_bin(const unsigned char *data, size_t len,
                              const char *digest, const jval_t *json_schema)
{
    char got[65];
    tg_sha256_hex((const char *)data, len, got);
    if (strcmp(got, digest) != 0) fail_fmt("schema.bin sha256 %s want %s", got, digest);

    size_t o = 0;
    uint32_t magic = rd_u32(data, len, &o);
    uint32_t fmt = rd_u32(data, len, &o);
    uint32_t ver = rd_u32(data, len, &o);
    uint32_t field_count = rd_u32(data, len, &o);
    uint32_t include_count = rd_u32(data, len, &o);
    uint32_t skip_count = rd_u32(data, len, &o);
    uint32_t unknown_count = rd_u32(data, len, &o);

    if (magic != SCHEMA_MAGIC || fmt != SCHEMA_FORMAT || ver != SCHEMA_VERSION)
        fail_fmt("bad schema.bin header");
    if ((int64_t)field_count != j_req_i64(json_schema, "field_count"))
        fail_fmt("schema.bin field_count mismatch");
    if ((int64_t)include_count != j_req_i64(json_schema, "include_count"))
        fail_fmt("schema.bin include_count mismatch");
    if ((int64_t)skip_count != j_req_i64(json_schema, "skip_count"))
        fail_fmt("schema.bin skip_count mismatch");
    if ((int64_t)unknown_count != j_req_i64(json_schema, "unknown_count"))
        fail_fmt("schema.bin unknown_count mismatch");

    for (uint32_t i = 0; i < field_count; i++) {
        rd_str_skip(data, len, &o); /* path */
        rd_str_skip(data, len, &o); /* section */
        rd_str_skip(data, len, &o); /* decl */
        rd_str_skip(data, len, &o); /* name */
        rd_str_skip(data, len, &o); /* clr */
        (void)rd_u8(data, len, &o); /* kind */
        (void)rd_u8(data, len, &o); /* action */
        (void)rd_u8(data, len, &o); /* static */
        rd_str_skip(data, len, &o); /* reason */
        rd_str_skip(data, len, &o); /* evidence */
    }

    uint32_t layout_count = rd_u32(data, len, &o);
    if ((int64_t)layout_count != j_req_i64(json_schema, "object_layout_count"))
        fail_fmt("schema.bin object_layout_count mismatch");

    for (uint32_t i = 0; i < layout_count; i++) {
        rd_str_skip(data, len, &o); /* wire */
        rd_str_skip(data, len, &o); /* base */
        uint32_t nfields = rd_u32(data, len, &o);
        for (uint32_t f = 0; f < nfields; f++) {
            rd_str_skip(data, len, &o); /* decl */
            rd_str_skip(data, len, &o); /* name */
            (void)rd_u8(data, len, &o); /* kind */
            rd_str_skip(data, len, &o); /* clr */
        }
    }

    if (o != len) fail_fmt("trailing schema.bin bytes");
}

/* ---- Packed sections ---- */

typedef struct {
    char **names;
    size_t n;
} str_list_t;

static void str_list_free(str_list_t *sl)
{
    for (size_t i = 0; i < sl->n; i++) free(sl->names[i]);
    free(sl->names);
    sl->names = NULL;
    sl->n = 0;
}

static void load_packed_names(const char *packed_dir, str_list_t out[6])
{
    for (int s = 0; s < 6; s++) {
        const char *section = k_bin_sections[s];
        char fname[64];
        snprintf(fname, sizeof(fname), "%s.bin", section);
        char *path = join_path(packed_dir, fname);
        if (!is_reg_file(path)) fail_fmt("packed section missing %s", path);

        size_t len = 0;
        char *raw = read_file_bytes(path, &len);
        free(path);
        const unsigned char *data = (const unsigned char *)raw;

        size_t o = 0;
        uint32_t mag = rd_u32(data, len, &o);
        uint32_t ver = rd_u32(data, len, &o);
        int32_t cnt = rd_i32(data, len, &o);
        if (mag != PACKED_MAGIC || ver != PACKED_VERSION || cnt < 0)
            fail_fmt("bad packed section %s", section);

        char **names = cnt > 0 ? malloc((size_t)cnt * sizeof(char *)) : NULL;
        const char **sorted = cnt > 0 ? malloc((size_t)cnt * sizeof(const char *)) : NULL;
        if (cnt > 0 && (!names || !sorted)) fail_fmt("out of memory");

        for (int32_t i = 0; i < cnt; i++) {
            char *name = rd_str_alloc(data, len, &o);
            int32_t plen = rd_i32(data, len, &o);
            if (plen < 0 || (size_t)plen > len - o) fail_fmt("bad packed payload %s", section);
            o += (size_t)plen;
            names[i] = name;
            sorted[i] = name;
        }
        if (o != len) fail_fmt("trailing packed bytes %s", section);
        free(raw);

        if (cnt > 1) {
            qsort(sorted, (size_t)cnt, sizeof(const char *), tg_cmp_str);
            for (int32_t i = 1; i < cnt; i++) {
                if (strcmp(sorted[i - 1], sorted[i]) == 0)
                    fail_fmt("duplicate packed name %s in %s", sorted[i], section);
            }
        }
        free(sorted);

        out[s].names = names;
        out[s].n = (size_t)cnt;
    }
}

/* ---- Field lookup & packed_for_section ---- */

typedef struct {
    const char *path;
    const jval_t *field;
} path_entry_t;

static int cmp_path_entry(const void *a, const void *b)
{
    const path_entry_t *pa = (const path_entry_t *)a;
    const path_entry_t *pb = (const path_entry_t *)b;
    return strcmp(pa->path, pb->path);
}

static const jval_t *lookup_field(const path_entry_t *entries, size_t n, const char *path)
{
    path_entry_t key;
    key.path = path;
    key.field = NULL;
    const path_entry_t *found = bsearch(&key, entries, n, sizeof(path_entry_t), cmp_path_entry);
    return found ? found->field : NULL;
}

typedef struct {
    const char *path;
    int kind;
    const char *clr;
} packed_row_t;

typedef struct {
    packed_row_t *rows;
    size_t n;
} packed_section_t;

static void build_packed_sections(const jval_t *schema, packed_section_t out[6])
{
    const jval_t *fields = j_obj_get(schema, "fields");
    size_t nf = fields->u.arr.n;
    path_entry_t *lookup = nf > 0 ? malloc(nf * sizeof(path_entry_t)) : NULL;
    if (nf > 0 && !lookup) fail_fmt("out of memory");

    for (size_t i = 0; i < nf; i++) {
        const jval_t *f = fields->u.arr.items[i];
        lookup[i].path = j_obj_get(f, "path")->u.str.s;
        lookup[i].field = f;
    }
    if (nf > 1) qsort(lookup, nf, sizeof(path_entry_t), cmp_path_entry);

    for (int s = 0; s < 6; s++) {
        const char *section = k_bin_sections[s];
        size_t cap = 64, n = 0;
        const char **names = malloc(cap * sizeof(const char *));
        if (!names) fail_fmt("out of memory");

        for (size_t i = 0; i < nf; i++) {
            const jval_t *f = fields->u.arr.items[i];
            const jval_t *act = j_obj_get(f, "action");
            const jval_t *st = j_obj_get(f, "static");
            const jval_t *sec = j_obj_get(f, "section");
            if (act && act->type == J_STR && strcmp(act->u.str.s, "include") == 0 &&
                st && st->type == J_BOOL && st->u.b &&
                sec && sec->type == J_STR && strcmp(sec->u.str.s, section) == 0) {
                if (n == cap) {
                    cap *= 2;
                    names = realloc(names, cap * sizeof(const char *));
                    if (!names) fail_fmt("out of memory");
                }
                names[n++] = j_obj_get(f, "path")->u.str.s;
            }
        }

        const char *const *extras = packed_extras_for(section);
        if (extras) {
            for (size_t e = 0; extras[e]; e++) {
                if (!lookup_field(lookup, nf, extras[e]))
                    fail_fmt("packed extra missing from schema: %s", extras[e]);
                if (n == cap) {
                    cap *= 2;
                    names = realloc(names, cap * sizeof(const char *));
                    if (!names) fail_fmt("out of memory");
                }
                names[n++] = extras[e];
            }
        }

        if (n > 1) qsort(names, n, sizeof(const char *), tg_cmp_str);

        /* Deduplicate sorted names */
        size_t u = 0;
        for (size_t i = 0; i < n; i++) {
            if (u == 0 || strcmp(names[u - 1], names[i]) != 0) {
                names[u++] = names[i];
            }
        }

        packed_row_t *rows = u > 0 ? malloc(u * sizeof(packed_row_t)) : NULL;
        if (u > 0 && !rows) fail_fmt("out of memory");
        for (size_t i = 0; i < u; i++) {
            const jval_t *meta = lookup_field(lookup, nf, names[i]);
            if (!meta) fail_fmt("missing schema field %s", names[i]);
            const jval_t *clr_v = j_obj_get(meta, "clr_type");
            rows[i].path = names[i];
            rows[i].kind = (int)j_req_i64(meta, "kind");
            rows[i].clr = (clr_v && clr_v->type == J_STR) ? clr_v->u.str.s : "";
        }
        free(names);
        out[s].rows = rows;
        out[s].n = u;
    }

    free(lookup);
}

/* ---- Emitters ---- */

static void emit_header(sbuf_t *sb, const jval_t *schema, const char *digest,
                        const packed_section_t packed[6])
{
    int64_t fc = j_req_i64(schema, "field_count");
    int64_t ic = j_req_i64(schema, "include_count");
    int64_t sc = j_req_i64(schema, "skip_count");
    int64_t uc = j_req_i64(schema, "unknown_count");
    int64_t lc = j_req_i64(schema, "object_layout_count");

    sb_printf(sb,
        "/* Generated from luminite-tick.schema.json format 3.\n"
        " * schema_sha256 %s\n"
        " * field_count %lld include_count %lld skip_count %lld layouts %lld\n"
        " * packed %zu,%zu,%zu,%zu,%zu,%zu\n"
        " * Do not hand-edit.\n"
        " */\n"
        "#define TR_TICK_SCHEMA_SHA256_HEX \"%s\"\n"
        "#define TR_TICK_SCHEMA_FORMAT 3\n"
        "#define TR_TICK_SCHEMA_VERSION 1\n"
        "#define TR_TICK_SCHEMA_MAGIC UINT32_C(0x53544D4C)\n"
        "#define TR_TICK_FIELD_COUNT %lld\n"
        "#define TR_TICK_INCLUDE_COUNT %lld\n"
        "#define TR_TICK_SKIP_COUNT %lld\n"
        "#define TR_TICK_UNKNOWN_COUNT %lld\n"
        "#define TR_TICK_OBJECT_LAYOUT_COUNT %lld\n"
        "#define TR_TICK_KIND_SLOT_HANDLE 30\n"
        "#define TR_TICK_KIND_UNSUPPORTED 255\n"
        "\n"
        "enum {\n"
        "    TR_TICK_KIND_NULL = 0,\n"
        "    TR_TICK_KIND_BOOL = 1,\n"
        "    TR_TICK_KIND_I8 = 2,\n"
        "    TR_TICK_KIND_U8 = 3,\n"
        "    TR_TICK_KIND_I16 = 4,\n"
        "    TR_TICK_KIND_U16 = 5,\n"
        "    TR_TICK_KIND_I32 = 6,\n"
        "    TR_TICK_KIND_U32 = 7,\n"
        "    TR_TICK_KIND_I64 = 8,\n"
        "    TR_TICK_KIND_U64 = 9,\n"
        "    TR_TICK_KIND_F32 = 10,\n"
        "    TR_TICK_KIND_F64 = 11,\n"
        "    TR_TICK_KIND_STRING = 12,\n"
        "    TR_TICK_KIND_ENUM = 13,\n"
        "    TR_TICK_KIND_ARRAY = 14,\n"
        "    TR_TICK_KIND_LIST = 15,\n"
        "    TR_TICK_KIND_QUEUE = 16,\n"
        "    TR_TICK_KIND_HASHSET = 17,\n"
        "    TR_TICK_KIND_DICT = 18,\n"
        "    TR_TICK_KIND_OBJECT = 19,\n"
        "    TR_TICK_KIND_POINT = 20,\n"
        "    TR_TICK_KIND_POINT16 = 21,\n"
        "    TR_TICK_KIND_RECT = 22,\n"
        "    TR_TICK_KIND_VEC2 = 23,\n"
        "    TR_TICK_KIND_VEC2D = 24,\n"
        "    TR_TICK_KIND_COLOR = 25,\n"
        "    TR_TICK_KIND_NULLABLE = 26,\n"
        "    TR_TICK_KIND_TUPLE2 = 27,\n"
        "    TR_TICK_KIND_GUID = 28,\n"
        "    TR_TICK_KIND_DATETIME = 29\n"
        "};\n"
        "\n"
        "static const int32_t k_tick_packed_counts[6] = { %zu, %zu, %zu, %zu, %zu, %zu };\n",
        digest,
        (long long)fc, (long long)ic, (long long)sc, (long long)lc,
        packed[0].n, packed[1].n, packed[2].n, packed[3].n, packed[4].n, packed[5].n,
        digest,
        (long long)fc, (long long)ic, (long long)sc, (long long)uc, (long long)lc,
        packed[0].n, packed[1].n, packed[2].n, packed[3].n, packed[4].n, packed[5].n);
}

static void emit_fields(sbuf_t *sb, const packed_section_t packed[6])
{
    sb_puts(sb, "/* Generated from luminite-tick.schema.json. Do not hand-edit. */\n");
    for (int s = 0; s < 6; s++) {
        if (s > 0) sb_putc(sb, '\n');
        const char *ident = k_bin_sections[s];
        const packed_section_t *ps = &packed[s];

        sb_printf(sb, "static const char *const k_%s_fields[] = {\n", ident);
        if (ps->n == 0) {
            sb_puts(sb, "    NULL\n");
        } else {
            for (size_t i = 0; i < ps->n; i++) {
                sb_puts(sb, "    \"");
                sb_put_c_escaped(sb, ps->rows[i].path);
                sb_puts(sb, i + 1 < ps->n ? "\",\n" : "\"\n");
            }
        }
        sb_puts(sb, "};\n");

        sb_printf(sb, "static const uint8_t k_%s_fields_kinds[] = {\n", ident);
        if (ps->n == 0) {
            sb_puts(sb, "    0\n");
        } else {
            for (size_t i = 0; i < ps->n; i++) {
                sb_printf(sb, i + 1 < ps->n ? "    %d,\n" : "    %d\n", ps->rows[i].kind);
            }
        }
        sb_puts(sb, "};\n");

        sb_printf(sb, "static const char *const k_%s_fields_clr[] = {\n", ident);
        if (ps->n == 0) {
            sb_puts(sb, "    NULL\n");
        } else {
            for (size_t i = 0; i < ps->n; i++) {
                sb_puts(sb, "    \"");
                sb_put_c_escaped(sb, ps->rows[i].clr);
                sb_puts(sb, i + 1 < ps->n ? "\",\n" : "\"\n");
            }
        }
        sb_puts(sb, "};\n");

        sb_printf(sb, "enum { k_%s_fields_count = %zu };\n", ident, ps->n);
    }

    sb_puts(sb,
        "\n"
        "static const char *const *const k_tick_section_fields[6] = {\n"
        "    k_world_globals_fields,\n"
        "    k_generation_globals_fields,\n"
        "    k_structures_fields,\n"
        "    k_collections_fields,\n"
        "    k_work_fields,\n"
        "    k_random_fields\n"
        "};\n"
        "static const uint8_t *const k_tick_section_kinds[6] = {\n"
        "    k_world_globals_fields_kinds,\n"
        "    k_generation_globals_fields_kinds,\n"
        "    k_structures_fields_kinds,\n"
        "    k_collections_fields_kinds,\n"
        "    k_work_fields_kinds,\n"
        "    k_random_fields_kinds\n"
        "};\n"
        "static const char *const *const k_tick_section_clr[6] = {\n"
        "    k_world_globals_fields_clr,\n"
        "    k_generation_globals_fields_clr,\n"
        "    k_structures_fields_clr,\n"
        "    k_collections_fields_clr,\n"
        "    k_work_fields_clr,\n"
        "    k_random_fields_clr\n"
        "};\n"
        "static const int32_t k_tick_section_field_counts[6] = {\n"
        "    k_world_globals_fields_count,\n"
        "    k_generation_globals_fields_count,\n"
        "    k_structures_fields_count,\n"
        "    k_collections_fields_count,\n"
        "    k_work_fields_count,\n"
        "    k_random_fields_count\n"
        "};\n");
}

static void emit_layouts(sbuf_t *sb, const jval_t *schema)
{
    const jval_t *layouts = j_obj_get(schema, "object_layouts");
    size_t nl = layouts->u.arr.n;

    sb_puts(sb, "/* Generated from luminite-tick.schema.json. Do not hand-edit. */\n");
    for (size_t i = 0; i < nl; i++) {
        if (i > 0) sb_putc(sb, '\n');
        const jval_t *layout = layouts->u.arr.items[i];
        const char *wire = j_obj_get(layout, "wire_type")->u.str.s;
        const jval_t *base_v = j_obj_get(layout, "base_type");
        const char *base = (base_v && base_v->type == J_STR) ? base_v->u.str.s : "";
        const jval_t *fields = j_obj_get(layout, "fields");
        size_t nf = fields->u.arr.n;

        sb_printf(sb, "static const char k_tick_layout_wire_%zu[] = \"", i);
        sb_put_c_escaped(sb, wire);
        sb_puts(sb, "\";\n");

        sb_printf(sb, "static const char k_tick_layout_base_%zu[] = \"", i);
        sb_put_c_escaped(sb, base);
        sb_puts(sb, "\";\n");

        sb_printf(sb, "static const char *const k_tick_layout_names_%zu[] = {\n", i);
        if (nf == 0) {
            sb_puts(sb, "    NULL\n");
        } else {
            for (size_t j = 0; j < nf; j++) {
                const char *nm = j_obj_get(fields->u.arr.items[j], "name")->u.str.s;
                sb_puts(sb, "    \"");
                sb_put_c_escaped(sb, nm);
                sb_puts(sb, j + 1 < nf ? "\",\n" : "\"\n");
            }
        }
        sb_puts(sb, "};\n");

        sb_printf(sb, "static const uint8_t k_tick_layout_kinds_%zu[] = {\n", i);
        if (nf == 0) {
            sb_puts(sb, "    0\n");
        } else {
            for (size_t j = 0; j < nf; j++) {
                int kind = (int)j_req_i64(fields->u.arr.items[j], "kind");
                sb_printf(sb, j + 1 < nf ? "    %d,\n" : "    %d\n", kind);
            }
        }
        sb_puts(sb, "};\n");

        sb_printf(sb, "static const char *const k_tick_layout_clr_%zu[] = {\n", i);
        if (nf == 0) {
            sb_puts(sb, "    NULL\n");
        } else {
            for (size_t j = 0; j < nf; j++) {
                const jval_t *cv = j_obj_get(fields->u.arr.items[j], "clr_type");
                const char *clr = (cv && cv->type == J_STR) ? cv->u.str.s : "";
                sb_puts(sb, "    \"");
                sb_put_c_escaped(sb, clr);
                sb_puts(sb, j + 1 < nf ? "\",\n" : "\"\n");
            }
        }
        sb_puts(sb, "};\n");

        sb_printf(sb, "enum { k_tick_layout_n_%zu = %zu };\n", i, nf);
    }

    sb_printf(sb, "\nenum { k_tick_object_layout_count = %zu };\n\n", nl);

    static const char *const k_tbl_hdrs[6] = {
        "static const char *const k_tick_layout_wire[] = {\n",
        "static const char *const k_tick_layout_base[] = {\n",
        "static const char *const *const k_tick_layout_names[] = {\n",
        "static const uint8_t *const k_tick_layout_kinds[] = {\n",
        "static const char *const *const k_tick_layout_clr[] = {\n",
        "static const int32_t k_tick_layout_n[] = {\n"
    };
    static const char *const k_tbl_pfx[6] = {
        "    k_tick_layout_wire_",
        "    k_tick_layout_base_",
        "    k_tick_layout_names_",
        "    k_tick_layout_kinds_",
        "    k_tick_layout_clr_",
        "    k_tick_layout_n_"
    };

    for (int t = 0; t < 6; t++) {
        sb_puts(sb, k_tbl_hdrs[t]);
        for (size_t i = 0; i < nl; i++) {
            sb_printf(sb, i + 1 < nl ? "%s%zu,\n" : "%s%zu\n", k_tbl_pfx[t], i);
        }
        if (nl == 0) sb_putc(sb, '\n');
        sb_puts(sb, "};\n");
    }
}

/* ---- Commands ---- */

static void check_packed_dir(const packed_section_t want[6], const char *packed_dir, int is_selftest)
{
    str_list_t got[6];
    load_packed_names(packed_dir, got);
    for (int s = 0; s < 6; s++) {
        const char *section = k_bin_sections[s];
        int match = (want[s].n == got[s].n);
        size_t min_n = want[s].n < got[s].n ? want[s].n : got[s].n;
        const char *diff_a = "<len>";
        const char *diff_b = "<len>";
        for (size_t i = 0; i < min_n; i++) {
            if (strcmp(want[s].rows[i].path, got[s].names[i]) != 0) {
                match = 0;
                diff_a = want[s].rows[i].path;
                diff_b = got[s].names[i];
                break;
            }
        }
        if (!match) {
            if (is_selftest) {
                fail_fmt("selftest packed mismatch %s", section);
            } else {
                fail_fmt("packed name mismatch in %s want %zu got %zu first_diff %s/%s",
                         section, want[s].n, got[s].n, diff_a, diff_b);
            }
        }
    }
    for (int s = 0; s < 6; s++) str_list_free(&got[s]);
}

static void cmd_generate(const char *schema_json_path, const char *outdir, const char *packed_dir)
{
    jarena_t arena = { NULL };
    size_t json_len = 0;
    char *json_text = read_file_bytes(schema_json_path, &json_len);
    jval_t *schema = j_parse(&arena, json_text);
    free(json_text);

    char *schema_bin_path = sibling_path(schema_json_path, "luminite-tick.schema.bin");
    char *digest_path = sibling_path(schema_json_path, "luminite-tick.schema.sha256");

    if (!is_reg_file(schema_bin_path)) fail_fmt("schema.bin missing: %s", schema_bin_path);
    size_t bin_len = 0;
    char *bin_raw = read_file_bytes(schema_bin_path, &bin_len);
    char digest[65];
    tg_sha256_hex(bin_raw, bin_len, digest);

    if (is_reg_file(digest_path)) {
        size_t dlen = 0;
        char *dtext = read_file_bytes(digest_path, &dlen);
        char *p = dtext;
        while (*p && isspace((unsigned char)*p)) p++;
        char *end = p + strlen(p);
        while (end > p && isspace((unsigned char)end[-1])) *--end = 0;
        if (strcmp(p, digest) != 0) fail_fmt("schema.sha256 file %s want %s", p, digest);
        free(dtext);
    }

    char err[512];
    if (validate_schema(schema, digest, err, sizeof(err)) != 0) fail_fmt("%s", err);
    verify_schema_bin((const unsigned char *)bin_raw, bin_len, digest, schema);
    free(bin_raw);
    free(schema_bin_path);
    free(digest_path);

    packed_section_t packed[6];
    build_packed_sections(schema, packed);

    if (packed_dir) check_packed_dir(packed, packed_dir, 0);

    mkdir_p(outdir);

    sbuf_t hdr, fld, lay;
    sb_init(&hdr, 4096);
    sb_init(&fld, 131072);
    sb_init(&lay, 262144);

    emit_header(&hdr, schema, digest, packed);
    emit_fields(&fld, packed);
    emit_layouts(&lay, schema);

    char *p_hdr = join_path(outdir, "tick_schema_header.inc");
    char *p_fld = join_path(outdir, "tick_schema_fields.inc");
    char *p_lay = join_path(outdir, "tick_schema_layouts.inc");

    tg_write_if_changed(p_hdr, hdr.data, hdr.len);
    tg_write_if_changed(p_fld, fld.data, fld.len);
    tg_write_if_changed(p_lay, lay.data, lay.len);

    printf("wrote tick_schema_*.inc schema_sha256 %s fields=%lld layouts=%lld packed=%zu,%zu,%zu,%zu,%zu,%zu\n",
           digest,
           (long long)j_req_i64(schema, "field_count"),
           (long long)j_req_i64(schema, "object_layout_count"),
           packed[0].n, packed[1].n, packed[2].n, packed[3].n, packed[4].n, packed[5].n);

    free(p_hdr);
    free(p_fld);
    free(p_lay);
    free(hdr.data);
    free(fld.data);
    free(lay.data);
    for (int s = 0; s < 6; s++) free(packed[s].rows);
    jarena_free(&arena);
}

static void cmd_selftest(const char *schema_json_path, const char *packed_dir)
{
    jarena_t arena = { NULL };
    size_t json_len = 0;
    char *json_text = read_file_bytes(schema_json_path, &json_len);
    jval_t *schema = j_parse(&arena, json_text);
    free(json_text);

    char *schema_bin_path = sibling_path(schema_json_path, "luminite-tick.schema.bin");
    if (!is_reg_file(schema_bin_path)) fail_fmt("schema.bin missing: %s", schema_bin_path);
    size_t bin_len = 0;
    char *bin_raw = read_file_bytes(schema_bin_path, &bin_len);
    char digest[65];
    tg_sha256_hex(bin_raw, bin_len, digest);

    char err[512];
    if (validate_schema(schema, digest, err, sizeof(err)) != 0) fail_fmt("%s", err);
    verify_schema_bin((const unsigned char *)bin_raw, bin_len, digest, schema);
    free(bin_raw);
    free(schema_bin_path);

    packed_section_t packed[6];
    build_packed_sections(schema, packed);
    check_packed_dir(packed, packed_dir, 1);
    for (int s = 0; s < 6; s++) free(packed[s].rows);

    jval_t *kind_map = j_obj_get(schema, "kind_map");
    jval_t *slot_handle = j_obj_get(kind_map, "slot_handle");
    if (!slot_handle || slot_handle->type != J_INT || slot_handle->u.i != 30)
        fail_fmt("selftest slot_handle kind");
    if (j_req_i64(schema, "unknown_count") != 0)
        fail_fmt("selftest unknown_count");

    /* Negative test 1: bad kind_map.slot_handle */
    int64_t orig_sh = slot_handle->u.i;
    slot_handle->u.i = 31;
    err[0] = 0;
    if (validate_schema(schema, digest, err, sizeof(err)) == 0)
        fail_fmt("bad kind_map did not fail closed");
    if (!strstr(err, "kind_map.slot_handle"))
        fail_fmt("unexpected bad kind_map error: %s", err);
    slot_handle->u.i = orig_sh;

    /* Negative test 2: duplicate schema path */
    jval_t *fields = j_obj_get(schema, "fields");
    jval_t *fc = j_obj_get(schema, "field_count");
    size_t orig_n = fields->u.arr.n;
    jval_t **orig_items = fields->u.arr.items;
    if (orig_n == 0) fail_fmt("selftest empty fields");
    jval_t **dup_items = malloc((orig_n + 1) * sizeof(jval_t *));
    if (!dup_items) fail_fmt("out of memory");
    memcpy(dup_items, orig_items, orig_n * sizeof(jval_t *));
    dup_items[orig_n] = orig_items[0];
    fields->u.arr.items = dup_items;
    fields->u.arr.n = orig_n + 1;
    fc->u.i = (int64_t)(orig_n + 1);

    err[0] = 0;
    if (validate_schema(schema, digest, err, sizeof(err)) == 0)
        fail_fmt("duplicate path did not fail closed");
    if (!strstr(err, "duplicate schema path"))
        fail_fmt("unexpected duplicate path error: %s", err);

    fields->u.arr.items = orig_items;
    fields->u.arr.n = orig_n;
    fc->u.i = (int64_t)orig_n;
    free(dup_items);

    puts("PASS gen_tick_schema_inc selftest");
    jarena_free(&arena);
}

int main(int argc, char **argv)
{
    if (argc >= 2 && strcmp(argv[1], "selftest") == 0) {
        if (argc != 4) fail_fmt("usage: gen_tick_schema_inc.py selftest SCHEMA.json PACKED_DIR");
        cmd_selftest(argv[2], argv[3]);
        return 0;
    }
    if (argc != 3 && argc != 4)
        fail_fmt("usage: gen_tick_schema_inc.py SCHEMA.json OUTDIR [PACKED_DIR]");
    const char *packed = (argc == 4) ? argv[3] : NULL;
    cmd_generate(argv[1], argv[2], packed);
    return 0;
}
