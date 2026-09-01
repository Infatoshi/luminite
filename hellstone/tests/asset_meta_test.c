#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>

#include "terraria/asset_meta.h"

#define PATH_CAP 4096
#define LINE_CAP 8192
#define ARENA_BYTES ((size_t)8 * 1024 * 1024)

typedef struct {
    char gen[PATH_CAP];
    char manifest[PATH_CAP];
    char assets_root[PATH_CAP];
    char registry[PATH_CAP];
    char output_dir[PATH_CAP];
} conf_t;

static int g_fails;

static void check(int ok, const char *name)
{
    if (!ok) {
        fprintf(stderr, "FAIL %s\n", name);
        g_fails++;
    }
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
    if (strcmp(key, "gen") == 0)
        return copy_path(c->gen, sizeof(c->gen), value);
    if (strcmp(key, "manifest") == 0)
        return copy_path(c->manifest, sizeof(c->manifest), value);
    if (strcmp(key, "assets_root") == 0)
        return copy_path(c->assets_root, sizeof(c->assets_root), value);
    if (strcmp(key, "registry") == 0)
        return copy_path(c->registry, sizeof(c->registry), value);
    if (strcmp(key, "output_dir") == 0)
        return copy_path(c->output_dir, sizeof(c->output_dir), value);
    fprintf(stderr, "asset_meta_test: unknown config key: %s\n", key);
    return -1;
}

static int load_conf_file(conf_t *c, const char *path)
{
    FILE *f;
    char line[PATH_CAP * 2];
    if (!is_abs(path)) {
        fprintf(stderr, "asset_meta_test: --conf path must be absolute\n");
        return -1;
    }
    f = fopen(path, "r");
    if (!f) {
        fprintf(stderr, "asset_meta_test: cannot open --conf %s\n", path);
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
            if (i + 1 >= argc)
                return -1;
            conf_path = argv[++i];
        } else if (strcmp(argv[i], "--set") == 0) {
            char buf[PATH_CAP * 2];
            char *eq;
            if (i + 1 >= argc)
                return -1;
            if (copy_path(buf, sizeof(buf), argv[++i]) != 0)
                return -1;
            eq = strchr(buf, '=');
            if (!eq)
                return -1;
            *eq = 0;
            if (apply_kv(c, buf, eq + 1) != 0)
                return -1;
        } else {
            fprintf(stderr, "usage: %s [--conf PATH] [--set key=value]\n", argv[0]);
            return -1;
        }
    }
    if (conf_path && load_conf_file(c, conf_path) != 0)
        return -1;
    if (!is_abs(c->gen) || !is_abs(c->manifest) || !is_abs(c->assets_root)
        || !is_abs(c->registry) || !is_abs(c->output_dir)) {
        fprintf(stderr, "asset_meta_test: gen, manifest, assets_root, registry, output_dir must be absolute\n");
        return -1;
    }
    return 0;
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

static int ends_with_png(const char *name)
{
    size_t n = strlen(name);
    return n >= 4 && memcmp(name + n - 4, ".png", 4) == 0;
}

static int count_png_rows(const char *manifest, uint32_t *out)
{
    FILE *f;
    char line[LINE_CAP];
    uint32_t n = 0;
    f = fopen(manifest, "r");
    if (!f)
        return -1;
    while (fgets(line, (int)sizeof(line), f)) {
        char path[PATH_CAP];
        size_t ln = strlen(line);
        if (ln == (size_t)LINE_CAP - 1u && line[ln - 1] != '\n') {
            fclose(f);
            return -1;
        }
        if (json_string(line, "output_path", path, sizeof(path)) != 0) {
            fclose(f);
            return -1;
        }
        if (ends_with_png(path))
            n++;
    }
    fclose(f);
    *out = n;
    return 0;
}

static int run_gen(const conf_t *c)
{
    pid_t pid;
    int status;
    char man[PATH_CAP + 16];
    char root[PATH_CAP + 16];
    char reg[PATH_CAP + 16];
    char out[PATH_CAP + 16];
    char *argv[10];
    if (snprintf(man, sizeof(man), "manifest=%s", c->manifest) >= (int)sizeof(man))
        return -1;
    if (snprintf(root, sizeof(root), "assets_root=%s", c->assets_root) >= (int)sizeof(root))
        return -1;
    if (snprintf(reg, sizeof(reg), "registry=%s", c->registry) >= (int)sizeof(reg))
        return -1;
    if (snprintf(out, sizeof(out), "output_dir=%s", c->output_dir) >= (int)sizeof(out))
        return -1;
    argv[0] = (char *)c->gen;
    argv[1] = "--set";
    argv[2] = man;
    argv[3] = "--set";
    argv[4] = root;
    argv[5] = "--set";
    argv[6] = reg;
    argv[7] = "--set";
    argv[8] = out;
    argv[9] = NULL;
    pid = fork();
    if (pid < 0)
        return -1;
    if (pid == 0) {
        execv(c->gen, argv);
        _exit(127);
    }
    if (waitpid(pid, &status, 0) != pid)
        return -1;
    if (!WIFEXITED(status) || WEXITSTATUS(status) != 0)
        return -1;
    return 0;
}

static int png_dims(const char *root, const char *rel, uint32_t *w, uint32_t *h)
{
    char path[PATH_CAP];
    FILE *f;
    uint8_t buf[33];
    size_t n;
    if (join_path(path, sizeof(path), root, rel) != 0)
        return -1;
    f = fopen(path, "rb");
    if (!f)
        return -1;
    n = fread(buf, 1, sizeof(buf), f);
    fclose(f);
    return tr_asset_meta_png_ihdr(buf, n, w, h) == TR_ASSET_META_OK ? 0 : -1;
}

static int check_known(const tr_asset_meta_t *table, const char *root, const char *name)
{
    uint32_t tw = 0;
    uint32_t th = 0;
    uint32_t pw = 0;
    uint32_t ph = 0;
    int rc = tr_asset_meta_find(table, name, &tw, &th);
    if (rc != TR_ASSET_META_OK) {
        fprintf(stderr, "FAIL lookup %s rc=%d\n", name, rc);
        return 0;
    }
    if (tw == 0 || th == 0) {
        fprintf(stderr, "FAIL %s zero dimension %u x %u\n", name, tw, th);
        return 0;
    }
    if (png_dims(root, name, &pw, &ph) != 0 || pw != tw || ph != th) {
        fprintf(stderr, "FAIL %s table %u x %u png %u x %u\n", name, tw, th, pw, ph);
        return 0;
    }
    return 1;
}

int main(int argc, char **argv)
{
    conf_t conf;
    uint8_t manifest_sha[TR_ASSET_META_HASH_LEN];
    uint8_t content_sha[TR_ASSET_META_HASH_LEN];
    uint8_t wrong_sha[TR_ASSET_META_HASH_LEN];
    uint8_t *registry = NULL;
    size_t registry_n = 0;
    uint8_t *bin1 = NULL;
    uint8_t *jsonl1 = NULL;
    uint8_t *bin2 = NULL;
    uint8_t *jsonl2 = NULL;
    size_t bin1_n = 0;
    size_t jsonl1_n = 0;
    size_t bin2_n = 0;
    size_t jsonl2_n = 0;
    uint32_t png_rows = 0;
    uint32_t missing_w = 1;
    uint32_t missing_h = 1;
    char bin_path[PATH_CAP];
    char jsonl_path[PATH_CAP];
    void *arena_mem = NULL;
    tr_asset_meta_arena_t arena;
    tr_asset_meta_t table;
    int rc;

    if (parse_args(&conf, argc, argv) != 0)
        return 2;

    check(count_png_rows(conf.manifest, &png_rows) == 0, "count png rows");
    check(png_rows > 0, "png row count nonzero");
    check(tr_asset_meta_sha256_file(conf.manifest, manifest_sha) == TR_ASSET_META_OK,
          "hash manifest");
    check(read_all(conf.registry, &registry, &registry_n) == 0, "read registry");
    if (registry) {
        check(tr_asset_meta_parse_content_sha256_json((const char *)registry, registry_n,
                                                      content_sha) == TR_ASSET_META_OK,
              "parse content_sha256");
    }

    check(join_path(bin_path, sizeof(bin_path), conf.output_dir, "asset_meta.bin") == 0,
          "bin path");
    check(join_path(jsonl_path, sizeof(jsonl_path), conf.output_dir, "asset_meta.jsonl") == 0,
          "jsonl path");

    check(run_gen(&conf) == 0, "generator run 1");
    check(read_all(bin_path, &bin1, &bin1_n) == 0, "read bin run 1");
    check(read_all(jsonl_path, &jsonl1, &jsonl1_n) == 0, "read jsonl run 1");

    check(run_gen(&conf) == 0, "generator run 2");
    check(read_all(bin_path, &bin2, &bin2_n) == 0, "read bin run 2");
    check(read_all(jsonl_path, &jsonl2, &jsonl2_n) == 0, "read jsonl run 2");

    check(bin1 && bin2 && bin1_n == bin2_n && bin1_n > 0
          && memcmp(bin1, bin2, bin1_n) == 0,
          "two generator runs identical bin");
    check(jsonl1 && jsonl2 && jsonl1_n == jsonl2_n && jsonl1_n > 0
          && memcmp(jsonl1, jsonl2, jsonl1_n) == 0,
          "two generator runs identical jsonl");

    arena_mem = malloc(ARENA_BYTES);
    check(arena_mem != NULL, "arena malloc");
    if (arena_mem) {
        check(tr_asset_meta_arena_init(&arena, arena_mem, ARENA_BYTES) == TR_ASSET_META_OK,
              "arena init");
        rc = tr_asset_meta_load_path(&table, &arena, bin_path, manifest_sha, content_sha);
        check(rc == TR_ASSET_META_OK, "load table");
        if (rc == TR_ASSET_META_OK) {
            check(table.entry_count == png_rows, "entry_count equals png rows");
            check(memcmp(table.manifest_sha256, manifest_sha, TR_ASSET_META_HASH_LEN) == 0,
                  "header manifest sha256");
            check(memcmp(table.content_sha256, content_sha, TR_ASSET_META_HASH_LEN) == 0,
                  "header content sha256");
            check(check_known(&table, conf.assets_root, "Images/NPC_1.png"),
                  "Images/NPC_1.png");
            check(check_known(&table, conf.assets_root, "Images/Item_1.png"),
                  "Images/Item_1.png");
            check(check_known(&table, conf.assets_root, "Images/Projectile_1.png"),
                  "Images/Projectile_1.png");
            check(check_known(&table, conf.assets_root, "Images/Tiles_0.png"),
                  "Images/Tiles_0.png");
            check(check_known(&table, conf.assets_root, "Images/Wall_1.png"),
                  "Images/Wall_1.png");
            check(tr_asset_meta_find(&table, "Images/does_not_exist.png",
                                     &missing_w, &missing_h) == TR_ASSET_META_ERR_MISSING,
                  "missing name fails");
            check(missing_w == 1 && missing_h == 1, "missing lookup does not write dims");
        }
        memcpy(wrong_sha, content_sha, TR_ASSET_META_HASH_LEN);
        wrong_sha[0] = (uint8_t)(wrong_sha[0] ^ 0x01u);
        tr_asset_meta_arena_reset(&arena);
        check(tr_asset_meta_load_path(&table, &arena, bin_path, manifest_sha, wrong_sha)
              == TR_ASSET_META_ERR_HASH,
              "wrong content_sha256 rejected");
        tr_asset_meta_arena_reset(&arena);
        check(tr_asset_meta_load_path(&table, &arena, bin_path, wrong_sha, content_sha)
              == TR_ASSET_META_ERR_HASH,
              "wrong manifest_sha256 rejected");
    }

    free(registry);
    free(bin1);
    free(jsonl1);
    free(bin2);
    free(jsonl2);
    free(arena_mem);

    if (g_fails) {
        fprintf(stderr, "asset_meta_test: %d failure(s)\n", g_fails);
        return 1;
    }
    printf("PASS asset_meta_test entry_count=%u\n", png_rows);
    return 0;
}
