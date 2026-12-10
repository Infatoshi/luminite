/* jdom.h: lightweight arena-allocated JSON DOM + canonicalizer for C table
 * generators (gentable.c and future TableGen/schema C ports).
 * Preserves object key insertion order and exact integer/string values.
 */
#ifndef LUMINITE_JDOM_H
#define LUMINITE_JDOM_H

#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif

#include <ctype.h>
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef enum {
    J_NULL = 0,
    J_BOOL,
    J_INT,
    J_NUM, /* non-integer JSON number (kept as raw text) */
    J_STR,
    J_ARR,
    J_OBJ
} jtype_t;

typedef struct jval jval_t;

typedef struct {
    char *key;
    jval_t *val;
} jkv_t;

struct jval {
    jtype_t type;
    union {
        int b;
        int64_t i;
        struct { char *s; size_t len; } str; /* also raw text for J_NUM */
        struct { jval_t **items; size_t n; } arr;
        struct { jkv_t *kvs; size_t n; } obj;
    } u;
};

/* Simple bump arena so freeing an entire JSONL dump is O(chunks). */
typedef struct jchunk {
    struct jchunk *next;
    size_t used, cap;
    unsigned char data[];
} jchunk_t;

typedef struct {
    jchunk_t *head;
} jarena_t;

static void jdom_die(const char *msg)
{
    fprintf(stderr, "FAIL gen_table: %s\n", msg);
    exit(1);
}

static void *jarena_alloc(jarena_t *a, size_t n)
{
    n = (n + 7u) & ~7u;
    if (!a->head || a->head->used + n > a->head->cap) {
        size_t cap = n > (1u << 20) ? n : (1u << 20);
        jchunk_t *c = malloc(sizeof(jchunk_t) + cap);
        if (!c) jdom_die("out of memory");
        c->next = a->head;
        c->used = 0;
        c->cap = cap;
        a->head = c;
    }
    void *p = a->head->data + a->head->used;
    a->head->used += n;
    return p;
}

static char *jarena_strndup(jarena_t *a, const char *s, size_t n)
{
    char *d = jarena_alloc(a, n + 1);
    memcpy(d, s, n);
    d[n] = 0;
    return d;
}

static void jarena_free(jarena_t *a)
{
    jchunk_t *c = a->head;
    while (c) {
        jchunk_t *nx = c->next;
        free(c);
        c = nx;
    }
    a->head = NULL;
}

static const char *j_skip_ws(const char *p)
{
    while (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n') p++;
    return p;
}

static unsigned j_hex4(const char *p)
{
    unsigned v = 0;
    for (int i = 0; i < 4; i++) {
        char c = p[i];
        v <<= 4;
        if (c >= '0' && c <= '9') v |= (unsigned)(c - '0');
        else if (c >= 'a' && c <= 'f') v |= (unsigned)(c - 'a' + 10);
        else if (c >= 'A' && c <= 'F') v |= (unsigned)(c - 'A' + 10);
        else jdom_die("invalid \\u escape");
    }
    return v;
}

static size_t j_utf8_encode(unsigned cp, char *out)
{
    if (cp < 0x80) {
        out[0] = (char)cp;
        return 1;
    } else if (cp < 0x800) {
        out[0] = (char)(0xC0 | (cp >> 6));
        out[1] = (char)(0x80 | (cp & 0x3F));
        return 2;
    } else if (cp < 0x10000) {
        out[0] = (char)(0xE0 | (cp >> 12));
        out[1] = (char)(0x80 | ((cp >> 6) & 0x3F));
        out[2] = (char)(0x80 | (cp & 0x3F));
        return 3;
    } else {
        out[0] = (char)(0xF0 | (cp >> 18));
        out[1] = (char)(0x80 | ((cp >> 12) & 0x3F));
        out[2] = (char)(0x80 | ((cp >> 6) & 0x3F));
        out[3] = (char)(0x80 | (cp & 0x3F));
        return 4;
    }
}

static const char *j_parse_str_raw(jarena_t *a, const char *p, char **out, size_t *out_len)
{
    if (*p != '"') jdom_die("expected string");
    p++;
    size_t cap = 64, len = 0;
    char *tmp = malloc(cap);
    if (!tmp) jdom_die("oom");
    while (*p && *p != '"') {
        if (len + 8 >= cap) {
            cap *= 2;
            tmp = realloc(tmp, cap);
            if (!tmp) jdom_die("oom");
        }
        unsigned char c = (unsigned char)*p++;
        if (c == '\\') {
            char e = *p++;
            switch (e) {
                case '"': case '\\': case '/': tmp[len++] = e; break;
                case 'b': tmp[len++] = '\b'; break;
                case 'f': tmp[len++] = '\f'; break;
                case 'n': tmp[len++] = '\n'; break;
                case 'r': tmp[len++] = '\r'; break;
                case 't': tmp[len++] = '\t'; break;
                case 'u': {
                    unsigned cp = j_hex4(p);
                    p += 4;
                    if (cp >= 0xD800 && cp <= 0xDBFF && p[0] == '\\' && p[1] == 'u') {
                        unsigned lo = j_hex4(p + 2);
                        if (lo >= 0xDC00 && lo <= 0xDFFF) {
                            p += 6;
                            cp = 0x10000 + (((cp - 0xD800) << 10) | (lo - 0xDC00));
                        }
                    }
                    len += j_utf8_encode(cp, tmp + len);
                    break;
                }
                default: jdom_die("bad json escape");
            }
        } else {
            tmp[len++] = (char)c;
        }
    }
    if (*p != '"') jdom_die("unterminated string");
    *out = jarena_strndup(a, tmp, len);
    if (out_len) *out_len = len;
    free(tmp);
    return p + 1;
}

static const char *j_parse_val(jarena_t *a, const char *p, jval_t **out);

static const char *j_parse_val(jarena_t *a, const char *p, jval_t **out)
{
    p = j_skip_ws(p);
    jval_t *v = jarena_alloc(a, sizeof(jval_t));
    memset(v, 0, sizeof(*v));
    if (*p == 'n' && strncmp(p, "null", 4) == 0) {
        v->type = J_NULL;
        *out = v;
        return p + 4;
    }
    if (*p == 't' && strncmp(p, "true", 4) == 0) {
        v->type = J_BOOL;
        v->u.b = 1;
        *out = v;
        return p + 4;
    }
    if (*p == 'f' && strncmp(p, "false", 5) == 0) {
        v->type = J_BOOL;
        v->u.b = 0;
        *out = v;
        return p + 5;
    }
    if (*p == '"') {
        v->type = J_STR;
        p = j_parse_str_raw(a, p, &v->u.str.s, &v->u.str.len);
        *out = v;
        return p;
    }
    if (*p == '[') {
        v->type = J_ARR;
        p = j_skip_ws(p + 1);
        size_t cap = 0, n = 0;
        jval_t **items = NULL;
        if (*p != ']') {
            for (;;) {
                jval_t *el = NULL;
                p = j_parse_val(a, p, &el);
                if (n == cap) {
                    cap = cap ? cap * 2 : 8;
                    items = realloc(items, cap * sizeof(*items));
                    if (!items) jdom_die("oom");
                }
                items[n++] = el;
                p = j_skip_ws(p);
                if (*p == ',') { p++; continue; }
                if (*p == ']') break;
                jdom_die("expected , or ] in array");
            }
        }
        if (n > 0) {
            v->u.arr.items = jarena_alloc(a, n * sizeof(jval_t *));
            memcpy(v->u.arr.items, items, n * sizeof(jval_t *));
        }
        v->u.arr.n = n;
        free(items);
        *out = v;
        return p + 1;
    }
    if (*p == '{') {
        v->type = J_OBJ;
        p = j_skip_ws(p + 1);
        size_t cap = 0, n = 0;
        jkv_t *kvs = NULL;
        if (*p != '}') {
            for (;;) {
                p = j_skip_ws(p);
                char *k = NULL;
                p = j_parse_str_raw(a, p, &k, NULL);
                p = j_skip_ws(p);
                if (*p != ':') jdom_die("expected : in object");
                jval_t *fv = NULL;
                p = j_parse_val(a, p + 1, &fv);
                if (n == cap) {
                    cap = cap ? cap * 2 : 8;
                    kvs = realloc(kvs, cap * sizeof(*kvs));
                    if (!kvs) jdom_die("oom");
                }
                kvs[n].key = k;
                kvs[n].val = fv;
                n++;
                p = j_skip_ws(p);
                if (*p == ',') { p++; continue; }
                if (*p == '}') break;
                jdom_die("expected , or } in object");
            }
        }
        if (n > 0) {
            v->u.obj.kvs = jarena_alloc(a, n * sizeof(jkv_t));
            memcpy(v->u.obj.kvs, kvs, n * sizeof(jkv_t));
        }
        v->u.obj.n = n;
        free(kvs);
        *out = v;
        return p + 1;
    }
    if (*p == '-' || isdigit((unsigned char)*p)) {
        const char *s = p;
        if (*p == '-') p++;
        while (isdigit((unsigned char)*p)) p++;
        int is_float = 0;
        if (*p == '.') {
            is_float = 1;
            p++;
            while (isdigit((unsigned char)*p)) p++;
        }
        if (*p == 'e' || *p == 'E') {
            is_float = 1;
            p++;
            if (*p == '+' || *p == '-') p++;
            while (isdigit((unsigned char)*p)) p++;
        }
        size_t len = (size_t)(p - s);
        if (is_float) {
            v->type = J_NUM;
            v->u.str.s = jarena_strndup(a, s, len);
            v->u.str.len = len;
        } else {
            v->type = J_INT;
            char tmp[64];
            if (len >= sizeof(tmp)) jdom_die("integer too long");
            memcpy(tmp, s, len);
            tmp[len] = 0;
            char *ep = NULL;
            errno = 0;
            v->u.i = strtoll(tmp, &ep, 10);
            if (errno || ep != tmp + len) jdom_die("bad integer");
        }
        *out = v;
        return p;
    }
    jdom_die("unexpected json token");
    return NULL;
}

static jval_t *j_parse(jarena_t *a, const char *text)
{
    jval_t *v = NULL;
    const char *p = j_parse_val(a, text, &v);
    p = j_skip_ws(p);
    if (*p != 0) jdom_die("trailing json characters");
    return v;
}

static jval_t *j_obj_get(const jval_t *o, const char *key)
{
    if (!o || o->type != J_OBJ) return NULL;
    for (size_t i = 0; i < o->u.obj.n; i++) {
        if (strcmp(o->u.obj.kvs[i].key, key) == 0)
            return o->u.obj.kvs[i].val;
    }
    return NULL;
}

#endif /* LUMINITE_JDOM_H */
