#define _POSIX_C_SOURCE 200809L

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "terraria/asset_meta.h"

#define PATH_CAP 4096
#define LINE_CAP 8192
#define PNG_HEAD 33

typedef struct {
    char manifest[PATH_CAP];
    char assets_root[PATH_CAP];
    char registry[PATH_CAP];
    char output_dir[PATH_CAP];
} conf_t;

typedef struct {
    size_t name_off;
    uint32_t width;
    uint32_t height;
    uint64_t hash;
} item_t;

static const char *g_names;

static void fail(const char *msg, const char *detail)
{
    if (detail)
        fprintf(stderr, "asset_meta_gen: %s: %s\n", msg, detail);
    else
        fprintf(stderr, "asset_meta_gen: %s\n", msg);
}

static int is_abs(const char *path)
{
    return path && path[0] == '/';
}

static int copy_path(char *dst, size_t cap, const char *src)
{
    size_t n;
    if (!src || src[0] == '\0')
        return -1;
    n = strlen(src);
    if (n + 1 > cap)
        return -1;
    memcpy(dst, src, n + 1);
    return 0;
}

static char *trim(char *s)
{
    char *e;
    while (*s == ' ' || *s == '\t')
        s++;
    e = s + strlen(s);
    while (e > s && (e[-1] == ' ' || e[-1] == '\t' || e[-1] == '\r' || e[-1] == '\n')) {
        e--;
        *e = 0;
    }
    return s;
}

static int apply_kv(conf_t *c, const char *key, const char *value)
{
    if (strcmp(key, "manifest") == 0)
        return copy_path(c->manifest, sizeof(c->manifest), value);
    if (strcmp(key, "assets_root") == 0)
        return copy_path(c->assets_root, sizeof(c->assets_root), value);
    if (strcmp(key, "registry") == 0)
        return copy_path(c->registry, sizeof(c->registry), value);
    if (strcmp(key, "output_dir") == 0)
        return copy_path(c->output_dir, sizeof(c->output_dir), value);
    fail("unknown config key", key);
    return -1;
}

static int load_conf_file(conf_t *c, const char *path)
{
    FILE *f;
    char line[PATH_CAP * 2];
    if (!is_abs(path)) {
        fail("path must be absolute", "--conf");
        return -1;
    }
    f = fopen(path, "r");
    if (!f) {
        fail("cannot open --conf", path);
        return -1;
    }
    while (fgets(line, (int)sizeof(line), f)) {
        char *s = trim(line);
        char *eq;
        if (s[0] == 0 || s[0] == '#')
            continue;
        eq = strchr(s, '=');
        if (!eq) {
            fclose(f);
            fail("invalid config line", s);
            return -1;
        }
        *eq = 0;
        if (apply_kv(c, trim(s), trim(eq + 1)) != 0) {
            fclose(f);
            return -1;
        }
    }
    fclose(f);
    return 0;
}

static int parse_args(conf_t *c, int argc, char **argv)
{
    int i;
    const char *conf_path = NULL;
    memset(c, 0, sizeof(*c));
    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--conf") == 0) {
            if (i + 1 >= argc) {
                fail("--conf needs PATH", NULL);
                return -1;
            }
            conf_path = argv[++i];
        } else if (strcmp(argv[i], "--set") == 0) {
            char buf[PATH_CAP * 2];
            char *eq;
            if (i + 1 >= argc) {
                fail("--set needs key=value", NULL);
                return -1;
            }
            if (copy_path(buf, sizeof(buf), argv[++i]) != 0) {
                fail("--set is too long", NULL);
                return -1;
            }
            eq = strchr(buf, '=');
            if (!eq) {
                fail("usage: --set key=value", NULL);
                return -1;
            }
            *eq = 0;
            if (apply_kv(c, buf, eq + 1) != 0)
                return -1;
        } else {
            fail("unknown argument", argv[i]);
            return -1;
        }
    }
    if (conf_path && load_conf_file(c, conf_path) != 0)
        return -1;
    if (!is_abs(c->manifest) || !is_abs(c->assets_root)
        || !is_abs(c->registry) || !is_abs(c->output_dir)) {
        fail("manifest, assets_root, registry, and output_dir must be absolute", NULL);
        return -1;
    }
    return 0;
}

static int mkdir_p(const char *path)
{
    char tmp[PATH_CAP];
    size_t i;
    size_t n = strlen(path);
    if (n == 0 || n >= sizeof(tmp))
        return -1;
    memcpy(tmp, path, n + 1);
    for (i = 1; i < n; i++) {
        if (tmp[i] == '/') {
            tmp[i] = 0;
            if (mkdir(tmp, 0755) != 0 && errno != EEXIST)
                return -1;
            tmp[i] = '/';
        }
    }
    if (mkdir(tmp, 0755) != 0 && errno != EEXIST)
        return -1;
    return 0;
}

static int read_all(const char *path, uint8_t **out, size_t *n)
{
    FILE *f;
    long sz;
    uint8_t *buf;
    f = fopen(path, "rb");
    if (!f)
        return -1;
    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        return -1;
    }
    sz = ftell(f);
    if (sz < 0 || fseek(f, 0, SEEK_SET) != 0) {
        fclose(f);
        return -1;
    }
    buf = (uint8_t *)malloc((size_t)sz + 1u);
    if (!buf) {
        fclose(f);
        return -1;
    }
    if (sz > 0 && fread(buf, 1, (size_t)sz, f) != (size_t)sz) {
        free(buf);
        fclose(f);
        return -1;
    }
    fclose(f);
    buf[sz] = 0;
    *out = buf;
    *n = (size_t)sz;
    return 0;
}

static int write_atomic(const char *path, const uint8_t *data, size_t n)
{
    char tmp[PATH_CAP];
    FILE *f;
    int rc;
    rc = snprintf(tmp, sizeof(tmp), "%s.tmp", path);
    if (rc < 0 || rc >= (int)sizeof(tmp))
        return -1;
    f = fopen(tmp, "wb");
    if (!f)
        return -1;
    if (n > 0 && fwrite(data, 1, n, f) != n) {
        fclose(f);
        remove(tmp);
        return -1;
    }
    if (fclose(f) != 0) {
        remove(tmp);
        return -1;
    }
    if (rename(tmp, path) != 0) {
        remove(tmp);
        return -1;
    }
    return 0;
}

static int json_string(const char *line, const char *key, char *out, size_t cap)
{
    const char *p = line;
    size_t klen = strlen(key);
    while ((p = strchr(p, '"')) != NULL) {
        if (strncmp(p + 1, key, klen) == 0 && p[1 + klen] == '"') {
            const char *q = p + 2 + klen;
            size_t n = 0;
            while (*q == ' ' || *q == '\t')
                q++;
            if (*q != ':') {
                p++;
                continue;
            }
            q++;
            while (*q == ' ' || *q == '\t')
                q++;
            if (*q != '"')
                return -1;
            q++;
            while (q[n] != 0 && q[n] != '"') {
                if (q[n] == '\\')
                    return -1;
                n++;
            }
            if (q[n] != '"')
                return -1;
            if (n + 1 > cap)
                return -1;
            memcpy(out, q, n);
            out[n] = 0;
            return 0;
        }
        p++;
    }
    return -1;
}

static int json_u32(const char *line, const char *key, int *present, uint32_t *out)
{
    const char *p = line;
    size_t klen = strlen(key);
    *present = 0;
    while ((p = strchr(p, '"')) != NULL) {
        if (strncmp(p + 1, key, klen) == 0 && p[1 + klen] == '"') {
            const char *q = p + 2 + klen;
            unsigned long v;
            char *end = NULL;
            while (*q == ' ' || *q == '\t')
                q++;
            if (*q != ':') {
                p++;
                continue;
            }
            q++;
            while (*q == ' ' || *q == '\t')
                q++;
            if (*q < '0' || *q > '9')
                return -1;
            v = strtoul(q, &end, 10);
            if (end == q || v > 0x7ffffffful)
                return -1;
            *present = 1;
            *out = (uint32_t)v;
            return 0;
        }
        p++;
    }
    return 0;
}

static int ends_with_png(const char *name)
{
    size_t n = strlen(name);
    return n >= 4 && memcmp(name + n - 4, ".png", 4) == 0;
}

static int join_path(char *out, size_t cap, const char *root, const char *rel)
{
    size_t nr = strlen(root);
    size_t ns = strlen(rel);
    while (nr > 1 && root[nr - 1] == '/')
        nr--;
    if (nr + 1 + ns + 1 > cap)
        return -1;
    memcpy(out, root, nr);
    out[nr] = '/';
    memcpy(out + nr + 1, rel, ns + 1);
    return 0;
}

static int read_png_size(const char *path, uint32_t *w, uint32_t *h)
{
    FILE *f;
    uint8_t buf[PNG_HEAD];
    size_t n;
    f = fopen(path, "rb");
    if (!f)
        return errno == ENOENT ? TR_ASSET_META_ERR_IO : TR_ASSET_META_ERR_IO;
    n = fread(buf, 1, sizeof(buf), f);
    fclose(f);
    return tr_asset_meta_png_ihdr(buf, n, w, h);
}

static int cmp_name(const void *a, const void *b)
{
    const item_t *ia = (const item_t *)a;
    const item_t *ib = (const item_t *)b;
    return strcmp(g_names + ia->name_off, g_names + ib->name_off);
}

static int cmp_hash_name(const void *a, const void *b)
{
    const item_t *ia = (const item_t *)a;
    const item_t *ib = (const item_t *)b;
    if (ia->hash < ib->hash)
        return -1;
    if (ia->hash > ib->hash)
        return 1;
    return strcmp(g_names + ia->name_off, g_names + ib->name_off);
}

static int grow_items(item_t **items, uint32_t *cap, uint32_t need)
{
    uint32_t ncap = *cap;
    item_t *p;
    if (need <= ncap)
        return 0;
    ncap = ncap == 0 ? 256u : ncap * 2u;
    while (ncap < need) {
        if (ncap > (UINT32_MAX / 2u))
            return -1;
        ncap *= 2u;
    }
    p = (item_t *)realloc(*items, (size_t)ncap * sizeof(item_t));
    if (!p)
        return -1;
    *items = p;
    *cap = ncap;
    return 0;
}

static int grow_names(char **store, size_t *cap, size_t used, size_t add)
{
    size_t ncap = *cap;
    char *p;
    if (add > SIZE_MAX - used)
        return -1;
    if (used + add <= ncap)
        return 0;
    ncap = ncap == 0 ? 4096u : ncap;
    while (ncap < used + add) {
        if (ncap > SIZE_MAX / 2u)
            return -1;
        ncap *= 2u;
    }
    p = (char *)realloc(*store, ncap);
    if (!p)
        return -1;
    *store = p;
    *cap = ncap;
    return 0;
}

int main(int argc, char **argv)
{
    conf_t conf;
    uint8_t *manifest = NULL;
    size_t manifest_n = 0;
    uint8_t *registry = NULL;
    size_t registry_n = 0;
    uint8_t manifest_sha[TR_ASSET_META_HASH_LEN];
    uint8_t content_sha[TR_ASSET_META_HASH_LEN];
    uint8_t bin_sha[TR_ASSET_META_HASH_LEN];
    uint8_t jsonl_sha[TR_ASSET_META_HASH_LEN];
    char hex[65];
    item_t *items = NULL;
    uint32_t item_n = 0;
    uint32_t item_cap = 0;
    char *name_store = NULL;
    size_t name_used = 0;
    size_t name_cap = 0;
    tr_asset_meta_item_t *encoded = NULL;
    uint8_t *bin = NULL;
    size_t bin_len = 0;
    size_t bin_cap = 0;
    char *jsonl = NULL;
    size_t jsonl_len = 0;
    size_t jsonl_cap = 0;
    char bin_path[PATH_CAP];
    char jsonl_path[PATH_CAP];
    char *line;
    char *next;
    uint32_t i;
    int rc;

    if (parse_args(&conf, argc, argv) != 0)
        return 2;

    if (read_all(conf.manifest, &manifest, &manifest_n) != 0) {
        fail("cannot read manifest", conf.manifest);
        return 1;
    }
    if (tr_asset_meta_sha256_file(conf.manifest, manifest_sha) != TR_ASSET_META_OK) {
        fail("cannot hash manifest", conf.manifest);
        free(manifest);
        return 1;
    }
    if (read_all(conf.registry, &registry, &registry_n) != 0) {
        fail("cannot read registry", conf.registry);
        free(manifest);
        return 1;
    }
    rc = tr_asset_meta_parse_content_sha256_json((const char *)registry, registry_n,
                                                 content_sha);
    free(registry);
    registry = NULL;
    if (rc != TR_ASSET_META_OK) {
        fail("registry content_sha256", tr_asset_meta_strerror(rc));
        free(manifest);
        return 1;
    }

    line = (char *)manifest;
    while (line && *line) {
        char output_path[PATH_CAP];
        char file_path[PATH_CAP];
        uint32_t png_w = 0;
        uint32_t png_h = 0;
        uint32_t json_w = 0;
        uint32_t json_h = 0;
        int have_w = 0;
        int have_h = 0;
        size_t nlen;
        char *nl;
        nl = strchr(line, '\n');
        if (nl) {
            *nl = 0;
            next = nl + 1;
        } else {
            next = NULL;
        }
        if (line[0] != 0 && line[strlen(line) - 1] == '\r')
            line[strlen(line) - 1] = 0;
        if (line[0] == 0) {
            line = next;
            continue;
        }
        if (json_string(line, "output_path", output_path, sizeof(output_path)) != 0) {
            fail("manifest row missing output_path", line);
            rc = 1;
            goto done;
        }
        if (!ends_with_png(output_path)) {
            line = next;
            continue;
        }
        if (json_u32(line, "width", &have_w, &json_w) != 0
            || json_u32(line, "height", &have_h, &json_h) != 0) {
            fail("manifest row has invalid width/height", output_path);
            rc = 1;
            goto done;
        }
        if (join_path(file_path, sizeof(file_path), conf.assets_root, output_path) != 0) {
            fail("path join overflow", output_path);
            rc = 1;
            goto done;
        }
        rc = read_png_size(file_path, &png_w, &png_h);
        if (rc != TR_ASSET_META_OK) {
            fail(tr_asset_meta_strerror(rc), file_path);
            rc = 1;
            goto done;
        }
        if ((have_w && json_w != png_w) || (have_h && json_h != png_h)) {
            fail("png header does not match manifest dimensions", output_path);
            rc = 1;
            goto done;
        }
        nlen = strlen(output_path);
        if (grow_items(&items, &item_cap, item_n + 1u) != 0
            || grow_names(&name_store, &name_cap, name_used, nlen + 1u) != 0) {
            fail("out of memory", NULL);
            rc = 1;
            goto done;
        }
        memcpy(name_store + name_used, output_path, nlen + 1u);
        items[item_n].name_off = name_used;
        items[item_n].width = png_w;
        items[item_n].height = png_h;
        items[item_n].hash = tr_asset_meta_name_hash(output_path, nlen);
        name_used += nlen + 1u;
        item_n++;
        line = next;
    }

    if (item_n == 0) {
        fail("no png rows in manifest", conf.manifest);
        rc = 1;
        goto done;
    }

    g_names = name_store;
    qsort(items, item_n, sizeof(items[0]), cmp_name);
    for (i = 1; i < item_n; i++) {
        const char *left = name_store + items[i - 1].name_off;
        const char *right = name_store + items[i].name_off;
        if (strcmp(left, right) == 0) {
            fail("duplicate asset name", right);
            rc = 1;
            goto done;
        }
    }

    jsonl_cap = 64u;
    jsonl = (char *)malloc(jsonl_cap);
    if (!jsonl) {
        fail("out of memory", NULL);
        rc = 1;
        goto done;
    }
    for (i = 0; i < item_n; i++) {
        char row[TR_ASSET_META_NAME_MAX + 96];
        int n = snprintf(row, sizeof(row),
                         "{\"name\":\"%s\",\"width\":%u,\"height\":%u}\n",
                         name_store + items[i].name_off, items[i].width, items[i].height);
        if (n < 0 || n >= (int)sizeof(row)) {
            fail("jsonl row overflow", name_store + items[i].name_off);
            rc = 1;
            goto done;
        }
        if (jsonl_len + (size_t)n + 1u > jsonl_cap) {
            size_t ncap = jsonl_cap;
            char *p;
            while (ncap < jsonl_len + (size_t)n + 1u) {
                if (ncap > SIZE_MAX / 2u) {
                    fail("out of memory", NULL);
                    rc = 1;
                    goto done;
                }
                ncap *= 2u;
            }
            p = (char *)realloc(jsonl, ncap);
            if (!p) {
                fail("out of memory", NULL);
                rc = 1;
                goto done;
            }
            jsonl = p;
            jsonl_cap = ncap;
        }
        memcpy(jsonl + jsonl_len, row, (size_t)n);
        jsonl_len += (size_t)n;
    }
    jsonl[jsonl_len] = 0;

    g_names = name_store;
    qsort(items, item_n, sizeof(items[0]), cmp_hash_name);
    encoded = (tr_asset_meta_item_t *)malloc((size_t)item_n * sizeof(*encoded));
    if (!encoded) {
        fail("out of memory", NULL);
        rc = 1;
        goto done;
    }
    for (i = 0; i < item_n; i++) {
        encoded[i].name = name_store + items[i].name_off;
        encoded[i].width = items[i].width;
        encoded[i].height = items[i].height;
    }
    rc = tr_asset_meta_encoded_size(encoded, item_n, &bin_cap);
    if (rc != TR_ASSET_META_OK) {
        fail("encode size", tr_asset_meta_strerror(rc));
        rc = 1;
        goto done;
    }
    bin = (uint8_t *)malloc(bin_cap);
    if (!bin) {
        fail("out of memory", NULL);
        rc = 1;
        goto done;
    }
    rc = tr_asset_meta_encode(bin, bin_cap, &bin_len, encoded, item_n,
                              manifest_sha, content_sha);
    if (rc != TR_ASSET_META_OK) {
        fail("encode", tr_asset_meta_strerror(rc));
        rc = 1;
        goto done;
    }

    if (mkdir_p(conf.output_dir) != 0) {
        fail("cannot create output_dir", conf.output_dir);
        rc = 1;
        goto done;
    }
    if (join_path(bin_path, sizeof(bin_path), conf.output_dir, "asset_meta.bin") != 0
        || join_path(jsonl_path, sizeof(jsonl_path), conf.output_dir, "asset_meta.jsonl") != 0) {
        fail("output path overflow", conf.output_dir);
        rc = 1;
        goto done;
    }
    if (write_atomic(bin_path, bin, bin_len) != 0) {
        fail("cannot write", bin_path);
        rc = 1;
        goto done;
    }
    if (write_atomic(jsonl_path, (const uint8_t *)jsonl, jsonl_len) != 0) {
        fail("cannot write", jsonl_path);
        rc = 1;
        goto done;
    }

    tr_asset_meta_sha256(bin, bin_len, bin_sha);
    tr_asset_meta_sha256((const uint8_t *)jsonl, jsonl_len, jsonl_sha);
    tr_asset_meta_hex32(bin_sha, hex);
    printf("bin_sha256=%s\n", hex);
    tr_asset_meta_hex32(jsonl_sha, hex);
    printf("jsonl_sha256=%s\n", hex);
    printf("entry_count=%u\n", item_n);
    tr_asset_meta_hex32(manifest_sha, hex);
    printf("manifest_sha256=%s\n", hex);
    tr_asset_meta_hex32(content_sha, hex);
    printf("content_sha256=%s\n", hex);
    rc = 0;

done:
    free(manifest);
    free(items);
    free(name_store);
    free(encoded);
    free(bin);
    free(jsonl);
    return rc;
}
