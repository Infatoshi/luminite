#define _POSIX_C_SOURCE 200809L

#include <errno.h>
#include <inttypes.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "terraria/tick_driver.h"

enum {
    TR_TICK_ACCEPT_OK = 0,
    TR_TICK_ACCEPT_FAIL = 1,
    TR_TICK_ACCEPT_CONFIG = 2,
    TR_TICK_ACCEPT_PATH = 4096
};

#define TR_TICK_ACCEPT_ARENA ((size_t)3 * 1024 * 1024 * 1024)

static const char *const k_bin_names[TR_TICK_BIN_SECTION_COUNT] = {
    "world_globals", "generation_globals", "structures", "collections", "work", "random"
};

typedef struct {
    char fixture[TR_TICK_ACCEPT_PATH];
    char phase[256];
    int32_t slot;
    int have_slot;
    int inspect;
    int32_t talk_npc;
    int have_talk_npc;
    int32_t craft;
    int have_craft;
} accept_cfg;

typedef struct {
    char stream[8];
    char method[24];
    int32_t arg0;
    int32_t arg1;
    int32_t result;
    uint64_t result_bits;
} side_draw;

typedef struct {
    int32_t schema_version;
    int32_t draw_count;
    uint64_t gen_calls;
    uint64_t gen_draws;
    uint64_t gen_digest;
    uint64_t gen_state;
    uint64_t main_calls;
    uint64_t main_draws;
    uint64_t main_digest;
    uint64_t main_state;
    int32_t n_draws;
    side_draw draws[TR_TICK_DRAW_CAP];
} side_t;

static void cfg_init(accept_cfg *c)
{
    memset(c, 0, sizeof(*c));
    c->slot = TR_TICK_SLOT_NONE;
}

static int fail_cfg(FILE *err, const char *msg, const char *detail)
{
    if (detail)
        fprintf(err, "config error: %s: %s\n", msg, detail);
    else
        fprintf(err, "config error: %s\n", msg);
    return TR_TICK_ACCEPT_CONFIG;
}

static int set_key(accept_cfg *c, const char *key, const char *value, FILE *err)
{
    if (strcmp(key, "fixture") == 0) {
        /* Repo confs name fixtures as out/... under the repo root. */
        char rooted[sizeof(c->fixture)];
        if (strncmp(value, "out/", 4) == 0) {
            int n = snprintf(rooted, sizeof(rooted), "%s/%s", LUMINITE_ROOT, value);
            if (n < 0 || (size_t)n >= sizeof(rooted)) return fail_cfg(err, "fixture too long", value);
            value = rooted;
        }
        if (value[0] != '/') return fail_cfg(err, "fixture must be absolute", value);
        if (strlen(value) >= sizeof(c->fixture)) return fail_cfg(err, "fixture too long", value);
        memcpy(c->fixture, value, strlen(value) + 1);
        return TR_TICK_ACCEPT_OK;
    }
    if (strcmp(key, "phase") == 0) {
        if (strlen(value) >= sizeof(c->phase)) return fail_cfg(err, "phase too long", value);
        memcpy(c->phase, value, strlen(value) + 1);
        return TR_TICK_ACCEPT_OK;
    }
    if (strcmp(key, "slot") == 0) {
        char *end = NULL;
        long v;
        if (value[0] == 0) return TR_TICK_ACCEPT_OK;
        v = strtol(value, &end, 10);
        if (!end || *end != 0) return fail_cfg(err, "slot must be an integer", value);
        c->slot = (int32_t)v;
        c->have_slot = 1;
        return TR_TICK_ACCEPT_OK;
    }
    if (strcmp(key, "inspect") == 0) {
        c->inspect = (strcmp(value, "1") == 0 || strcmp(value, "true") == 0);
        return TR_TICK_ACCEPT_OK;
    }
    if (strcmp(key, "talk_npc") == 0) {
        char *end = NULL;
        long v;
        if (value[0] == 0) return TR_TICK_ACCEPT_OK;
        v = strtol(value, &end, 10);
        if (!end || *end != 0) return fail_cfg(err, "talk_npc must be an integer", value);
        c->talk_npc = (int32_t)v;
        c->have_talk_npc = 1;
        return TR_TICK_ACCEPT_OK;
    }
    if (strcmp(key, "craft") == 0) {
        char *end = NULL;
        long v;
        if (value[0] == 0) return TR_TICK_ACCEPT_OK;
        v = strtol(value, &end, 10);
        if (!end || *end != 0) return fail_cfg(err, "craft must be an integer", value);
        c->craft = (int32_t)v;
        c->have_craft = 1;
        return TR_TICK_ACCEPT_OK;
    }
    return fail_cfg(err, "unknown key", key);
}

static int load_conf(accept_cfg *c, const char *path, FILE *err)
{
    FILE *f;
    char line[8192];
    if (path[0] != '/') return fail_cfg(err, "path must be absolute", "--conf");
    f = fopen(path, "r");
    if (!f) return fail_cfg(err, "cannot open --conf", path);
    while (fgets(line, sizeof(line), f)) {
        char *p = line;
        char *eq;
        char *val;
        size_t n;
        while (*p == ' ' || *p == '\t') p++;
        if (*p == 0 || *p == '#' || *p == '\n') continue;
        eq = strchr(p, '=');
        if (!eq) {
            fclose(f);
            return fail_cfg(err, "conf line missing =", p);
        }
        *eq = 0;
        val = eq + 1;
        n = strlen(p);
        while (n > 0 && (p[n - 1] == ' ' || p[n - 1] == '\t')) p[--n] = 0;
        while (*val == ' ' || *val == '\t') val++;
        n = strlen(val);
        while (n > 0 && (val[n - 1] == '\n' || val[n - 1] == '\r' || val[n - 1] == ' ' || val[n - 1] == '\t'))
            val[--n] = 0;
        if (n >= 2 && ((val[0] == '"' && val[n - 1] == '"') || (val[0] == '\'' && val[n - 1] == '\''))) {
            val[n - 1] = 0;
            val++;
        }
        if (set_key(c, p, val, err) != TR_TICK_ACCEPT_OK) {
            fclose(f);
            return TR_TICK_ACCEPT_CONFIG;
        }
    }
    fclose(f);
    return TR_TICK_ACCEPT_OK;
}

static int parse_args(accept_cfg *c, int argc, char **argv, FILE *err)
{
    int i;
    int have_conf = 0;
    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--conf") == 0) {
            if (i + 1 >= argc) return fail_cfg(err, "--conf needs PATH", NULL);
            if (have_conf) return fail_cfg(err, "duplicate --conf", NULL);
            have_conf = 1;
            if (load_conf(c, argv[++i], err) != TR_TICK_ACCEPT_OK) return TR_TICK_ACCEPT_CONFIG;
        } else if (strcmp(argv[i], "--set") == 0) {
            char *eq;
            if (i + 1 >= argc) return fail_cfg(err, "--set needs key=value", NULL);
            eq = strchr(argv[++i], '=');
            if (!eq) return fail_cfg(err, "--set needs key=value", argv[i]);
            *eq = 0;
            if (set_key(c, argv[i], eq + 1, err) != TR_TICK_ACCEPT_OK) return TR_TICK_ACCEPT_CONFIG;
        } else if (strcmp(argv[i], "--inspect") == 0) {
            c->inspect = 1;
        } else {
            return fail_cfg(err, "unknown argument", argv[i]);
        }
    }
    if (!have_conf) return fail_cfg(err, "--conf PATH is required", NULL);
    if (c->fixture[0] == 0) return fail_cfg(err, "fixture is required", NULL);
    if (c->phase[0] == 0) return fail_cfg(err, "phase is required", NULL);
    return TR_TICK_ACCEPT_OK;
}

static int read_all(const char *path, char **out, size_t *n)
{
    FILE *f = fopen(path, "rb");
    long sz;
    char *buf;
    if (!f) return -1;
    if (fseek(f, 0, SEEK_END) != 0) { fclose(f); return -1; }
    sz = ftell(f);
    if (sz < 0 || fseek(f, 0, SEEK_SET) != 0) { fclose(f); return -1; }
    buf = (char *)malloc((size_t)sz + 1u);
    if (!buf) { fclose(f); return -1; }
    if ((size_t)sz > 0 && fread(buf, 1, (size_t)sz, f) != (size_t)sz) {
        free(buf); fclose(f); return -1;
    }
    fclose(f);
    buf[sz] = 0;
    *out = buf;
    *n = (size_t)sz;
    return 0;
}

static const char *skip_ws(const char *p, const char *end)
{
    while (p < end && (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r')) p++;
    return p;
}

static int parse_hex_u64(const char *s, uint64_t *out)
{
    uint64_t v = 0;
    int i;
    if (!s || strlen(s) != 16) return -1;
    for (i = 0; i < 16; i++) {
        unsigned d;
        char c = s[i];
        if (c >= '0' && c <= '9') d = (unsigned)(c - '0');
        else if (c >= 'a' && c <= 'f') d = (unsigned)(c - 'a' + 10);
        else if (c >= 'A' && c <= 'F') d = (unsigned)(c - 'A' + 10);
        else return -1;
        v = (v << 4) | (uint64_t)d;
    }
    *out = v;
    return 0;
}

static int json_find_number(const char *json, const char *key, long *out)
{
    char pat[128];
    const char *p;
    char *end = NULL;
    snprintf(pat, sizeof(pat), "\"%s\":", key);
    p = strstr(json, pat);
    if (!p) return -1;
    p += strlen(pat);
    while (*p == ' ') p++;
    if (strncmp(p, "null", 4) == 0) {
        *out = 0;
        return 1;
    }
    *out = strtol(p, &end, 10);
    if (!end || end == p) return -1;
    return 0;
}

static int json_find_hex(const char *json, const char *key, uint64_t *out)
{
    char pat[128];
    const char *p;
    char buf[17];
    snprintf(pat, sizeof(pat), "\"%s\":\"", key);
    p = strstr(json, pat);
    if (!p) return -1;
    p += strlen(pat);
    if (strlen(p) < 16) return -1;
    memcpy(buf, p, 16);
    buf[16] = 0;
    return parse_hex_u64(buf, out);
}

static const char *stream_obj(const char *json, const char *name)
{
    char pat[32];
    snprintf(pat, sizeof(pat), "\"%s\":{", name);
    return strstr(json, pat);
}

static int parse_sidecar(const char *path, side_t *s, FILE *err)
{
    char *json = NULL;
    size_t n = 0;
    long v;
    const char *gen;
    const char *main;
    const char *draws;
    const char *p;
    memset(s, 0, sizeof(*s));
    if (read_all(path, &json, &n) != 0) {
        fprintf(err, "cannot read sidecar %s\n", path);
        return -1;
    }
    if (json_find_number(json, "schema_version", &v) != 0 || v != 1) {
        fprintf(err, "sidecar schema_version must be 1\n");
        free(json);
        return -1;
    }
    s->schema_version = (int32_t)v;
    if (json_find_number(json, "draw_count", &v) != 0) {
        fprintf(err, "sidecar missing draw_count\n");
        free(json);
        return -1;
    }
    s->draw_count = (int32_t)v;
    gen = stream_obj(json, "gen");
    main = stream_obj(json, "main");
    if (!gen || !main) {
        fprintf(err, "sidecar missing gen/main\n");
        free(json);
        return -1;
    }
    if (json_find_number(gen, "calls", &v) != 0) { free(json); return -1; }
    s->gen_calls = (uint64_t)v;
    if (json_find_number(gen, "draws", &v) != 0) { free(json); return -1; }
    s->gen_draws = (uint64_t)v;
    if (json_find_hex(gen, "digest", &s->gen_digest) != 0) { free(json); return -1; }
    if (json_find_hex(gen, "state", &s->gen_state) != 0) { free(json); return -1; }
    if (json_find_number(main, "calls", &v) != 0) { free(json); return -1; }
    s->main_calls = (uint64_t)v;
    if (json_find_number(main, "draws", &v) != 0) { free(json); return -1; }
    s->main_draws = (uint64_t)v;
    if (json_find_hex(main, "digest", &s->main_digest) != 0) { free(json); return -1; }
    if (json_find_hex(main, "state", &s->main_state) != 0) { free(json); return -1; }

    draws = strstr(json, "\"draws\":[");
    if (!draws) { free(json); return -1; }
    p = strchr(draws, '[');
    if (!p) { free(json); return -1; }
    p++;
    while (*p) {
        side_draw *d;
        char method[24];
        char stream[8];
        const char *q;
        long num;
        char bits[17];
        p = skip_ws(p, json + n);
        if (*p == ']') break;
        if (*p == ',') { p++; continue; }
        if (*p != '{') { free(json); return -1; }
        if (s->n_draws >= TR_TICK_DRAW_CAP)
            break;
        d = &s->draws[s->n_draws];
        memset(d, 0, sizeof(*d));
        q = strstr(p, "\"stream\":\"");
        if (!q || q > p + 400) { free(json); return -1; }
        q += 10;
        {
            size_t k = 0;
            while (k + 1 < sizeof(stream) && q[k] && q[k] != '"') {
                stream[k] = q[k];
                k++;
            }
            stream[k] = 0;
        }
        memcpy(d->stream, stream, sizeof(d->stream));
        q = strstr(p, "\"method\":\"");
        if (!q || q > p + 400) { free(json); return -1; }
        q += 10;
        {
            size_t k = 0;
            while (k + 1 < sizeof(method) && q[k] && q[k] != '"') {
                method[k] = q[k];
                k++;
            }
            method[k] = 0;
        }
        memcpy(d->method, method, sizeof(d->method));
        q = strstr(p, "\"arg0\":");
        if (!q) { free(json); return -1; }
        num = strtol(q + 7, NULL, 10);
        d->arg0 = (int32_t)num;
        q = strstr(p, "\"arg1\":");
        if (!q) { free(json); return -1; }
        num = strtol(q + 7, NULL, 10);
        d->arg1 = (int32_t)num;
        q = strstr(p, "\"result\":");
        if (!q) { free(json); return -1; }
        num = strtol(q + 9, NULL, 10);
        d->result = (int32_t)num;
        q = strstr(p, "\"result_bits\":\"");
        if (!q) { free(json); return -1; }
        q += 15;
        memcpy(bits, q, 16);
        bits[16] = 0;
        if (parse_hex_u64(bits, &d->result_bits) != 0) { free(json); return -1; }
        s->n_draws++;
        p = strchr(p, '}');
        if (!p) { free(json); return -1; }
        p++;
    }
    free(json);
    if (s->n_draws != s->draw_count
        && !(s->n_draws == TR_TICK_DRAW_CAP && s->draw_count > s->n_draws)) {
        fprintf(err, "sidecar draw_count %d != parsed %d\n", (int)s->draw_count, (int)s->n_draws);
        return -1;
    }
    return 0;
}

static const char *op_method(uint8_t op)
{
    switch (op) {
    case TR_RNG_OP_NEXT:
    case TR_RNG_OP_NEXT_MAX:
    case TR_RNG_OP_NEXT_RANGE:
        return "Next";
    case TR_RNG_OP_NEXT_DOUBLE:
        return "NextDouble";
    case TR_RNG_OP_NEXT_BYTES:
        return "NextBytes";
    default:
        return "unknown";
    }
}

static const char *stream_name(uint8_t id)
{
    if (id == TR_RNG_STREAM_GEN) return "gen";
    if (id == TR_RNG_STREAM_MAIN) return "main";
    return "unknown";
}

static void print_mismatch(FILE *out, const char *section, const char *path,
                           int32_t slot, int have_slot, int64_t index, int have_index,
                           const char *expected, const char *actual,
                           int64_t draw_index, int have_draw,
                           uint64_t native_draws, uint64_t oracle_draws)
{
    fprintf(out, "{\"mismatch\":true,\"section\":\"%s\",\"path\":\"%s\"",
            section ? section : "", path ? path : "");
    if (have_slot)
        fprintf(out, ",\"slot\":%" PRId32, slot);
    else
        fprintf(out, ",\"slot\":null");
    if (have_index)
        fprintf(out, ",\"index\":%" PRId64, index);
    else
        fprintf(out, ",\"index\":null");
    fprintf(out, ",\"expected\":\"%s\",\"actual\":\"%s\"",
            expected ? expected : "", actual ? actual : "");
    if (have_draw)
        fprintf(out, ",\"draw_index\":%" PRId64, draw_index);
    else
        fprintf(out, ",\"draw_index\":null");
    fprintf(out, ",\"native_draws\":%" PRIu64 ",\"oracle_draws\":%" PRIu64 "}\n",
            native_draws, oracle_draws);
}

static void fmt_value(const tr_ck_value_t *v, char *buf, size_t cap)
{
    if (!v) {
        snprintf(buf, cap, "<null>");
        return;
    }
    switch (v->kind) {
    case TR_CK_KIND_NULL: snprintf(buf, cap, "null"); break;
    case TR_CK_KIND_BOOL: snprintf(buf, cap, "%s", v->b ? "true" : "false"); break;
    case TR_CK_KIND_I8: snprintf(buf, cap, "%" PRId32, (int32_t)v->i8v); break;
    case TR_CK_KIND_U8: snprintf(buf, cap, "%" PRIu32, (uint32_t)v->u8v); break;
    case TR_CK_KIND_I16: snprintf(buf, cap, "%" PRId32, (int32_t)v->u.i16); break;
    case TR_CK_KIND_U16: snprintf(buf, cap, "%" PRIu32, (uint32_t)v->u.u16); break;
    case TR_CK_KIND_I32: snprintf(buf, cap, "%" PRId32, v->u.i32); break;
    case TR_CK_KIND_U32: snprintf(buf, cap, "%" PRIu32, v->u.u32); break;
    case TR_CK_KIND_I64: snprintf(buf, cap, "%" PRId64, v->u.i64); break;
    case TR_CK_KIND_U64: snprintf(buf, cap, "%" PRIu64, v->u.u64); break;
    case TR_CK_KIND_F32: {
        uint32_t bits;
        memcpy(&bits, &v->u.f32, 4);
        snprintf(buf, cap, "%08x", bits);
        break;
    }
    case TR_CK_KIND_F64: {
        uint64_t bits;
        memcpy(&bits, &v->u.f64, 8);
        snprintf(buf, cap, "%016" PRIx64, bits);
        break;
    }
    case TR_CK_KIND_STRING:
        snprintf(buf, cap, "%.*s", (int)v->u.str.len, v->u.str.ptr ? v->u.str.ptr : "");
        break;
    case TR_CK_KIND_ENUM:
        snprintf(buf, cap, "enum:%d", (int)v->u.enumv.raw);
        break;
    case TR_CK_KIND_VEC2: {
        uint32_t x, y;
        memcpy(&x, &v->u.vec2.x, 4);
        memcpy(&y, &v->u.vec2.y, 4);
        snprintf(buf, cap, "vec2:%08x,%08x", x, y);
        break;
    }
    default:
        snprintf(buf, cap, "kind:%u n=%d", (unsigned)v->kind, (int)v->n);
        break;
    }
}

static int cmp_value(const tr_ck_value_t *a, const tr_ck_value_t *b,
                     const char *section, char *path, size_t path_cap, size_t path_len,
                     FILE *out, uint64_t native_draws, uint64_t oracle_draws);

static int path_push(char *path, size_t cap, size_t *len, const char *suffix)
{
    int n;
    if (*len >= cap) return -1;
    n = snprintf(path + *len, cap - *len, "%s", suffix);
    if (n < 0 || (size_t)n >= cap - *len) return -1;
    *len += (size_t)n;
    return 0;
}

static int cmp_value(const tr_ck_value_t *a, const tr_ck_value_t *b,
                     const char *section, char *path, size_t path_cap, size_t path_len,
                     FILE *out, uint64_t native_draws, uint64_t oracle_draws)
{
    char ea[128], aa[128];
    int32_t i;
    if (!a || !b) {
        print_mismatch(out, section, path, 0, 0, 0, 0, "<missing>", "<missing>",
                       0, 0, native_draws, oracle_draws);
        return -1;
    }
    if (a->kind != b->kind) {
        fmt_value(a, aa, sizeof(aa));
        fmt_value(b, ea, sizeof(ea));
        print_mismatch(out, section, path, 0, 0, 0, 0, ea, aa,
                       0, 0, native_draws, oracle_draws);
        return -1;
    }
    switch (a->kind) {
    case TR_CK_KIND_NULL:
        return 0;
    case TR_CK_KIND_BOOL:
    case TR_CK_KIND_I8:
    case TR_CK_KIND_U8:
    case TR_CK_KIND_I16:
    case TR_CK_KIND_U16:
    case TR_CK_KIND_I32:
    case TR_CK_KIND_U32:
    case TR_CK_KIND_I64:
    case TR_CK_KIND_U64:
    case TR_CK_KIND_STRING:
    case TR_CK_KIND_ENUM:
    case TR_CK_KIND_POINT:
    case TR_CK_KIND_POINT16:
    case TR_CK_KIND_RECT:
    case TR_CK_KIND_COLOR:
    case TR_CK_KIND_GUID:
    case TR_CK_KIND_DATETIME:
    case 30:
        if (a->kind == TR_CK_KIND_BOOL && a->b == b->b) return 0;
        if (a->kind == TR_CK_KIND_I8 && a->i8v == b->i8v) return 0;
        if (a->kind == TR_CK_KIND_U8 && a->u8v == b->u8v) return 0;
        if (a->kind == TR_CK_KIND_I16 && a->u.i16 == b->u.i16) return 0;
        if (a->kind == TR_CK_KIND_U16 && a->u.u16 == b->u.u16) return 0;
        if (a->kind == TR_CK_KIND_I32 && a->u.i32 == b->u.i32) return 0;
        if (a->kind == TR_CK_KIND_U32 && a->u.u32 == b->u.u32) return 0;
        if (a->kind == TR_CK_KIND_I64 && a->u.i64 == b->u.i64) return 0;
        if (a->kind == TR_CK_KIND_U64 && a->u.u64 == b->u.u64) return 0;
        if (a->kind == TR_CK_KIND_STRING) {
            if (a->u.str.len == b->u.str.len
                && ((a->u.str.len <= 0)
                    || (a->u.str.ptr && b->u.str.ptr
                        && memcmp(a->u.str.ptr, b->u.str.ptr, (size_t)a->u.str.len) == 0)))
                return 0;
        } else if (a->kind == TR_CK_KIND_ENUM) {
            if (a->u.enumv.raw == b->u.enumv.raw) return 0;
        } else if (a->kind == TR_CK_KIND_POINT) {
            if (a->u.point.x == b->u.point.x && a->u.point.y == b->u.point.y) return 0;
        } else if (a->kind == TR_CK_KIND_POINT16) {
            if (a->u.point16.x == b->u.point16.x && a->u.point16.y == b->u.point16.y) return 0;
        } else if (a->kind == TR_CK_KIND_RECT) {
            if (a->u.rect.x == b->u.rect.x && a->u.rect.y == b->u.rect.y
                && a->u.rect.w == b->u.rect.w && a->u.rect.h == b->u.rect.h)
                return 0;
        } else if (a->kind == TR_CK_KIND_COLOR) {
            if (a->u.color.r == b->u.color.r && a->u.color.g == b->u.color.g
                && a->u.color.b == b->u.color.b && a->u.color.a == b->u.color.a)
                return 0;
        } else if (a->kind == TR_CK_KIND_GUID) {
            if (memcmp(a->u.guid, b->u.guid, 16) == 0) return 0;
        } else if (a->kind == TR_CK_KIND_DATETIME) {
            if (a->u.datetime.ticks == b->u.datetime.ticks
                && a->u.datetime.kind == b->u.datetime.kind)
                return 0;
        } else if (a->kind == 30) {
            if (a->u8v == b->u8v && a->u.i32 == b->u.i32) return 0;
        }
        fmt_value(b, ea, sizeof(ea));
        fmt_value(a, aa, sizeof(aa));
        print_mismatch(out, section, path, 0, 0, 0, 0, ea, aa, 0, 0, native_draws, oracle_draws);
        return -1;
    case TR_CK_KIND_F32: {
        uint32_t ba, bb;
        memcpy(&ba, &a->u.f32, 4);
        memcpy(&bb, &b->u.f32, 4);
        if (ba == bb) return 0;
        fmt_value(b, ea, sizeof(ea));
        fmt_value(a, aa, sizeof(aa));
        print_mismatch(out, section, path, 0, 0, 0, 0, ea, aa, 0, 0, native_draws, oracle_draws);
        return -1;
    }
    case TR_CK_KIND_F64: {
        uint64_t ba, bb;
        memcpy(&ba, &a->u.f64, 8);
        memcpy(&bb, &b->u.f64, 8);
        if (ba == bb) return 0;
        fmt_value(b, ea, sizeof(ea));
        fmt_value(a, aa, sizeof(aa));
        print_mismatch(out, section, path, 0, 0, 0, 0, ea, aa, 0, 0, native_draws, oracle_draws);
        return -1;
    }
    case TR_CK_KIND_VEC2: {
        uint32_t ax, ay, bx, by;
        memcpy(&ax, &a->u.vec2.x, 4);
        memcpy(&ay, &a->u.vec2.y, 4);
        memcpy(&bx, &b->u.vec2.x, 4);
        memcpy(&by, &b->u.vec2.y, 4);
        if (ax == bx && ay == by) return 0;
        fmt_value(b, ea, sizeof(ea));
        fmt_value(a, aa, sizeof(aa));
        print_mismatch(out, section, path, 0, 0, 0, 0, ea, aa, 0, 0, native_draws, oracle_draws);
        return -1;
    }
    case TR_CK_KIND_VEC2D: {
        uint64_t ax, ay, bx, by;
        memcpy(&ax, &a->u.vec2d.x, 8);
        memcpy(&ay, &a->u.vec2d.y, 8);
        memcpy(&bx, &b->u.vec2d.x, 8);
        memcpy(&by, &b->u.vec2d.y, 8);
        if (ax == bx && ay == by) return 0;
        fmt_value(b, ea, sizeof(ea));
        fmt_value(a, aa, sizeof(aa));
        print_mismatch(out, section, path, 0, 0, 0, 0, ea, aa, 0, 0, native_draws, oracle_draws);
        return -1;
    }
    case TR_CK_KIND_NULLABLE:
        return cmp_value(a->u.inner, b->u.inner, section, path, path_cap, path_len,
                         out, native_draws, oracle_draws);
    case TR_CK_KIND_ARRAY:
    case TR_CK_KIND_LIST:
    case TR_CK_KIND_QUEUE:
    case TR_CK_KIND_HASHSET:
    case TR_CK_KIND_TUPLE2:
        if (a->n != b->n) {
            snprintf(aa, sizeof(aa), "n=%d", (int)a->n);
            snprintf(ea, sizeof(ea), "n=%d", (int)b->n);
            print_mismatch(out, section, path, 0, 0, 0, 0, ea, aa, 0, 0, native_draws, oracle_draws);
            return -1;
        }
        for (i = 0; i < a->n; i++) {
            size_t nlen = path_len;
            char idx[32];
            snprintf(idx, sizeof(idx), "[%d]", (int)i);
            if (path_push(path, path_cap, &nlen, idx) != 0) return -1;
            if (cmp_value(&a->u.seq.items[i], &b->u.seq.items[i], section, path, path_cap, nlen,
                          out, native_draws, oracle_draws) != 0)
                return -1;
            path[path_len] = 0;
        }
        return 0;
    case TR_CK_KIND_DICT:
        if (a->n != b->n) {
            snprintf(aa, sizeof(aa), "n=%d", (int)a->n);
            snprintf(ea, sizeof(ea), "n=%d", (int)b->n);
            print_mismatch(out, section, path, 0, 0, 0, 0, ea, aa, 0, 0, native_draws, oracle_draws);
            return -1;
        }
        for (i = 0; i < a->n; i++) {
            size_t nlen = path_len;
            char idx[40];
            snprintf(idx, sizeof(idx), ".key[%d]", (int)i);
            if (path_push(path, path_cap, &nlen, idx) != 0) return -1;
            if (cmp_value(&a->u.dict.keys[i], &b->u.dict.keys[i], section, path, path_cap, nlen,
                          out, native_draws, oracle_draws) != 0)
                return -1;
            path[path_len] = 0;
            nlen = path_len;
            snprintf(idx, sizeof(idx), ".val[%d]", (int)i);
            if (path_push(path, path_cap, &nlen, idx) != 0) return -1;
            if (cmp_value(&a->u.dict.vals[i], &b->u.dict.vals[i], section, path, path_cap, nlen,
                          out, native_draws, oracle_draws) != 0)
                return -1;
            path[path_len] = 0;
        }
        return 0;
    case TR_CK_KIND_OBJECT:
        if (a->n != b->n) {
            snprintf(aa, sizeof(aa), "n=%d", (int)a->n);
            snprintf(ea, sizeof(ea), "n=%d", (int)b->n);
            print_mismatch(out, section, path, 0, 0, 0, 0, ea, aa, 0, 0, native_draws, oracle_draws);
            return -1;
        }
        for (i = 0; i < a->n; i++) {
            size_t nlen = path_len;
            char fld[256];
            const char *nm = a->u.object.names[i] ? a->u.object.names[i] : "";
            if (b->u.object.names[i] != nm
                && b->u.object.names[i] && strcmp(nm, b->u.object.names[i]) != 0) {
                print_mismatch(out, section, path, 0, 0, i, 1, b->u.object.names[i], nm,
                               0, 0, native_draws, oracle_draws);
                return -1;
            }
            snprintf(fld, sizeof(fld), ".%s", nm);
            if (path_push(path, path_cap, &nlen, fld) != 0) return -1;
            if (cmp_value(&a->u.object.fields[i], &b->u.object.fields[i], section, path, path_cap,
                          nlen, out, native_draws, oracle_draws) != 0)
                return -1;
            path[path_len] = 0;
        }
        return 0;
    default:
        print_mismatch(out, section, path, 0, 0, 0, 0, "supported", "unknown-kind",
                       0, 0, native_draws, oracle_draws);
        return -1;
    }
}

static int cmp_checkpoint(const tr_tick_checkpoint_t *got, const tr_tick_checkpoint_t *want,
                          FILE *out, uint64_t native_draws, uint64_t oracle_draws)
{
    int sec;
    char path[1024];
    if (got->width != want->width || got->height != want->height) {
        print_mismatch(out, "tiles", "dims", 0, 0, 0, 0, "oracle", "native",
                       0, 0, native_draws, oracle_draws);
        return -1;
    }
    if (want->world_owned) {
        if (!got->world_owned || !got->world.tile_type || !want->world.tile_type) {
            print_mismatch(out, "tiles", "tile_arrays", 0, 0, 0, 0, "oracle", "native",
                           0, 0, native_draws, oracle_draws);
            return -1;
        }
        {
            size_t n = (size_t)got->width * (size_t)got->height;
            if (memcmp(got->world.tile_type, want->world.tile_type, n * sizeof(*got->world.tile_type)) != 0
                || memcmp(got->world.wall_type, want->world.wall_type, n * sizeof(*got->world.wall_type)) != 0
                || memcmp(got->world.liquid, want->world.liquid, n * sizeof(*got->world.liquid)) != 0
                || memcmp(got->world.visibility, want->world.visibility, n) != 0
                || memcmp(got->world.state, want->world.state, n * sizeof(*got->world.state)) != 0) {
                int32_t x, y;
                int32_t wdt = got->width;
                int32_t hgt = got->height;
                print_mismatch(out, "tiles", "tile_arrays", 0, 0, 0, 0, "oracle", "native",
                               0, 0, native_draws, oracle_draws);
                for (x = 0; x < wdt; x++) {
                    for (y = 0; y < hgt; y++) {
                        size_t id = tr_tile_id(&got->world, x, y);
                        if (got->world.tile_type[id] != want->world.tile_type[id]
                            || got->world.wall_type[id] != want->world.wall_type[id]
                            || got->world.liquid[id].amount != want->world.liquid[id].amount
                            || got->world.liquid[id].flags != want->world.liquid[id].flags
                            || got->world.visibility[id] != want->world.visibility[id]
                            || got->world.state[id].frame_x != want->world.state[id].frame_x
                            || got->world.state[id].frame_y != want->world.state[id].frame_y
                            || got->world.state[id].bits != want->world.state[id].bits) {
                            fprintf(stderr,
                                    "tile %d,%d native t=%u w=%u liq=%u lf=%u vis=%u fx=%d fy=%d bits=%08x  oracle t=%u w=%u liq=%u lf=%u vis=%u fx=%d fy=%d bits=%08x\n",
                                    x, y,
                                    (unsigned)got->world.tile_type[id],
                                    (unsigned)got->world.wall_type[id],
                                    (unsigned)got->world.liquid[id].amount,
                                    (unsigned)got->world.liquid[id].flags,
                                    (unsigned)got->world.visibility[id],
                                    (int)got->world.state[id].frame_x,
                                    (int)got->world.state[id].frame_y,
                                    (unsigned)got->world.state[id].bits,
                                    (unsigned)want->world.tile_type[id],
                                    (unsigned)want->world.wall_type[id],
                                    (unsigned)want->world.liquid[id].amount,
                                    (unsigned)want->world.liquid[id].flags,
                                    (unsigned)want->world.visibility[id],
                                    (int)want->world.state[id].frame_x,
                                    (int)want->world.state[id].frame_y,
                                    (unsigned)want->world.state[id].bits);
                            x = wdt;
                            break;
                        }
                    }
                }
                return -1;
            }
        }
    }
    for (sec = 0; sec < TR_TICK_BIN_SECTION_COUNT; sec++) {
        int32_t i;
        const tr_ck_section_t *gs = &got->bin_section[sec];
        const tr_ck_section_t *ws = &want->bin_section[sec];
        if (ws->field_count == 0)
            continue;
        if (gs->field_count == 0) {
            print_mismatch(out, k_bin_names[sec], "<missing>", 0, 0, 0, 0, "oracle", "native",
                           0, 0, native_draws, oracle_draws);
            return -1;
        }
        if (gs->field_count != ws->field_count) {
            print_mismatch(out, k_bin_names[sec], "<count>", 0, 0, 0, 0, "oracle", "native",
                           0, 0, native_draws, oracle_draws);
            return -1;
        }
        for (i = 0; i < gs->field_count; i++) {
            size_t len;
            if (!gs->fields[i].name || !ws->fields[i].name
                || strcmp(gs->fields[i].name, ws->fields[i].name) != 0) {
                print_mismatch(out, k_bin_names[sec], gs->fields[i].name ? gs->fields[i].name : "?",
                               0, 0, i, 1,
                               ws->fields[i].name ? ws->fields[i].name : "?",
                               gs->fields[i].name ? gs->fields[i].name : "?",
                               0, 0, native_draws, oracle_draws);
                return -1;
            }
            snprintf(path, sizeof(path), "%s", gs->fields[i].name);
            len = strlen(path);
            if (cmp_value(&gs->fields[i].value, &ws->fields[i].value, k_bin_names[sec],
                          path, sizeof(path), len, out, native_draws, oracle_draws) != 0)
                return -1;
        }
    }
    return 0;
}

static int collect_draws(const tr_tick_sim_t *sim, side_draw *out, int cap)
{
    int n = 0;
    size_t gi = 0, mi = 0;
    while ((mi < sim->main_rand.call_count || gi < sim->gen_rand.call_count) && n < cap) {
        const tr_rng_call_t *m = (mi < sim->main_rand.call_count) ? &sim->main_draws[mi] : NULL;
        const tr_rng_call_t *g = (gi < sim->gen_rand.call_count) ? &sim->gen_draws[gi] : NULL;
        const tr_rng_call_t *c;
        if (m && g)
            c = (m->seq <= g->seq) ? m : g;
        else
            c = m ? m : g;
        if (c == m) mi++;
        else gi++;
        out[n].arg0 = c->arg0;
        out[n].arg1 = c->arg1;
        out[n].result = c->result_i32;
        out[n].result_bits = c->result_bits;
        snprintf(out[n].stream, sizeof(out[n].stream), "%s", stream_name(c->stream_id));
        snprintf(out[n].method, sizeof(out[n].method), "%s", op_method(c->op));
        n++;
    }
    return n;
}

static int cmp_sidecar(const tr_tick_sim_t *sim, const side_t *side, FILE *out)
{
    side_draw native[TR_TICK_DRAW_CAP];
    int n;
    int i;
    uint64_t nd = sim->main_rand.draw_count + sim->gen_rand.draw_count;
    uint64_t od = (uint64_t)side->draw_count;
    n = collect_draws(sim, native, TR_TICK_DRAW_CAP);
    {
        int lim = n < side->n_draws ? n : side->n_draws;
        for (i = 0; i < lim; i++) {
            const side_draw *a = &native[i];
            const side_draw *e = &side->draws[i];
            if (strcmp(a->stream, e->stream) != 0 || strcmp(a->method, e->method) != 0
                || a->arg0 != e->arg0 || a->arg1 != e->arg1 || a->result != e->result
                || a->result_bits != e->result_bits) {
                char ea[80], aa[80];
                snprintf(ea, sizeof(ea), "%.7s %.15s arg0=%d arg1=%d bits=%016" PRIx64,
                         e->stream, e->method, (int)e->arg0, (int)e->arg1, e->result_bits);
                snprintf(aa, sizeof(aa), "%.7s %.15s arg0=%d arg1=%d bits=%016" PRIx64,
                         a->stream, a->method, (int)a->arg0, (int)a->arg1, a->result_bits);
                print_mismatch(out, "sidecar", "draws", 0, 0, i, 1, ea, aa,
                               i, 1, nd, od);
                {
                    int k;
                    int from = i - 4;
                    if (from < 0) from = 0;
                    for (k = from; k <= i && k < n; k++) {
                        fprintf(stderr, "draw %d native %s %s a0=%d a1=%d r=%d  oracle %s %s a0=%d a1=%d r=%d\n",
                                k, native[k].stream, native[k].method, (int)native[k].arg0,
                                (int)native[k].arg1, (int)native[k].result,
                                side->draws[k].stream, side->draws[k].method,
                                (int)side->draws[k].arg0, (int)side->draws[k].arg1,
                                (int)side->draws[k].result);
                    }
                }
                return -1;
            }
        }
        if (nd != od) {
            char ea[40], aa[40];
            snprintf(ea, sizeof(ea), "%" PRIu64, od);
            snprintf(aa, sizeof(aa), "%" PRIu64, nd);
            print_mismatch(out, "sidecar", "draw_count", 0, 0, 0, 0, ea, aa,
                           0, 1, nd, od);
            return -1;
        }
        if (n != side->n_draws) {
            char ea[40], aa[40];
            snprintf(ea, sizeof(ea), "n=%d", side->n_draws);
            snprintf(aa, sizeof(aa), "n=%d", n);
            print_mismatch(out, "sidecar", "draws", 0, 0, lim, 1, ea, aa,
                           lim, 1, nd, od);
            {
                int k;
                int from = lim - 4;
                if (from < 0) from = 0;
                for (k = from; k < lim; k++) {
                    fprintf(stderr, "draw %d native %s %s a0=%d a1=%d r=%d  oracle %s %s a0=%d a1=%d r=%d\n",
                            k, native[k].stream, native[k].method, (int)native[k].arg0,
                            (int)native[k].arg1, (int)native[k].result,
                            side->draws[k].stream, side->draws[k].method,
                            (int)side->draws[k].arg0, (int)side->draws[k].arg1,
                            (int)side->draws[k].result);
                }
                if (n > lim)
                    fprintf(stderr, "native extra %s %s a0=%d a1=%d r=%d\n",
                            native[lim].stream, native[lim].method, (int)native[lim].arg0,
                            (int)native[lim].arg1, (int)native[lim].result);
                if (side->n_draws > lim)
                    fprintf(stderr, "oracle extra %s %s a0=%d a1=%d r=%d\n",
                            side->draws[lim].stream, side->draws[lim].method,
                            (int)side->draws[lim].arg0, (int)side->draws[lim].arg1,
                            (int)side->draws[lim].result);
            }
            return -1;
        }
    }
    if (sim->main_rand.oracle_digest != side->main_digest
        || sim->gen_rand.oracle_digest != side->gen_digest) {
        char ea[40], aa[40];
        snprintf(ea, sizeof(ea), "%016" PRIx64, side->main_digest);
        snprintf(aa, sizeof(aa), "%016" PRIx64, sim->main_rand.oracle_digest);
        print_mismatch(out, "sidecar", "main.digest", 0, 0, 0, 0, ea, aa,
                       0, 0, nd, od);
        return -1;
    }
    if (tr_rng_state_digest(&sim->main_rand) != side->main_state
        || tr_rng_state_digest(&sim->gen_rand) != side->gen_state) {
        char ea[40], aa[40];
        snprintf(ea, sizeof(ea), "%016" PRIx64, side->main_state);
        snprintf(aa, sizeof(aa), "%016" PRIx64, tr_rng_state_digest(&sim->main_rand));
        print_mismatch(out, "sidecar", "main.state", 0, 0, 0, 0, ea, aa,
                       0, 0, nd, od);
        return -1;
    }
    if (n != side->n_draws) {
        char ea[32], aa[32];
        snprintf(ea, sizeof(ea), "%d", side->n_draws);
        snprintf(aa, sizeof(aa), "%d", n);
        print_mismatch(out, "sidecar", "draw_count", 0, 0, 0, 0, ea, aa,
                       0, 1, nd, od);
        return -1;
    }
    for (i = 0; i < n; i++) {
        const side_draw *a = &native[i];
        const side_draw *e = &side->draws[i];
        if (strcmp(a->stream, e->stream) != 0 || strcmp(a->method, e->method) != 0
            || a->arg0 != e->arg0 || a->arg1 != e->arg1 || a->result != e->result
            || a->result_bits != e->result_bits) {
            char ea[80], aa[80];
            snprintf(ea, sizeof(ea), "%.7s %.15s arg0=%d bits=%016" PRIx64,
                     e->stream, e->method, (int)e->arg0, e->result_bits);
            snprintf(aa, sizeof(aa), "%.7s %.15s arg0=%d bits=%016" PRIx64,
                     a->stream, a->method, (int)a->arg0, a->result_bits);
            print_mismatch(out, "sidecar", "draws", 0, 0, i, 1, ea, aa,
                           i, 1, nd, od);
            return -1;
        }
    }
    return 0;
}

static int join2(char *dst, size_t cap, const char *a, const char *b)
{
    int n = snprintf(dst, cap, "%s/%s", a, b);
    if (n < 0 || (size_t)n >= cap) return -1;
    return 0;
}

static double wall_seconds(void)
{
    struct timespec ts;
    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0) return 0.0;
    return (double)ts.tv_sec + (double)ts.tv_nsec / 1e9;
}

static void digest_copy_table(uint8_t *dst, const uint8_t *src)
{
    memcpy(dst, src, (size_t)TR_CK_SECTION_COUNT * (size_t)TR_CK_DIGEST_LEN);
}

static int cmp_skipped_sections(const tr_tick_checkpoint_t *got,
                                const tr_tick_checkpoint_t *want,
                                tr_ck_arena_t *arena, FILE *out,
                                uint64_t native_draws, uint64_t oracle_draws)
{
    int i;
    for (i = 0; i < TR_TICK_BIN_SECTION_COUNT; i++) {
        int sec_id = i + 2;
        uint8_t digest[TR_CK_DIGEST_LEN];
        char err[256];
        char ea[65], aa[65];
        if (got->bin_section[i].field_count == 0)
            continue;
        if (want->bin_section[i].field_count > 0)
            continue;
        if (tr_tick_section_sha256(&got->bin_section[i], arena, digest, err, sizeof(err)) != TR_CK_OK) {
            fprintf(stderr, "pack %s failed %s\n", k_bin_names[i], err);
            return -1;
        }
        if (memcmp(digest, want->section_digest[sec_id], TR_CK_DIGEST_LEN) != 0) {
            tr_ck_hex32(want->section_digest[sec_id], ea);
            tr_ck_hex32(digest, aa);
            print_mismatch(out, k_bin_names[i], "digest", 0, 0, 0, 0, ea, aa,
                           0, 0, native_draws, oracle_draws);
            return -1;
        }
    }
    return 0;
}

/* A coverage build dumps and resets its counters after each conf of a
 * batch, so each conf's gcda files land under its own GCOV_PREFIX. */
extern void __gcov_dump(void) __attribute__((weak));
extern void __gcov_reset(void) __attribute__((weak));

/* Batch mode keeps the arenas and the sim for the next conf. */
static int g_batch;
static void *g_mem_before;
static void *g_mem_after;
static tr_tick_sim_t *g_sim;

static void accept_free(void *before, void *after, tr_tick_sim_t *sim)
{
    if (g_batch)
        return;
    free(before);
    free(after);
    free(sim);
}

static int accept_main(int argc, char **argv)
{
    accept_cfg cfg;
    const tr_tick_phase_info_t *info = NULL;
    int32_t slot = TR_TICK_SLOT_NONE;
    int rc;
    void *mem_before = NULL;
    void *mem_after = NULL;
    tr_ck_arena_t arena_before;
    tr_ck_arena_t arena_after;
    tr_tick_checkpoint_t ck_before;
    tr_tick_checkpoint_t ck_after;
    tr_tick_sim_t *sim;
    char err[512];
    char before_path[TR_TICK_ACCEPT_PATH];
    char after_path[TR_TICK_ACCEPT_PATH];
    char side_path[TR_TICK_ACCEPT_PATH];
    side_t side;
    uint64_t native_draws;
    const char *phase_print;
    double t0;
    double elapsed;
    uint8_t after_digests[TR_CK_SECTION_COUNT][TR_CK_DIGEST_LEN];

    cfg_init(&cfg);
    rc = parse_args(&cfg, argc, argv, stderr);
    if (rc != TR_TICK_ACCEPT_OK) return rc;

    rc = tr_tick_phase_resolve(cfg.phase, cfg.have_slot ? cfg.slot : TR_TICK_SLOT_NONE,
                               &info, &slot);
    if (rc == TR_TICK_ERR_UNKNOWN_PHASE) {
        fprintf(stderr, "UNKNOWN_PHASE phase=%s\n", cfg.phase);
        return TR_TICK_ACCEPT_FAIL;
    }
    if (rc == TR_TICK_ERR_SLOT) {
        fprintf(stderr, "BAD_SLOT phase=%s\n", cfg.phase);
        return TR_TICK_ACCEPT_FAIL;
    }
    if (rc != TR_TICK_OK) {
        fprintf(stderr, "phase resolve failed rc=%d\n", rc);
        return TR_TICK_ACCEPT_FAIL;
    }
    phase_print = info->registry_name;
    if (info->impl == TR_TICK_PHASE_STUB || info->fn == NULL) {
        if (info->slot_mode == TR_TICK_SLOT_REQUIRED && slot != TR_TICK_SLOT_NONE)
            fprintf(stderr, "UNIMPLEMENTED phase=%s[%d]\n", info->key, (int)slot);
        else
            fprintf(stderr, "UNIMPLEMENTED phase=%s\n", info->registry_name);
        return TR_TICK_ACCEPT_FAIL;
    }

    if (join2(before_path, sizeof(before_path), cfg.fixture, "before") != 0
        || join2(after_path, sizeof(after_path), cfg.fixture, "after") != 0
        || join2(side_path, sizeof(side_path), cfg.fixture, "sidecar.json") != 0) {
        fprintf(stderr, "path too long\n");
        return TR_TICK_ACCEPT_CONFIG;
    }
    if (parse_sidecar(side_path, &side, stderr) != 0) return TR_TICK_ACCEPT_FAIL;

    if (g_batch && g_mem_before) {
        mem_before = g_mem_before;
        mem_after = g_mem_after;
        sim = g_sim;
        tr_tick_sim_free_pools(sim);
        memset(sim, 0, sizeof(*sim));
    } else {
        mem_before = malloc(TR_TICK_ACCEPT_ARENA);
        mem_after = malloc(TR_TICK_ACCEPT_ARENA);
        sim = (tr_tick_sim_t *)calloc(1, sizeof(*sim));
        if (g_batch) {
            g_mem_before = mem_before;
            g_mem_after = mem_after;
            g_sim = sim;
        }
    }
    if (!mem_before || !mem_after || !sim) {
        fprintf(stderr, "out of memory\n");
        accept_free(mem_before, mem_after, sim);
        return TR_TICK_ACCEPT_FAIL;
    }
    tr_ck_arena_init(&arena_before, mem_before, TR_TICK_ACCEPT_ARENA);
    tr_ck_arena_init(&arena_after, mem_after, TR_TICK_ACCEPT_ARENA);
    tr_tick_checkpoint_init(&ck_before);
    tr_tick_checkpoint_init(&ck_after);
    tr_tick_sim_init(sim);
    err[0] = 0;
    t0 = wall_seconds();
    {
        tr_tick_checkpoint_t after_meta;
        uint8_t skip_before[TR_CK_SECTION_COUNT][TR_CK_DIGEST_LEN];
        tr_tick_checkpoint_init(&after_meta);
        rc = tr_tick_checkpoint_load_sections(after_path, &arena_after, &after_meta,
                                              TR_TICK_MASK_BIT(TR_TICK_SEC_IDENTITY),
                                              NULL, err, sizeof(err));
        if (rc != TR_CK_OK) {
            fprintf(stderr, "load after manifest failed rc=%d %s\n", rc, err);
            accept_free(mem_before, mem_after, sim);
            return TR_TICK_ACCEPT_FAIL;
        }
        digest_copy_table(&after_digests[0][0], &after_meta.section_digest[0][0]);
        digest_copy_table(&skip_before[0][0], &after_meta.section_digest[0][0]);
        memset(skip_before[TR_TICK_SEC_IDENTITY], 0, TR_CK_DIGEST_LEN);
        memset(skip_before[TR_TICK_SEC_RANDOM], 0, TR_CK_DIGEST_LEN);
        /* The sim binds world globals for every phase (tick_sim_bind.inc), so
         * that section is loaded even when the phase leaves it unchanged. */
        memset(skip_before[TR_TICK_SEC_WORLD_GLOBALS], 0, TR_CK_DIGEST_LEN);
        /* Collision phases (npc, item, player) read the tile store even when
         * the phase leaves tiles unchanged. */
        memset(skip_before[TR_TICK_SEC_TILES], 0, TR_CK_DIGEST_LEN);
        /* World update also reads Main.player (TELogicSensor.playerBox).
         * SpawnNPC reads Main.player and may leave Main.npc unchanged, so a
         * matching collections digest must not skip the player array.
         * UpdateTime_StartNight reads Player.consumedLifeCrystals for the
         * blood moon roll (Main.cs:56677). */
        /* Player phases read Main.player even when they only write
         * world_globals (UpdateJumpHeight) or leave collections bytes
         * unchanged. SpawnNPC / world also read Main.player.
         * player.SwitchTiles and world.StartHardmode are covered by prefixes. */
        if (strcmp(cfg.phase, "player") == 0
            || strncmp(cfg.phase, "player.", 7) == 0
            || strcmp(cfg.phase, "world") == 0
            || strncmp(cfg.phase, "world.", 6) == 0
            || strcmp(cfg.phase, "spawn_npc") == 0
            || strcmp(cfg.phase, "npc-spawn") == 0
            || strcmp(cfg.phase, "time") == 0
            || strcmp(cfg.phase, "player.GrabItems") == 0
            || strcmp(cfg.phase, "player.UpdateEquips") == 0
            || strcmp(cfg.phase, "player.UpdateArmorSets") == 0
            || strcmp(cfg.phase, "player.Craft") == 0)
            memset(skip_before[TR_TICK_SEC_COLLECTIONS], 0, TR_CK_DIGEST_LEN);
        tr_tick_checkpoint_release(&after_meta);
        tr_ck_arena_reset(&arena_after);
        rc = tr_tick_checkpoint_load_sections(before_path, &arena_before, &ck_before,
                                              TR_TICK_MASK_ALL, &skip_before[0][0], err, sizeof(err));
        if (rc != TR_CK_OK) {
            fprintf(stderr, "load before failed rc=%d %s\n", rc, err);
            accept_free(mem_before, mem_after, sim);
            return TR_TICK_ACCEPT_FAIL;
        }
    }
    {
        uint8_t skip_after[TR_CK_SECTION_COUNT][TR_CK_DIGEST_LEN];
        digest_copy_table(&skip_after[0][0], &ck_before.section_digest[0][0]);
        /* Never decode after collections. After store, pack native collections
         * and compare that digest to the after manifest (canonical encode). */
        memcpy(skip_after[TR_TICK_SEC_COLLECTIONS],
               after_digests[TR_TICK_SEC_COLLECTIONS], TR_CK_DIGEST_LEN);
        if (cfg.inspect)
            memset(skip_after[TR_TICK_SEC_COLLECTIONS], 0, TR_CK_DIGEST_LEN);
        if (strcmp(cfg.phase, "world") == 0
            || strncmp(cfg.phase, "world.", 6) == 0)
            memset(skip_after[TR_TICK_SEC_TILES], 0, TR_CK_DIGEST_LEN);
        rc = tr_tick_checkpoint_load_sections(after_path, &arena_after, &ck_after,
                                              TR_TICK_MASK_ALL, &skip_after[0][0],
                                              err, sizeof(err));
    }
    if (rc != TR_CK_OK) {
        fprintf(stderr, "load after failed rc=%d %s\n", rc, err);
        tr_tick_checkpoint_release(&ck_before);
        accept_free(mem_before, mem_after, sim);
        return TR_TICK_ACCEPT_FAIL;
    }
    rc = tr_tick_sim_load(sim, &ck_before);
    if (rc != TR_TICK_OK) {
        fprintf(stderr, "sim load failed rc=%d %s\n", rc, sim->err);
        tr_tick_checkpoint_release(&ck_before);
        tr_tick_checkpoint_release(&ck_after);
        accept_free(mem_before, mem_after, sim);
        return TR_TICK_ACCEPT_FAIL;
    }
    if (cfg.have_talk_npc && sim->player_count > 0)
        sim->player_talk_npc[0] = cfg.talk_npc;
    if (cfg.have_craft)
        sim->craft_item_id = cfg.craft;
    rc = tr_tick_phase_run(sim, cfg.phase, cfg.have_slot ? cfg.slot : TR_TICK_SLOT_NONE);
    if (rc == TR_TICK_ERR_UNIMPLEMENTED) {
        fprintf(stderr, "UNIMPLEMENTED phase=%s %s\n", cfg.phase, sim->err);
        tr_tick_checkpoint_release(&ck_before);
        tr_tick_checkpoint_release(&ck_after);
        accept_free(mem_before, mem_after, sim);
        return TR_TICK_ACCEPT_FAIL;
    }
    if (rc != TR_TICK_OK) {
        fprintf(stderr, "phase run failed rc=%d %s\n", rc, sim->err);
        tr_tick_checkpoint_release(&ck_before);
        tr_tick_checkpoint_release(&ck_after);
        accept_free(mem_before, mem_after, sim);
        return TR_TICK_ACCEPT_FAIL;
    }
    rc = tr_tick_sim_store(sim, &ck_before);
    if (rc != TR_TICK_OK) {
        fprintf(stderr, "sim store failed rc=%d %s\n", rc, sim->err);
        tr_tick_checkpoint_release(&ck_before);
        tr_tick_checkpoint_release(&ck_after);
        accept_free(mem_before, mem_after, sim);
        return TR_TICK_ACCEPT_FAIL;
    }
    native_draws = sim->main_rand.draw_count + sim->gen_rand.draw_count;
    if (cmp_sidecar(sim, &side, stdout) != 0) {
        tr_tick_checkpoint_release(&ck_before);
        tr_tick_checkpoint_release(&ck_after);
        accept_free(mem_before, mem_after, sim);
        return TR_TICK_ACCEPT_FAIL;
    }
    if (cmp_skipped_sections(&ck_before, &ck_after, &arena_after, stdout,
                             native_draws, (uint64_t)side.draw_count) != 0) {
        tr_tick_checkpoint_release(&ck_before);
        tr_tick_checkpoint_release(&ck_after);
        accept_free(mem_before, mem_after, sim);
        return TR_TICK_ACCEPT_FAIL;
    }
    if (cmp_checkpoint(&ck_before, &ck_after, stdout, native_draws,
                       (uint64_t)side.draw_count) != 0) {
        tr_tick_checkpoint_release(&ck_before);
        tr_tick_checkpoint_release(&ck_after);
        accept_free(mem_before, mem_after, sim);
        return TR_TICK_ACCEPT_FAIL;
    }
    elapsed = wall_seconds() - t0;
    if (info->slot_mode == TR_TICK_SLOT_REQUIRED)
        printf("PASS phase=%s[%d] wall_s=%.4f\n", info->key, (int)slot, elapsed);
    else
        printf("PASS phase=%s wall_s=%.4f\n", phase_print, elapsed);
    tr_tick_checkpoint_release(&ck_before);
    tr_tick_checkpoint_release(&ck_after);
    accept_free(mem_before, mem_after, sim);
    return TR_TICK_ACCEPT_OK;
}

/* --batch LIST: run each conf path in LIST (one per line) in this process,
 * reusing the two checkpoint arenas and the sim (no fresh page faults per
 * conf). Each conf's output sits between "BATCH-BEGIN <conf>" and
 * "BATCH-END <rc> <conf>" on stdout (stderr goes to stdout). */
int main(int argc, char **argv)
{
    FILE *list;
    char line[TR_TICK_ACCEPT_PATH];
    int worst = TR_TICK_ACCEPT_OK;

    if (argc != 3 || strcmp(argv[1], "--batch") != 0)
        return accept_main(argc, argv);
    list = fopen(argv[2], "r");
    if (!list) {
        fprintf(stderr, "cannot open batch list %s\n", argv[2]);
        return TR_TICK_ACCEPT_CONFIG;
    }
    g_batch = 1;
    /* Decoded tiles are reused across confs that share a tiles digest
     * (TICK_TILE_CACHE=0 turns it off). */
    if (!getenv("TICK_TILE_CACHE") || strcmp(getenv("TICK_TILE_CACHE"), "0") != 0)
        tr_tick_checkpoint_set_tile_cache(1);
    dup2(fileno(stdout), fileno(stderr));
    setvbuf(stdout, NULL, _IOLBF, 0);
    setvbuf(stderr, NULL, _IOLBF, 0);
    while (fgets(line, sizeof(line), list)) {
        char *a[3];
        size_t n = strlen(line);
        int rc;
        char *conf = line;
        char *tab;
        while (n > 0 && (line[n - 1] == '\n' || line[n - 1] == '\r'))
            line[--n] = 0;
        if (n == 0)
            continue;
        /* "GCOV_PREFIX<TAB>conf" or just "conf". */
        tab = strchr(line, '\t');
        if (tab) {
            *tab = 0;
            conf = tab + 1;
            if (line[0])
                setenv("GCOV_PREFIX", line, 1);
            else
                unsetenv("GCOV_PREFIX");
        }
        a[0] = argv[0];
        a[1] = (char *)"--conf";
        a[2] = conf;
        printf("BATCH-BEGIN %s\n", conf);
        rc = accept_main(3, a);
        fflush(stderr);
        if (tab && __gcov_dump) {
            __gcov_dump();
            if (__gcov_reset)
                __gcov_reset();
        }
        printf("BATCH-END %d %s\n", rc, conf);
        fflush(stdout);
        if (rc != TR_TICK_ACCEPT_OK)
            worst = rc;
    }
    fclose(list);
    return worst;
}
