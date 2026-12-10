/* tg_util.h: shared helpers for custom-schema C table generators (ports tablegen.py). */
#ifndef LUMINITE_TG_UTIL_H
#define LUMINITE_TG_UTIL_H

#include "jdom.h"
#include <openssl/sha.h>

static char *tg_read_file(const char *path, size_t *out_len)
{
    FILE *f = fopen(path, "rb");
    if (!f) {
        fprintf(stderr, "FAIL tables: cannot open %s: %s\n", path, strerror(errno));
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

static void tg_sha256_hex(const char *buf, size_t len, char out[65])
{
    unsigned char md[SHA256_DIGEST_LENGTH];
    SHA256((const unsigned char *)buf, len, md);
    for (int i = 0; i < SHA256_DIGEST_LENGTH; i++)
        sprintf(out + i * 2, "%02x", md[i]);
    out[64] = 0;
}

static jval_t **tg_load_jsonl(jarena_t *a, const char *path, size_t *out_n, char out_sha[65])
{
    size_t len = 0;
    char *buf = tg_read_file(path, &len);
    if (out_sha) tg_sha256_hex(buf, len, out_sha);
    size_t cap = 1024, n = 0;
    jval_t **rows = malloc(cap * sizeof(jval_t *));
    if (!rows) jdom_die("oom");
    for (char *p = buf; *p; ) {
        char *nl = strchr(p, '\n');
        if (nl) *nl = 0;
        const char *q = j_skip_ws(p);
        if (*q) {
            jval_t *r = j_parse(a, q);
            if (r->type != J_OBJ) jdom_die("expected json object row");
            if (n == cap) {
                cap *= 2;
                rows = realloc(rows, cap * sizeof(jval_t *));
                if (!rows) jdom_die("oom");
            }
            rows[n++] = r;
        }
        if (!nl) break;
        p = nl + 1;
    }
    free(buf);
    *out_n = n;
    return rows;
}

static void tg_check_manifest(jarena_t *a, const char *man_path, const char *name, const char *sha, size_t nrows)
{
    size_t len = 0;
    char *buf = tg_read_file(man_path, &len);
    jval_t *m = j_parse(a, buf);
    free(buf);
    const jval_t *tables = j_obj_get(m, "tables");
    if (!tables) jdom_die("manifest missing tables");
    const jval_t *entry = NULL;
    if (tables->type == J_ARR) {
        for (size_t i = 0; i < tables->u.arr.n; i++) {
            const jval_t *e = tables->u.arr.items[i];
            const jval_t *nm = j_obj_get(e, "name");
            if (nm && nm->type == J_STR && strcmp(nm->u.str.s, name) == 0) {
                entry = e;
                break;
            }
        }
    } else if (tables->type == J_OBJ) {
        entry = j_obj_get(tables, name);
    }
    if (!entry) jdom_die("manifest missing table entry");
    const jval_t *ms = j_obj_get(entry, "sha256");
    const jval_t *mr = j_obj_get(entry, "rows");
    if (!ms || strcmp(ms->u.str.s, sha) != 0) jdom_die("manifest sha256 mismatch");
    if (!mr || (size_t)mr->u.i != nrows) jdom_die("manifest rows mismatch");
}

static void tg_write_if_changed(const char *path, const char *text, size_t len)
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
        fprintf(stderr, "FAIL tables: cannot write %s: %s\n", tmp, strerror(errno));
        exit(1);
    }
    if (len > 0 && fwrite(text, 1, len, f) != len) jdom_die("fwrite");
    if (fclose(f) != 0) jdom_die("fclose");
    if (rename(tmp, path) != 0) jdom_die("rename");
    free(tmp);
}

/* Matches tablegen.py snake(name) exactly. */
static char *tg_snake(const char *name)
{
    size_t n = strlen(name);
    char *t1 = malloc(n * 3 + 8);
    if (!t1) jdom_die("oom");
    size_t w = 0;
    for (size_t i = 0; i < n; i++) {
        char c = name[i];
        if (c == '.') { t1[w++] = '_'; continue; }
        /* ([a-z0-9])([A-Z]) -> \1_\2 */
        if (i > 0 && (islower((unsigned char)name[i - 1]) || isdigit((unsigned char)name[i - 1])) &&
            isupper((unsigned char)c)) {
            t1[w++] = '_';
        } else if (i > 0 && isupper((unsigned char)name[i - 1]) && isupper((unsigned char)c) &&
                   i + 1 < n && islower((unsigned char)name[i + 1])) {
            /* ([A-Z]+)([A-Z][a-z]) -> \1_\2 */
            t1[w++] = '_';
        }
        t1[w++] = c;
    }
    t1[w] = 0;
    char *out = malloc(w + 8);
    if (!out) jdom_die("oom");
    size_t ow = 0;
    for (size_t i = 0; i < w; i++) {
        unsigned char c = (unsigned char)t1[i];
        if (isalnum(c) || c == '_') {
            out[ow++] = (char)tolower(c);
        } else {
            if (ow == 0 || out[ow - 1] != '_') out[ow++] = '_';
        }
    }
    /* Strip leading/trailing '_' */
    size_t start = 0;
    while (start < ow && out[start] == '_') start++;
    while (ow > start && out[ow - 1] == '_') ow--;
    memmove(out, out + start, ow - start);
    ow -= start;
    out[ow] = 0;
    free(t1);
    if (ow == 0) jdom_die("empty snake identifier");
    if (isdigit((unsigned char)out[0])) {
        memmove(out + 2, out, ow + 1);
        out[0] = 'n';
        out[1] = '_';
    }
    return out;
}

static int tg_is_f32(const jval_t *v)
{
    if (!v || v->type != J_OBJ) return 0;
    const jval_t *b = j_obj_get(v, "bits");
    const jval_t *val = j_obj_get(v, "value");
    return b && val && b->type == J_STR && b->u.str.len == 8;
}

static int tg_is_f64(const jval_t *v)
{
    if (!v || v->type != J_OBJ) return 0;
    const jval_t *b = j_obj_get(v, "bits");
    const jval_t *val = j_obj_get(v, "value");
    return b && val && b->type == J_STR && b->u.str.len == 16;
}

static uint32_t tg_parse_f32_bits(const jval_t *v)
{
    if (!tg_is_f32(v)) jdom_die("expected f32 bits object");
    return (uint32_t)strtoul(j_obj_get(v, "bits")->u.str.s, NULL, 16);
}

static uint64_t tg_parse_f64_bits(const jval_t *v)
{
    if (!tg_is_f64(v)) jdom_die("expected f64 bits object");
    return (uint64_t)strtoull(j_obj_get(v, "bits")->u.str.s, NULL, 16);
}

static const char *tg_choose_int_ctype(const int64_t *vals, size_t n)
{
    if (n == 0) return "int32_t";
    int64_t mn = vals[0], mx = vals[0];
    for (size_t i = 1; i < n; i++) {
        if (vals[i] < mn) mn = vals[i];
        if (vals[i] > mx) mx = vals[i];
    }
    if (mn >= 0 && mx <= 255) return "uint8_t";
    if (mn >= -128 && mx <= 127) return "int8_t";
    if (mn >= 0 && mx <= 65535) return "uint16_t";
    if (mn >= -32768 && mx <= 32767) return "int16_t";
    if (mn >= -2147483648LL && mx <= 2147483647LL) return "int32_t";
    jdom_die("integer out of int32_t range");
    return "int32_t";
}

static uint8_t *tg_pack_bits(const uint8_t *flags, size_t n, size_t *out_bytes)
{
    size_t nb = (n + 7) / 8;
    uint8_t *out = calloc(nb ? nb : 1, 1);
    if (!out) jdom_die("oom");
    for (size_t i = 0; i < n; i++) {
        if (flags[i]) out[i >> 3] |= (uint8_t)(1u << (i & 7));
    }
    *out_bytes = nb;
    return out;
}

static void tg_emit_i64_array(FILE *f, const char *name, const char *ctype,
                              const int64_t *vals, size_t n, int per_line, const char *count_expr)
{
    if (count_expr) fprintf(f, "static const %s %s[%s] = {\n", ctype, name, count_expr);
    else fprintf(f, "static const %s %s[] = {\n", ctype, name);
    if (n == 0) { fputs("    0\n};\n", f); return; }
    for (size_t i = 0; i < n; i += (size_t)per_line) {
        fputs("    ", f);
        for (size_t j = 0; j < (size_t)per_line && i + j < n; j++) {
            if (j) fputc(',', f);
            fprintf(f, "%lld", (long long)vals[i + j]);
        }
        fputs(",\n", f);
    }
    fputs("};\n", f);
}

static void tg_emit_u8_array(FILE *f, const char *name, const uint8_t *vals, size_t n,
                             int per_line, const char *count_expr)
{
    if (count_expr) fprintf(f, "static const uint8_t %s[%s] = {\n", name, count_expr);
    else fprintf(f, "static const uint8_t %s[] = {\n", name);
    if (n == 0) { fputs("    0\n};\n", f); return; }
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

static void tg_emit_u32_hex_array(FILE *f, const char *name, const uint32_t *vals, size_t n,
                                  int per_line, const char *count_expr)
{
    if (count_expr) fprintf(f, "static const uint32_t %s[%s] = {\n", name, count_expr);
    else fprintf(f, "static const uint32_t %s[] = {\n", name);
    if (n == 0) { fputs("    0\n};\n", f); return; }
    for (size_t i = 0; i < n; i += (size_t)per_line) {
        fputs("    ", f);
        for (size_t j = 0; j < (size_t)per_line && i + j < n; j++) {
            if (j) fputc(',', f);
            fprintf(f, "0x%08xu", vals[i + j]);
        }
        fputs(",\n", f);
    }
    fputs("};\n", f);
}

static void tg_emit_u64_hex_array(FILE *f, const char *name, const uint64_t *vals, size_t n,
                                  int per_line, const char *count_expr)
{
    if (count_expr) fprintf(f, "static const uint64_t %s[%s] = {\n", name, count_expr);
    else fprintf(f, "static const uint64_t %s[] = {\n", name);
    if (n == 0) { fputs("    0\n};\n", f); return; }
    for (size_t i = 0; i < n; i += (size_t)per_line) {
        fputs("    ", f);
        for (size_t j = 0; j < (size_t)per_line && i + j < n; j++) {
            if (j) fputc(',', f);
            fprintf(f, "UINT64_C(0x%016llx)", (unsigned long long)vals[i + j]);
        }
        fputs(",\n", f);
    }
    fputs("};\n", f);
}

static int tg_cmp_str(const void *a, const void *b)
{
    return strcmp(*(const char *const *)a, *(const char *const *)b);
}

#endif /* LUMINITE_TG_UTIL_H */
