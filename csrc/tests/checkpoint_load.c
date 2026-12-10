#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "terraria/checkpoint.h"

enum { DEFAULT_ARENA = 768 * 1024 * 1024 };

typedef struct {
    char manifest[4096];
    size_t arena_bytes;
} load_cfg;

static void die(const char *msg)
{
    fprintf(stderr, "%s\n", msg);
    exit(1);
}

static int starts_with(const char *s, const char *p)
{
    size_t n = strlen(p);
    return strncmp(s, p, n) == 0;
}

static void set_key(load_cfg *cfg, const char *key, const char *value)
{
    if (strcmp(key, "manifest") == 0) {
        if (strlen(value) >= sizeof(cfg->manifest)) die("manifest path too long");
        memcpy(cfg->manifest, value, strlen(value) + 1);
        return;
    }
    if (strcmp(key, "arena_bytes") == 0) {
        char *end = NULL;
        unsigned long v = strtoul(value, &end, 10);
        if (!end || *end || v < 1024ul) die("arena_bytes must be an integer >= 1024");
        cfg->arena_bytes = (size_t)v;
        return;
    }
    fprintf(stderr, "unknown config key '%s'\n", key);
    exit(1);
}

static void parse_conf_file(load_cfg *cfg, const char *path)
{
    FILE *f = fopen(path, "r");
    char line[8192];
    int lineno = 0;
    if (!f) {
        fprintf(stderr, "cannot open conf %s\n", path);
        exit(1);
    }
    while (fgets(line, (int)sizeof(line), f)) {
        char *eq;
        char *key;
        char *val;
        char *end;
        size_t n = strlen(line);
        lineno++;
        if (n && line[n - 1] == '\n') line[--n] = 0;
        if (n && line[n - 1] == '\r') line[--n] = 0;
        key = line;
        while (*key == ' ' || *key == '\t') key++;
        if (*key == 0 || *key == '#') continue;
        eq = strchr(key, '=');
        if (!eq) {
            fprintf(stderr, "config line %d is missing '='\n", lineno);
            exit(1);
        }
        *eq = 0;
        val = eq + 1;
        end = key + strlen(key);
        while (end > key && (end[-1] == ' ' || end[-1] == '\t')) {
            end[-1] = 0;
            end--;
        }
        while (*val == ' ' || *val == '\t') val++;
        end = val + strlen(val);
        while (end > val && (end[-1] == ' ' || end[-1] == '\t')) {
            end[-1] = 0;
            end--;
        }
        if (*key == 0) {
            fprintf(stderr, "config line %d has an empty key\n", lineno);
            exit(1);
        }
        set_key(cfg, key, val);
    }
    fclose(f);
}

static void parse_args(int argc, char **argv, load_cfg *cfg)
{
    int i;
    memset(cfg, 0, sizeof(*cfg));
    cfg->arena_bytes = (size_t)DEFAULT_ARENA;
    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--conf") == 0) {
            if (i + 1 >= argc) die("--conf needs a path");
            parse_conf_file(cfg, argv[++i]);
            continue;
        }
        if (starts_with(argv[i], "--set")) {
            const char *spec = argv[i] + 5;
            char buf[8192];
            char *eq;
            if (*spec == 0) {
                if (i + 1 >= argc) die("--set needs key=value");
                spec = argv[++i];
            } else if (*spec == '=') {
                spec++;
            }
            if (strlen(spec) >= sizeof(buf)) die("--set value too long");
            memcpy(buf, spec, strlen(spec) + 1);
            eq = strchr(buf, '=');
            if (!eq) die("--set needs key=value");
            *eq = 0;
            set_key(cfg, buf, eq + 1);
            continue;
        }
        fprintf(stderr, "unknown argument '%s'\n", argv[i]);
        exit(1);
    }
    if (cfg->manifest[0] == 0) die("manifest is required");
}

int main(int argc, char **argv)
{
    load_cfg cfg;
    tr_ck_arena_t arena;
    tr_checkpoint_t ck;
    char err[512];
    void *mem;
    int rc;
    int i;

    parse_args(argc, argv, &cfg);
    mem = malloc(cfg.arena_bytes);
    if (!mem) die("arena malloc failed");
    if (tr_ck_arena_init(&arena, mem, cfg.arena_bytes) != TR_CK_OK)
        die("arena init failed");
    rc = tr_checkpoint_load(cfg.manifest, &arena, &ck, err, sizeof(err));
    if (rc != TR_CK_OK) {
        fprintf(stderr, "checkpoint load failed (%s): %s\n", tr_ck_strerror(rc), err);
        free(mem);
        return 1;
    }
    printf("{\n");
    printf("  \"schema_version\": %d,\n", (int)ck.schema_version);
    printf("  \"schema_sha256\": \"%s\",\n", ck.schema_sha256);
    printf("  \"boundary\": %d,\n", (int)ck.boundary);
    printf("  \"operation\": \"%s\",\n", ck.operation);
    printf("  \"width\": %d,\n", (int)ck.width);
    printf("  \"height\": %d,\n", (int)ck.height);
    printf("  \"chunk_count\": %d,\n", (int)ck.chunk_count);
    printf("  \"fields_decoded\": %d,\n", (int)ck.field_count);
    printf("  \"values_decoded\": %zu,\n", ck.value_count);
    printf("  \"root\": \"%s\",\n", ck.root_hex);
    printf("  \"digests\": {\n");
    for (i = 0; i < TR_CK_SECTION_COUNT; i++) {
        printf("    \"%s\": \"%s\"%s\n",
               tr_ck_section_name(i), ck.section_hex[i],
               i + 1 == TR_CK_SECTION_COUNT ? "" : ",");
    }
    printf("  },\n");
    printf("  \"match\": true\n");
    printf("}\n");
    tr_checkpoint_release(&ck);
    free(mem);
    return 0;
}
