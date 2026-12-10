#define _POSIX_C_SOURCE 200809L

#include "worldgen_accept.h"

#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "terraria/worldgen_driver.h"

enum {
    TR_WG_ACCEPT_SIDECAR_SCHEMA = 1
};

static void fail_config(FILE *err, const char *message, const char *detail)
{
    if (!err)
        return;
    if (detail)
        fprintf(err, "config error: %s: %s\n", message, detail);
    else
        fprintf(err, "config error: %s\n", message);
}

static char *trim_left(char *text)
{
    while (*text == ' ' || *text == '\t')
        text++;
    return text;
}

static void trim_right(char *text)
{
    size_t length = strlen(text);
    while (length > 0 && (text[length - 1] == ' ' || text[length - 1] == '\t'
                           || text[length - 1] == '\r' || text[length - 1] == '\n'))
        text[--length] = '\0';
}

static int is_abs_path(const char *path)
{
    return path != NULL && path[0] == '/';
}

static int parse_i32(const char *value, int32_t *out)
{
    char *end = NULL;
    long parsed;
    if (!value || value[0] == '\0')
        return -1;
    errno = 0;
    parsed = strtol(value, &end, 10);
    if (errno == ERANGE || end == value || *end != '\0')
        return -1;
    if (parsed < (long)INT32_MIN || parsed > (long)INT32_MAX)
        return -1;
    *out = (int32_t)parsed;
    return 0;
}

static int is_lower_hex(char c)
{
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f');
}

static int parse_sha256_hex(const char *value)
{
    size_t i;
    if (!value)
        return -1;
    if (strlen(value) != (size_t)TR_WG_ACCEPT_SHA256_LEN)
        return -1;
    for (i = 0; i < (size_t)TR_WG_ACCEPT_SHA256_LEN; i++) {
        if (!is_lower_hex(value[i]))
            return -1;
    }
    return 0;
}

static int parse_hex64(const char *s, size_t n, uint64_t *out)
{
    size_t i;
    uint64_t v = 0;
    if (!s || n != (size_t)TR_WG_ACCEPT_HEX64_LEN)
        return -1;
    for (i = 0; i < n; i++) {
        char c = s[i];
        uint64_t d;
        if (c >= '0' && c <= '9')
            d = (uint64_t)(c - '0');
        else if (c >= 'a' && c <= 'f')
            d = (uint64_t)(c - 'a' + 10);
        else
            return -1;
        v = (v << 4) | d;
    }
    *out = v;
    return 0;
}

static int fixture_index(const char *key)
{
    static const char prefix[] = "fixture.boundary_";
    size_t prefix_len = sizeof(prefix) - 1;
    int32_t index;
    if (strncmp(key, prefix, prefix_len) != 0)
        return -1;
    if (parse_i32(key + prefix_len, &index) != 0)
        return -1;
    if (index < 0 || index >= TR_WG_ACCEPT_BOUNDARIES)
        return -1;
    return (int)index;
}

static int mark_once(unsigned *seen, unsigned *override_seen, int is_override,
                     FILE *err, const char *key)
{
    if (is_override) {
        if (*override_seen)
            return (fail_config(err, "duplicate key", key), TR_WG_ACCEPT_CONFIG);
        *override_seen = 1u;
        *seen = 1u;
        return TR_WG_ACCEPT_OK;
    }
    if (*seen)
        return (fail_config(err, "duplicate key", key), TR_WG_ACCEPT_CONFIG);
    *seen = 1u;
    return TR_WG_ACCEPT_OK;
}

static int copy_abs_path(char *dst, size_t cap, const char *value, FILE *err,
                         const char *key, const char *rel_msg)
{
    size_t length;
    if (!is_abs_path(value))
        return (fail_config(err, rel_msg, key), TR_WG_ACCEPT_CONFIG);
    length = strlen(value);
    if (length == 0 || length >= cap)
        return (fail_config(err, "path is too long", key), TR_WG_ACCEPT_CONFIG);
    memcpy(dst, value, length + 1);
    return TR_WG_ACCEPT_OK;
}

static int fixture_exists(const char *path)
{
    struct stat st;
    char manifest[TR_WG_ACCEPT_PATH_CAP + 32];
    int n;
    if (stat(path, &st) != 0)
        return 0;
    if (S_ISREG(st.st_mode))
        return 1;
    if (!S_ISDIR(st.st_mode))
        return 0;
    n = snprintf(manifest, sizeof(manifest), "%s/manifest.json", path);
    if (n < 0 || (size_t)n >= sizeof(manifest))
        return 0;
    return stat(manifest, &st) == 0 && S_ISREG(st.st_mode);
}

static int regular_file_exists(const char *path)
{
    struct stat st;
    if (!path || stat(path, &st) != 0)
        return 0;
    return S_ISREG(st.st_mode);
}

static int require_supported_range(int32_t start, int32_t end, FILE *err)
{
    int32_t id;
    for (id = start; id < end; id++) {
        if (!tr_worldgen_pass_supported(id)) {
            char detail[32];
            (void)snprintf(detail, sizeof(detail), "%d", (int)id);
            fail_config(err, "unsupported pass", detail);
            return TR_WG_ACCEPT_CONFIG;
        }
    }
    return TR_WG_ACCEPT_OK;
}

/* Largest [0, end) of supported passes with end <= start. Stops before a hole. */
static int32_t proven_prefix_end(int32_t start)
{
    int32_t id;
    for (id = 0; id < start; id++) {
        if (!tr_worldgen_pass_supported(id))
            return id;
    }
    return start;
}

static int is_single_pass(const tr_wg_accept_config_t *config)
{
    return config != NULL && config->have_start && config->have_end
        && config->end == config->start + 1;
}

void tr_wg_accept_config_init(tr_wg_accept_config_t *config)
{
    if (!config)
        return;
    memset(config, 0, sizeof(*config));
    config->diff_radius = 8;
    config->diff_max_samples = 64;
}

static int set_sha256_key(char *dst, unsigned *seen, unsigned *override_seen,
                          const char *key, const char *value, int is_override,
                          FILE *err)
{
    if (mark_once(seen, override_seen, is_override, err, key) != TR_WG_ACCEPT_OK)
        return TR_WG_ACCEPT_CONFIG;
    if (parse_sha256_hex(value) != 0)
        return (fail_config(err, "malformed sha256", key), TR_WG_ACCEPT_CONFIG);
    memcpy(dst, value, (size_t)TR_WG_ACCEPT_SHA256_LEN + 1);
    return TR_WG_ACCEPT_OK;
}

int tr_wg_accept_set_key(tr_wg_accept_config_t *config, const char *key,
                         const char *value, int is_override, FILE *err)
{
    int index;
    size_t length;
    int32_t parsed;
    if (!config || !key)
        return (fail_config(err, "empty key or value", NULL), TR_WG_ACCEPT_CONFIG);
    if (!value || value[0] == '\0')
        return (fail_config(err, "empty key or value", key), TR_WG_ACCEPT_CONFIG);

    if (strcmp(key, "pass.start") == 0) {
        if (mark_once(&config->start_seen, &config->start_override, is_override,
                      err, key) != TR_WG_ACCEPT_OK)
            return TR_WG_ACCEPT_CONFIG;
        if (parse_i32(value, &parsed) != 0)
            return (fail_config(err, "integer required", key), TR_WG_ACCEPT_CONFIG);
        if (config->have_id && config->start != parsed)
            return (fail_config(err, "pass.start conflicts with pass.id", key),
                    TR_WG_ACCEPT_CONFIG);
        config->start = parsed;
        config->have_start = 1;
        return TR_WG_ACCEPT_OK;
    }
    if (strcmp(key, "pass.end") == 0) {
        if (mark_once(&config->end_seen, &config->end_override, is_override,
                      err, key) != TR_WG_ACCEPT_OK)
            return TR_WG_ACCEPT_CONFIG;
        if (parse_i32(value, &parsed) != 0)
            return (fail_config(err, "integer required", key), TR_WG_ACCEPT_CONFIG);
        if (config->have_id && config->end != parsed)
            return (fail_config(err, "pass.end conflicts with pass.id", key),
                    TR_WG_ACCEPT_CONFIG);
        config->end = parsed;
        config->have_end = 1;
        return TR_WG_ACCEPT_OK;
    }
    if (strcmp(key, "pass.id") == 0) {
        if (mark_once(&config->id_seen, &config->id_override, is_override,
                      err, key) != TR_WG_ACCEPT_OK)
            return TR_WG_ACCEPT_CONFIG;
        if (parse_i32(value, &parsed) != 0)
            return (fail_config(err, "integer required", key), TR_WG_ACCEPT_CONFIG);
        if (parsed < 0 || parsed >= TR_WG_PASS_COUNT)
            return (fail_config(err, "unsupported pass", value), TR_WG_ACCEPT_CONFIG);
        if (config->have_start && config->start != parsed)
            return (fail_config(err, "pass.id conflicts with pass.start", key),
                    TR_WG_ACCEPT_CONFIG);
        if (config->have_end && config->end != parsed + 1)
            return (fail_config(err, "pass.id conflicts with pass.end", key),
                    TR_WG_ACCEPT_CONFIG);
        config->start = parsed;
        config->end = parsed + 1;
        config->have_id = 1;
        config->have_start = 1;
        config->have_end = 1;
        config->start_seen = 1u;
        config->end_seen = 1u;
        return TR_WG_ACCEPT_OK;
    }
    if (strcmp(key, "oracle.binary_sha256") == 0)
        return set_sha256_key(config->oracle_binary_sha256, &config->binary_seen,
                              &config->binary_override, key, value, is_override,
                              err);
    if (strcmp(key, "oracle.source_sha256") == 0)
        return set_sha256_key(config->oracle_source_sha256, &config->source_seen,
                              &config->source_override, key, value, is_override,
                              err);
    if (strcmp(key, "oracle.schema_sha256") == 0)
        return set_sha256_key(config->oracle_schema_sha256, &config->schema_seen,
                              &config->schema_override, key, value, is_override,
                              err);
    if (strcmp(key, "oracle.rng_sidecar") == 0) {
        if (mark_once(&config->sidecar_seen, &config->sidecar_override, is_override,
                      err, key) != TR_WG_ACCEPT_OK)
            return TR_WG_ACCEPT_CONFIG;
        return copy_abs_path(config->oracle_rng_sidecar,
                             sizeof(config->oracle_rng_sidecar), value, err, key,
                             "path must be absolute");
    }
    if (strcmp(key, "validation.level") == 0) {
        if (mark_once(&config->validation_level_seen,
                      &config->validation_level_override, is_override,
                      err, key) != TR_WG_ACCEPT_OK)
            return TR_WG_ACCEPT_CONFIG;
        if (strcmp(value, "exact") == 0) {
            config->isolated_only = 0;
            return TR_WG_ACCEPT_OK;
        }
        if (strcmp(value, "isolated") == 0) {
            config->isolated_only = 1;
            return TR_WG_ACCEPT_OK;
        }
        return (fail_config(err, "expected exact or isolated", key),
                TR_WG_ACCEPT_CONFIG);
    }
    if (strcmp(key, "diff.center_x") == 0
        || strcmp(key, "diff.center_y") == 0
        || strcmp(key, "diff.radius") == 0
        || strcmp(key, "diff.max_samples") == 0) {
        unsigned *seen;
        unsigned *override_seen;
        int32_t *dst;
        if (strcmp(key, "diff.center_x") == 0) {
            seen = &config->diff_center_x_seen;
            override_seen = &config->diff_center_x_override;
            dst = &config->diff_center_x;
        } else if (strcmp(key, "diff.center_y") == 0) {
            seen = &config->diff_center_y_seen;
            override_seen = &config->diff_center_y_override;
            dst = &config->diff_center_y;
        } else if (strcmp(key, "diff.radius") == 0) {
            seen = &config->diff_radius_seen;
            override_seen = &config->diff_radius_override;
            dst = &config->diff_radius;
        } else {
            seen = &config->diff_max_samples_seen;
            override_seen = &config->diff_max_samples_override;
            dst = &config->diff_max_samples;
        }
        if (mark_once(seen, override_seen, is_override, err, key)
            != TR_WG_ACCEPT_OK)
            return TR_WG_ACCEPT_CONFIG;
        if (parse_i32(value, &parsed) != 0)
            return (fail_config(err, "integer required", key),
                    TR_WG_ACCEPT_CONFIG);
        *dst = parsed;
        return TR_WG_ACCEPT_OK;
    }

    index = fixture_index(key);
    if (index < 0)
        return (fail_config(err, "unknown key", key), TR_WG_ACCEPT_CONFIG);
    if (mark_once(&config->fixture_seen[index], &config->fixture_override[index],
                  is_override, err, key) != TR_WG_ACCEPT_OK)
        return TR_WG_ACCEPT_CONFIG;
    if (!is_abs_path(value))
        return (fail_config(err, "fixture path must be absolute", key),
                TR_WG_ACCEPT_CONFIG);
    length = strlen(value);
    if (length == 0 || length >= TR_WG_ACCEPT_PATH_CAP)
        return (fail_config(err, "fixture path is too long", key),
                TR_WG_ACCEPT_CONFIG);
    memcpy(config->fixture[index], value, length + 1);
    return TR_WG_ACCEPT_OK;
}

static int parse_assignment(tr_wg_accept_config_t *config, char *text,
                            const char *origin, int line_number, int is_override,
                            FILE *err)
{
    char *equals = strchr(text, '=');
    char *key;
    char *value;
    if (!equals) {
        char detail[256];
        (void)snprintf(detail, sizeof(detail), "%s:%d", origin, line_number);
        fail_config(err, "assignment needs '='", detail);
        return TR_WG_ACCEPT_CONFIG;
    }
    *equals = '\0';
    key = trim_left(text);
    trim_right(key);
    value = trim_left(equals + 1);
    trim_right(value);
    if (*key == '\0' || *value == '\0')
        return (fail_config(err, "empty key or value", origin), TR_WG_ACCEPT_CONFIG);
    return tr_wg_accept_set_key(config, key, value, is_override, err);
}

int tr_wg_accept_load_conf(tr_wg_accept_config_t *config, const char *path,
                           FILE *err)
{
    FILE *file;
    char line[8192];
    int line_number = 0;
    if (!config || !path)
        return (fail_config(err, "cannot open --conf", path), TR_WG_ACCEPT_CONFIG);
    if (!is_abs_path(path))
        return (fail_config(err, "path must be absolute", "--conf"),
                TR_WG_ACCEPT_CONFIG);
    file = fopen(path, "r");
    if (!file)
        return (fail_config(err, "cannot open --conf", path), TR_WG_ACCEPT_CONFIG);
    while (fgets(line, (int)sizeof(line), file)) {
        char *text;
        line_number++;
        text = trim_left(line);
        trim_right(text);
        if (*text == '\0' || *text == '#')
            continue;
        if (parse_assignment(config, text, path, line_number, 0, err)
            != TR_WG_ACCEPT_OK) {
            fclose(file);
            return TR_WG_ACCEPT_CONFIG;
        }
    }
    if (ferror(file)) {
        fclose(file);
        fail_config(err, "cannot read --conf", path);
        return TR_WG_ACCEPT_CONFIG;
    }
    fclose(file);
    return TR_WG_ACCEPT_OK;
}

int tr_wg_accept_parse_args(tr_wg_accept_config_t *config, int argc, char **argv,
                            FILE *err)
{
    int i;
    int saw_conf = 0;
    if (!config)
        return (fail_config(err, "--conf PATH is required", NULL), TR_WG_ACCEPT_CONFIG);
    tr_wg_accept_config_init(config);
    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--conf") == 0) {
            if (saw_conf)
                return (fail_config(err, "duplicate --conf", NULL), TR_WG_ACCEPT_CONFIG);
            if (i + 1 >= argc)
                return (fail_config(err, "--conf needs PATH", NULL), TR_WG_ACCEPT_CONFIG);
            saw_conf = 1;
            if (tr_wg_accept_load_conf(config, argv[++i], err) != TR_WG_ACCEPT_OK)
                return TR_WG_ACCEPT_CONFIG;
        } else if (strcmp(argv[i], "--set") == 0) {
            char assignment[8192];
            size_t length;
            if (i + 1 >= argc)
                return (fail_config(err, "--set needs key=value", NULL),
                        TR_WG_ACCEPT_CONFIG);
            length = strlen(argv[++i]);
            if (length >= sizeof(assignment))
                return (fail_config(err, "--set is too long", NULL),
                        TR_WG_ACCEPT_CONFIG);
            memcpy(assignment, argv[i], length + 1);
            if (parse_assignment(config, assignment, "--set", 0, 1, err)
                != TR_WG_ACCEPT_OK)
                return TR_WG_ACCEPT_CONFIG;
        } else if (strncmp(argv[i], "--set=", 6) == 0) {
            char assignment[8192];
            size_t length = strlen(argv[i] + 6);
            if (length >= sizeof(assignment))
                return (fail_config(err, "--set is too long", NULL),
                        TR_WG_ACCEPT_CONFIG);
            memcpy(assignment, argv[i] + 6, length + 1);
            if (parse_assignment(config, assignment, "--set", 0, 1, err)
                != TR_WG_ACCEPT_OK)
                return TR_WG_ACCEPT_CONFIG;
        } else {
            fail_config(err, "unknown argument", argv[i]);
            return TR_WG_ACCEPT_CONFIG;
        }
    }
    if (!saw_conf)
        return (fail_config(err, "--conf PATH is required", NULL), TR_WG_ACCEPT_CONFIG);
    return TR_WG_ACCEPT_OK;
}

static int read_entire_file(const char *path, char **out, size_t *n, FILE *err)
{
    FILE *file;
    long size;
    char *buf;
    size_t got;
    if (!path || !out || !n)
        return (fail_config(err, "missing evidence", path), TR_WG_ACCEPT_CONFIG);
    file = fopen(path, "rb");
    if (!file)
        return (fail_config(err, "missing evidence", path), TR_WG_ACCEPT_CONFIG);
    if (fseek(file, 0, SEEK_END) != 0) {
        fclose(file);
        return (fail_config(err, "cannot read", path), TR_WG_ACCEPT_CONFIG);
    }
    size = ftell(file);
    if (size < 0 || size > 16 * 1024 * 1024) {
        fclose(file);
        return (fail_config(err, "malformed data", path), TR_WG_ACCEPT_CONFIG);
    }
    if (fseek(file, 0, SEEK_SET) != 0) {
        fclose(file);
        return (fail_config(err, "cannot read", path), TR_WG_ACCEPT_CONFIG);
    }
    buf = (char *)malloc((size_t)size + 1u);
    if (!buf) {
        fclose(file);
        return (fail_config(err, "out of memory", path), TR_WG_ACCEPT_CONFIG);
    }
    got = fread(buf, 1, (size_t)size, file);
    fclose(file);
    if (got != (size_t)size) {
        free(buf);
        return (fail_config(err, "cannot read", path), TR_WG_ACCEPT_CONFIG);
    }
    buf[got] = '\0';
    *out = buf;
    *n = got;
    return TR_WG_ACCEPT_OK;
}

static int is_json_space(char c)
{
    return c == ' ' || c == '\t' || c == '\n' || c == '\r';
}

static const char *skip_json_space(const char *p, const char *end)
{
    while (p < end && is_json_space(*p))
        p++;
    return p;
}

static int json_unescape_string(const char *p, const char *end, const char **after,
                                char *out, size_t cap, size_t *out_n)
{
    size_t n = 0;
    if (p >= end || *p != '"')
        return -1;
    p++;
    while (p < end) {
        unsigned char c = (unsigned char)*p++;
        if (c == '"') {
            if (out) {
                if (n >= cap)
                    return -1;
                out[n] = '\0';
            }
            if (out_n)
                *out_n = n;
            *after = p;
            return 0;
        }
        if (c == '\\') {
            if (p >= end)
                return -1;
            c = (unsigned char)*p++;
            if (c == '"' || c == '\\' || c == '/')
                ;
            else if (c == 'n')
                c = '\n';
            else if (c == 't')
                c = '\t';
            else if (c == 'r')
                c = '\r';
            else
                return -1;
        } else if (c < 0x20u) {
            return -1;
        }
        if (out) {
            if (n + 1 >= cap)
                return -1;
            out[n] = (char)c;
        }
        n++;
    }
    return -1;
}

typedef struct {
    const char *p;
    const char *end;
    FILE *err;
    int depth;
} js_cur;

enum {
    JS_DEPTH_MAX = 64,
    JS_KEY_CAP = 96,
    JS_SEEN_CAP = 128
};

static int js_skip_value(js_cur *j);

static void js_fail(js_cur *j, const char *detail)
{
    fail_config(j->err, "malformed data", detail);
}

static void js_skip(js_cur *j)
{
    j->p = skip_json_space(j->p, j->end);
}

static int js_peek(js_cur *j, char c)
{
    js_skip(j);
    return j->p < j->end && *j->p == c;
}

static int js_eat(js_cur *j, char c, const char *what)
{
    js_skip(j);
    if (j->p >= j->end || *j->p != c) {
        js_fail(j, what);
        return TR_WG_ACCEPT_CONFIG;
    }
    j->p++;
    return TR_WG_ACCEPT_OK;
}

static int js_string(js_cur *j, char *out, size_t cap, size_t *n, const char *what)
{
    const char *after;
    js_skip(j);
    if (json_unescape_string(j->p, j->end, &after, out, cap, n) != 0) {
        js_fail(j, what);
        return TR_WG_ACCEPT_CONFIG;
    }
    j->p = after;
    return TR_WG_ACCEPT_OK;
}

static int js_skip_string(js_cur *j)
{
    return js_string(j, NULL, 0, NULL, "string");
}

static int js_skip_word(js_cur *j, const char *word)
{
    size_t n;
    js_skip(j);
    n = strlen(word);
    if ((size_t)(j->end - j->p) < n || memcmp(j->p, word, n) != 0) {
        js_fail(j, word);
        return TR_WG_ACCEPT_CONFIG;
    }
    j->p += n;
    if (j->p < j->end) {
        char c = *j->p;
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')
            || c == '_') {
            js_fail(j, word);
            return TR_WG_ACCEPT_CONFIG;
        }
    }
    return TR_WG_ACCEPT_OK;
}

static int js_skip_number(js_cur *j)
{
    js_skip(j);
    if (j->p < j->end && *j->p == '-')
        j->p++;
    if (j->p >= j->end || *j->p < '0' || *j->p > '9') {
        js_fail(j, "number");
        return TR_WG_ACCEPT_CONFIG;
    }
    if (*j->p == '0') {
        j->p++;
        if (j->p < j->end && *j->p >= '0' && *j->p <= '9') {
            js_fail(j, "number");
            return TR_WG_ACCEPT_CONFIG;
        }
    } else {
        while (j->p < j->end && *j->p >= '0' && *j->p <= '9')
            j->p++;
    }
    if (j->p < j->end && *j->p == '.') {
        j->p++;
        if (j->p >= j->end || *j->p < '0' || *j->p > '9') {
            js_fail(j, "number");
            return TR_WG_ACCEPT_CONFIG;
        }
        while (j->p < j->end && *j->p >= '0' && *j->p <= '9')
            j->p++;
    }
    if (j->p < j->end && (*j->p == 'e' || *j->p == 'E')) {
        j->p++;
        if (j->p < j->end && (*j->p == '+' || *j->p == '-'))
            j->p++;
        if (j->p >= j->end || *j->p < '0' || *j->p > '9') {
            js_fail(j, "number");
            return TR_WG_ACCEPT_CONFIG;
        }
        while (j->p < j->end && *j->p >= '0' && *j->p <= '9')
            j->p++;
    }
    return TR_WG_ACCEPT_OK;
}

static int js_skip_object(js_cur *j)
{
    int first = 1;
    if (j->depth >= JS_DEPTH_MAX) {
        js_fail(j, "json depth");
        return TR_WG_ACCEPT_CONFIG;
    }
    j->depth++;
    if (js_eat(j, '{', "object") != TR_WG_ACCEPT_OK)
        return TR_WG_ACCEPT_CONFIG;
    while (!js_peek(j, '}')) {
        if (!first && js_eat(j, ',', "object comma") != TR_WG_ACCEPT_OK)
            return TR_WG_ACCEPT_CONFIG;
        first = 0;
        if (js_skip_string(j) != TR_WG_ACCEPT_OK)
            return TR_WG_ACCEPT_CONFIG;
        if (js_eat(j, ':', "object colon") != TR_WG_ACCEPT_OK)
            return TR_WG_ACCEPT_CONFIG;
        if (js_skip_value(j) != TR_WG_ACCEPT_OK)
            return TR_WG_ACCEPT_CONFIG;
    }
    j->depth--;
    return js_eat(j, '}', "object close");
}

static int js_skip_array(js_cur *j)
{
    int first = 1;
    if (j->depth >= JS_DEPTH_MAX) {
        js_fail(j, "json depth");
        return TR_WG_ACCEPT_CONFIG;
    }
    j->depth++;
    if (js_eat(j, '[', "array") != TR_WG_ACCEPT_OK)
        return TR_WG_ACCEPT_CONFIG;
    while (!js_peek(j, ']')) {
        if (!first && js_eat(j, ',', "array comma") != TR_WG_ACCEPT_OK)
            return TR_WG_ACCEPT_CONFIG;
        first = 0;
        if (js_skip_value(j) != TR_WG_ACCEPT_OK)
            return TR_WG_ACCEPT_CONFIG;
    }
    j->depth--;
    return js_eat(j, ']', "array close");
}

static int js_skip_value(js_cur *j)
{
    js_skip(j);
    if (j->p >= j->end) {
        js_fail(j, "value");
        return TR_WG_ACCEPT_CONFIG;
    }
    if (*j->p == '"')
        return js_skip_string(j);
    if (*j->p == '{')
        return js_skip_object(j);
    if (*j->p == '[')
        return js_skip_array(j);
    if (*j->p == 't')
        return js_skip_word(j, "true");
    if (*j->p == 'f')
        return js_skip_word(j, "false");
    if (*j->p == 'n')
        return js_skip_word(j, "null");
    if (*j->p == '-' || (*j->p >= '0' && *j->p <= '9'))
        return js_skip_number(j);
    js_fail(j, "value");
    return TR_WG_ACCEPT_CONFIG;
}

static int js_u64(js_cur *j, uint64_t *out, const char *what)
{
    const char *start;
    uint64_t v = 0;
    int digits = 0;
    js_skip(j);
    start = j->p;
    if (j->p < j->end && *j->p == '-') {
        js_fail(j, what);
        return TR_WG_ACCEPT_CONFIG;
    }
    while (j->p < j->end && *j->p >= '0' && *j->p <= '9') {
        uint64_t d = (uint64_t)(*j->p - '0');
        if (v > (UINT64_MAX - d) / 10u) {
            js_fail(j, what);
            return TR_WG_ACCEPT_CONFIG;
        }
        v = v * 10u + d;
        digits++;
        j->p++;
    }
    if (digits == 0 || (digits > 1 && *start == '0')
        || (j->p < j->end && (*j->p == '.' || *j->p == 'e' || *j->p == 'E'))) {
        js_fail(j, what);
        return TR_WG_ACCEPT_CONFIG;
    }
    *out = v;
    return TR_WG_ACCEPT_OK;
}

static int js_i32(js_cur *j, int32_t *out, const char *what)
{
    uint64_t v;
    int neg = 0;
    js_skip(j);
    if (js_peek(j, '-')) {
        neg = 1;
        j->p++;
    }
    if (js_u64(j, &v, what) != TR_WG_ACCEPT_OK)
        return TR_WG_ACCEPT_CONFIG;
    if (neg) {
        if (v > (uint64_t)INT32_MAX + 1u) {
            js_fail(j, what);
            return TR_WG_ACCEPT_CONFIG;
        }
        if (v == (uint64_t)INT32_MAX + 1u)
            *out = INT32_MIN;
        else
            *out = -(int32_t)v;
        return TR_WG_ACCEPT_OK;
    }
    if (v > (uint64_t)INT32_MAX) {
        js_fail(j, what);
        return TR_WG_ACCEPT_CONFIG;
    }
    *out = (int32_t)v;
    return TR_WG_ACCEPT_OK;
}

static int js_hex64_string(js_cur *j, uint64_t *out, const char *what)
{
    char buf[TR_WG_ACCEPT_HEX64_LEN + 1];
    size_t n = 0;
    if (js_string(j, buf, sizeof(buf), &n, what) != TR_WG_ACCEPT_OK)
        return TR_WG_ACCEPT_CONFIG;
    if (parse_hex64(buf, n, out) != 0) {
        js_fail(j, what);
        return TR_WG_ACCEPT_CONFIG;
    }
    return TR_WG_ACCEPT_OK;
}

static int js_sha256_string(js_cur *j, char *out, const char *what)
{
    char buf[TR_WG_ACCEPT_SHA256_LEN + 1];
    size_t n = 0;
    if (js_string(j, buf, sizeof(buf), &n, what) != TR_WG_ACCEPT_OK)
        return TR_WG_ACCEPT_CONFIG;
    if (n != (size_t)TR_WG_ACCEPT_SHA256_LEN || parse_sha256_hex(buf) != 0) {
        js_fail(j, what);
        return TR_WG_ACCEPT_CONFIG;
    }
    memcpy(out, buf, (size_t)TR_WG_ACCEPT_SHA256_LEN + 1u);
    return TR_WG_ACCEPT_OK;
}

static int js_note_key(char seen[][JS_KEY_CAP], int *nseen, const char *key, FILE *err)
{
    int i;
    if (!key || key[0] == '\0')
        return (fail_config(err, "malformed data", "key"), TR_WG_ACCEPT_CONFIG);
    if (*nseen >= JS_SEEN_CAP)
        return (fail_config(err, "malformed data", "too many keys"),
                TR_WG_ACCEPT_CONFIG);
    for (i = 0; i < *nseen; i++) {
        if (strcmp(seen[i], key) == 0)
            return (fail_config(err, "duplicate key", key), TR_WG_ACCEPT_CONFIG);
    }
    if (strlen(key) >= (size_t)JS_KEY_CAP)
        return (fail_config(err, "malformed data", "key"), TR_WG_ACCEPT_CONFIG);
    memcpy(seen[*nseen], key, strlen(key) + 1u);
    (*nseen)++;
    return TR_WG_ACCEPT_OK;
}

static int parse_identity_hash_object(js_cur *j, char *bin, char *src, char *sch)
{
    char seen[JS_SEEN_CAP][JS_KEY_CAP];
    int nseen = 0;
    unsigned got = 0;
    int first = 1;
    if (js_eat(j, '{', "identity object") != TR_WG_ACCEPT_OK)
        return TR_WG_ACCEPT_CONFIG;
    while (!js_peek(j, '}')) {
        char key[JS_KEY_CAP];
        size_t kn = 0;
        if (!first && js_eat(j, ',', "identity comma") != TR_WG_ACCEPT_OK)
            return TR_WG_ACCEPT_CONFIG;
        first = 0;
        if (js_string(j, key, sizeof(key), &kn, "identity key") != TR_WG_ACCEPT_OK)
            return TR_WG_ACCEPT_CONFIG;
        if (js_note_key(seen, &nseen, key, j->err) != TR_WG_ACCEPT_OK)
            return TR_WG_ACCEPT_CONFIG;
        if (js_eat(j, ':', "identity colon") != TR_WG_ACCEPT_OK)
            return TR_WG_ACCEPT_CONFIG;
        if (strcmp(key, "oracle_binary_sha256") == 0) {
            got |= 1u;
            if (js_sha256_string(j, bin, "oracle_binary_sha256") != TR_WG_ACCEPT_OK)
                return TR_WG_ACCEPT_CONFIG;
        } else if (strcmp(key, "oracle_source_sha256") == 0) {
            got |= 2u;
            if (js_sha256_string(j, src, "oracle_source_sha256") != TR_WG_ACCEPT_OK)
                return TR_WG_ACCEPT_CONFIG;
        } else if (strcmp(key, "schema_sha256") == 0) {
            got |= 4u;
            if (js_sha256_string(j, sch, "schema_sha256") != TR_WG_ACCEPT_OK)
                return TR_WG_ACCEPT_CONFIG;
        } else if (js_skip_value(j) != TR_WG_ACCEPT_OK) {
            return TR_WG_ACCEPT_CONFIG;
        }
    }
    if (js_eat(j, '}', "identity close") != TR_WG_ACCEPT_OK)
        return TR_WG_ACCEPT_CONFIG;
    if ((got & 1u) == 0)
        return (fail_config(j->err, "missing evidence", "oracle_binary_sha256"),
                TR_WG_ACCEPT_CONFIG);
    if ((got & 2u) == 0)
        return (fail_config(j->err, "missing evidence", "oracle_source_sha256"),
                TR_WG_ACCEPT_CONFIG);
    if ((got & 4u) == 0)
        return (fail_config(j->err, "missing evidence", "schema_sha256"),
                TR_WG_ACCEPT_CONFIG);
    return TR_WG_ACCEPT_OK;
}

static int finish_json(js_cur *j)
{
    js_skip(j);
    if (j->p != j->end) {
        js_fail(j, "trailing json");
        return TR_WG_ACCEPT_CONFIG;
    }
    return TR_WG_ACCEPT_OK;
}

static int parse_manifest_identity_hashes(js_cur *j, char *bin, char *src, char *sch)
{
    char seen[JS_SEEN_CAP][JS_KEY_CAP];
    int nseen = 0;
    int first = 1;
    int have_identity = 0;
    if (js_eat(j, '{', "manifest object") != TR_WG_ACCEPT_OK)
        return TR_WG_ACCEPT_CONFIG;
    while (!js_peek(j, '}')) {
        char key[JS_KEY_CAP];
        size_t kn = 0;
        if (!first && js_eat(j, ',', "manifest comma") != TR_WG_ACCEPT_OK)
            return TR_WG_ACCEPT_CONFIG;
        first = 0;
        if (js_string(j, key, sizeof(key), &kn, "manifest key") != TR_WG_ACCEPT_OK)
            return TR_WG_ACCEPT_CONFIG;
        if (js_note_key(seen, &nseen, key, j->err) != TR_WG_ACCEPT_OK)
            return TR_WG_ACCEPT_CONFIG;
        if (js_eat(j, ':', "manifest colon") != TR_WG_ACCEPT_OK)
            return TR_WG_ACCEPT_CONFIG;
        if (strcmp(key, "identity") == 0) {
            have_identity = 1;
            if (!js_peek(j, '{')) {
                fail_config(j->err, "malformed data", "identity object");
                return TR_WG_ACCEPT_CONFIG;
            }
            if (parse_identity_hash_object(j, bin, src, sch) != TR_WG_ACCEPT_OK)
                return TR_WG_ACCEPT_CONFIG;
        } else if (strcmp(key, "oracle_binary_sha256") == 0
                   || strcmp(key, "oracle_source_sha256") == 0) {
            fail_config(j->err, "malformed data", "keys outside identity");
            return TR_WG_ACCEPT_CONFIG;
        } else if (js_skip_value(j) != TR_WG_ACCEPT_OK) {
            return TR_WG_ACCEPT_CONFIG;
        }
    }
    if (js_eat(j, '}', "manifest close") != TR_WG_ACCEPT_OK)
        return TR_WG_ACCEPT_CONFIG;
    if (finish_json(j) != TR_WG_ACCEPT_OK)
        return TR_WG_ACCEPT_CONFIG;
    if (!have_identity)
        return (fail_config(j->err, "missing evidence", "identity"),
                TR_WG_ACCEPT_CONFIG);
    return TR_WG_ACCEPT_OK;
}

static int parse_identity_section_hashes(js_cur *j, char *bin, char *src, char *sch)
{
    if (!js_peek(j, '{')) {
        fail_config(j->err, "malformed data", "identity object");
        return TR_WG_ACCEPT_CONFIG;
    }
    if (parse_identity_hash_object(j, bin, src, sch) != TR_WG_ACCEPT_OK)
        return TR_WG_ACCEPT_CONFIG;
    return finish_json(j);
}

static int fixture_paths(const char *path, char *manifest, size_t man_cap,
                         char *identity, size_t id_cap, FILE *err)
{
    struct stat st;
    int n;
    if (!path || stat(path, &st) != 0)
        return (fail_config(err, "missing evidence", path), TR_WG_ACCEPT_CONFIG);
    if (S_ISDIR(st.st_mode)) {
        n = snprintf(manifest, man_cap, "%s/manifest.json", path);
        if (n < 0 || (size_t)n >= man_cap)
            return (fail_config(err, "path is too long", path), TR_WG_ACCEPT_CONFIG);
        n = snprintf(identity, id_cap, "%s/sections/identity.json", path);
        if (n < 0 || (size_t)n >= id_cap)
            return (fail_config(err, "path is too long", path), TR_WG_ACCEPT_CONFIG);
        return TR_WG_ACCEPT_OK;
    }
    if (!S_ISREG(st.st_mode))
        return (fail_config(err, "missing evidence", path), TR_WG_ACCEPT_CONFIG);
    if (strlen(path) >= man_cap)
        return (fail_config(err, "path is too long", path), TR_WG_ACCEPT_CONFIG);
    memcpy(manifest, path, strlen(path) + 1);
    {
        char dir[TR_WG_ACCEPT_PATH_CAP];
        char *slash;
        size_t dlen;
        memcpy(dir, path, strlen(path) + 1);
        slash = strrchr(dir, '/');
        if (!slash)
            return (fail_config(err, "malformed data", path), TR_WG_ACCEPT_CONFIG);
        *slash = '\0';
        dlen = strlen(dir);
        if (dlen >= 9 && strcmp(dir + dlen - 9, "/sections") == 0)
            dir[dlen - 9] = '\0';
        n = snprintf(identity, id_cap, "%s/sections/identity.json", dir);
        if (n < 0 || (size_t)n >= id_cap)
            return (fail_config(err, "path is too long", path), TR_WG_ACCEPT_CONFIG);
    }
    return TR_WG_ACCEPT_OK;
}

static int path_ends_with(const char *path, const char *suffix)
{
    size_t n;
    size_t s;
    if (!path || !suffix)
        return 0;
    n = strlen(path);
    s = strlen(suffix);
    return n >= s && strcmp(path + (n - s), suffix) == 0;
}

static int check_file_identity_hashes(const char *path, const char *binary,
                                      const char *source, const char *schema,
                                      FILE *err)
{
    char *bytes = NULL;
    size_t n = 0;
    char got_bin[TR_WG_ACCEPT_SHA256_LEN + 1];
    char got_src[TR_WG_ACCEPT_SHA256_LEN + 1];
    char got_sch[TR_WG_ACCEPT_SHA256_LEN + 1];
    js_cur j;
    int rc;
    if (!regular_file_exists(path))
        return (fail_config(err, "missing evidence", path), TR_WG_ACCEPT_CONFIG);
    rc = read_entire_file(path, &bytes, &n, err);
    if (rc != TR_WG_ACCEPT_OK)
        return rc;
    memset(got_bin, 0, sizeof(got_bin));
    memset(got_src, 0, sizeof(got_src));
    memset(got_sch, 0, sizeof(got_sch));
    j.p = bytes;
    j.end = bytes + n;
    j.err = err;
    j.depth = 0;
    if (path_ends_with(path, "manifest.json"))
        rc = parse_manifest_identity_hashes(&j, got_bin, got_src, got_sch);
    else
        rc = parse_identity_section_hashes(&j, got_bin, got_src, got_sch);
    free(bytes);
    if (rc != TR_WG_ACCEPT_OK)
        return rc;
    if (strcmp(got_bin, binary) != 0)
        return (fail_config(err, "inconsistent evidence", "oracle_binary_sha256"),
                TR_WG_ACCEPT_CONFIG);
    if (strcmp(got_src, source) != 0)
        return (fail_config(err, "inconsistent evidence", "oracle_source_sha256"),
                TR_WG_ACCEPT_CONFIG);
    if (strcmp(got_sch, schema) != 0)
        return (fail_config(err, "inconsistent evidence", "schema_sha256"),
                TR_WG_ACCEPT_CONFIG);
    return TR_WG_ACCEPT_OK;
}

int tr_wg_accept_check_fixture_identity(const char *fixture_path,
                                        const char *binary_sha256,
                                        const char *source_sha256,
                                        const char *schema_sha256, FILE *err)
{
    char manifest[TR_WG_ACCEPT_PATH_CAP + 32];
    char identity[TR_WG_ACCEPT_PATH_CAP + 32];
    int rc;
    if (!fixture_path || !binary_sha256 || !source_sha256 || !schema_sha256)
        return (fail_config(err, "missing evidence", "identity"), TR_WG_ACCEPT_CONFIG);
    rc = fixture_paths(fixture_path, manifest, sizeof(manifest), identity,
                       sizeof(identity), err);
    if (rc != TR_WG_ACCEPT_OK)
        return rc;
    rc = check_file_identity_hashes(manifest, binary_sha256, source_sha256,
                                    schema_sha256, err);
    if (rc != TR_WG_ACCEPT_OK)
        return rc;
    return check_file_identity_hashes(identity, binary_sha256, source_sha256,
                                      schema_sha256, err);
}

static int parse_sidecar_block(js_cur *j, tr_wg_accept_rng_block_t *block)
{
    unsigned seen = 0;
    if (js_eat(j, '{', "block object") != TR_WG_ACCEPT_OK)
        return TR_WG_ACCEPT_CONFIG;
    while (!js_peek(j, '}')) {
        char key[32];
        size_t kn = 0;
        if (seen != 0 && js_eat(j, ',', "block comma") != TR_WG_ACCEPT_OK)
            return TR_WG_ACCEPT_CONFIG;
        if (js_string(j, key, sizeof(key), &kn, "block key") != TR_WG_ACCEPT_OK)
            return TR_WG_ACCEPT_CONFIG;
        if (js_eat(j, ':', "block colon") != TR_WG_ACCEPT_OK)
            return TR_WG_ACCEPT_CONFIG;
        if (strcmp(key, "calls") == 0) {
            if (seen & 1u) {
                js_fail(j, "duplicate block.calls");
                return TR_WG_ACCEPT_CONFIG;
            }
            seen |= 1u;
            if (js_u64(j, &block->calls, "block.calls") != TR_WG_ACCEPT_OK)
                return TR_WG_ACCEPT_CONFIG;
        } else if (strcmp(key, "digest") == 0) {
            if (seen & 2u) {
                js_fail(j, "duplicate block.digest");
                return TR_WG_ACCEPT_CONFIG;
            }
            seen |= 2u;
            if (js_hex64_string(j, &block->digest, "block.digest") != TR_WG_ACCEPT_OK)
                return TR_WG_ACCEPT_CONFIG;
        } else {
            js_fail(j, "unknown block key");
            return TR_WG_ACCEPT_CONFIG;
        }
    }
    if (seen != 3u) {
        js_fail(j, "missing block field");
        return TR_WG_ACCEPT_CONFIG;
    }
    return js_eat(j, '}', "block close");
}

static int parse_sidecar_blocks(js_cur *j, tr_wg_accept_rng_stream_t *stream)
{
    if (js_eat(j, '[', "blocks array") != TR_WG_ACCEPT_OK)
        return TR_WG_ACCEPT_CONFIG;
    stream->block_count = 0;
    if (js_peek(j, ']'))
        return js_eat(j, ']', "blocks close");
    while (1) {
        if (stream->block_count >= (size_t)TR_WG_ACCEPT_SIDECAR_BLOCK_CAP) {
            fail_config(j->err, "overflow", "sidecar blocks");
            return TR_WG_ACCEPT_CONFIG;
        }
        if (parse_sidecar_block(j, &stream->blocks[stream->block_count])
            != TR_WG_ACCEPT_OK)
            return TR_WG_ACCEPT_CONFIG;
        if (stream->blocks[stream->block_count].calls == 0) {
            js_fail(j, "block.calls");
            return TR_WG_ACCEPT_CONFIG;
        }
        stream->block_count++;
        js_skip(j);
        if (js_peek(j, ']'))
            return js_eat(j, ']', "blocks close");
        if (js_eat(j, ',', "blocks comma") != TR_WG_ACCEPT_OK)
            return TR_WG_ACCEPT_CONFIG;
    }
}

static int parse_sidecar_stream(js_cur *j, tr_wg_accept_rng_stream_t *stream)
{
    unsigned seen = 0;
    memset(stream, 0, sizeof(*stream));
    if (js_eat(j, '{', "stream object") != TR_WG_ACCEPT_OK)
        return TR_WG_ACCEPT_CONFIG;
    while (!js_peek(j, '}')) {
        char key[32];
        size_t kn = 0;
        if (seen != 0 && js_eat(j, ',', "stream comma") != TR_WG_ACCEPT_OK)
            return TR_WG_ACCEPT_CONFIG;
        if (js_string(j, key, sizeof(key), &kn, "stream key") != TR_WG_ACCEPT_OK)
            return TR_WG_ACCEPT_CONFIG;
        if (js_eat(j, ':', "stream colon") != TR_WG_ACCEPT_OK)
            return TR_WG_ACCEPT_CONFIG;
        if (strcmp(key, "calls") == 0) {
            if (seen & 1u) {
                js_fail(j, "duplicate stream.calls");
                return TR_WG_ACCEPT_CONFIG;
            }
            seen |= 1u;
            if (js_u64(j, &stream->calls, "stream.calls") != TR_WG_ACCEPT_OK)
                return TR_WG_ACCEPT_CONFIG;
        } else if (strcmp(key, "draws") == 0) {
            if (seen & 2u) {
                js_fail(j, "duplicate stream.draws");
                return TR_WG_ACCEPT_CONFIG;
            }
            seen |= 2u;
            if (js_u64(j, &stream->draws, "stream.draws") != TR_WG_ACCEPT_OK)
                return TR_WG_ACCEPT_CONFIG;
        } else if (strcmp(key, "digest") == 0) {
            if (seen & 4u) {
                js_fail(j, "duplicate stream.digest");
                return TR_WG_ACCEPT_CONFIG;
            }
            seen |= 4u;
            if (js_hex64_string(j, &stream->digest, "stream.digest") != TR_WG_ACCEPT_OK)
                return TR_WG_ACCEPT_CONFIG;
        } else if (strcmp(key, "state") == 0) {
            if (seen & 8u) {
                js_fail(j, "duplicate stream.state");
                return TR_WG_ACCEPT_CONFIG;
            }
            seen |= 8u;
            if (js_hex64_string(j, &stream->state, "stream.state") != TR_WG_ACCEPT_OK)
                return TR_WG_ACCEPT_CONFIG;
        } else if (strcmp(key, "blocks") == 0) {
            if (seen & 16u) {
                js_fail(j, "duplicate stream.blocks");
                return TR_WG_ACCEPT_CONFIG;
            }
            seen |= 16u;
            if (parse_sidecar_blocks(j, stream) != TR_WG_ACCEPT_OK)
                return TR_WG_ACCEPT_CONFIG;
        } else {
            js_fail(j, "unknown stream key");
            return TR_WG_ACCEPT_CONFIG;
        }
    }
    if (seen != 31u) {
        js_fail(j, "missing stream field");
        return TR_WG_ACCEPT_CONFIG;
    }
    return js_eat(j, '}', "stream close");
}

static int sidecar_blocks_consistent(const tr_wg_accept_rng_stream_t *stream,
                                     FILE *err)
{
    size_t i;
    uint64_t sum = 0;
    const uint64_t block_calls = (uint64_t)TR_WG_ACCEPT_BLOCK_CALLS;
    for (i = 0; i < stream->block_count; i++) {
        uint64_t calls = stream->blocks[i].calls;
        if (calls == 0)
            return (fail_config(err, "malformed data", "block.calls"),
                    TR_WG_ACCEPT_CONFIG);
        if (sum > UINT64_MAX - calls)
            return (fail_config(err, "overflow", "block.calls"), TR_WG_ACCEPT_CONFIG);
        sum += calls;
    }
    for (i = 0; i < stream->block_count; i++) {
        uint64_t calls = stream->blocks[i].calls;
        int last = (i + 1u == stream->block_count);
        if (!last && calls != block_calls)
            return (fail_config(err, "malformed data", "full block.calls"),
                    TR_WG_ACCEPT_CONFIG);
        if (last && calls > block_calls)
            return (fail_config(err, "malformed data", "partial block.calls"),
                    TR_WG_ACCEPT_CONFIG);
    }
    if (sum != stream->calls)
        return (fail_config(err, "inconsistent evidence", "block.calls"),
                TR_WG_ACCEPT_CONFIG);
    if (stream->block_count == 0 && stream->calls != 0)
        return (fail_config(err, "inconsistent evidence", "missing blocks"),
                TR_WG_ACCEPT_CONFIG);
    return TR_WG_ACCEPT_OK;
}

int tr_wg_accept_parse_sidecar_bytes(const char *bytes, size_t n,
                                     tr_wg_accept_sidecar_t *out, FILE *err)
{
    js_cur j;
    unsigned seen = 0;
    if (!bytes || !out)
        return (fail_config(err, "malformed data", "sidecar"), TR_WG_ACCEPT_CONFIG);
    memset(out, 0, sizeof(*out));
    j.p = bytes;
    j.end = bytes + n;
    j.err = err;
    j.depth = 0;
    if (js_eat(&j, '{', "sidecar object") != TR_WG_ACCEPT_OK)
        return TR_WG_ACCEPT_CONFIG;
    while (!js_peek(&j, '}')) {
        char key[32];
        size_t kn = 0;
        if (seen != 0 && js_eat(&j, ',', "sidecar comma") != TR_WG_ACCEPT_OK)
            return TR_WG_ACCEPT_CONFIG;
        if (js_string(&j, key, sizeof(key), &kn, "sidecar key") != TR_WG_ACCEPT_OK)
            return TR_WG_ACCEPT_CONFIG;
        if (js_eat(&j, ':', "sidecar colon") != TR_WG_ACCEPT_OK)
            return TR_WG_ACCEPT_CONFIG;
        if (strcmp(key, "schema_version") == 0) {
            if (seen & 1u) {
                js_fail(&j, "duplicate schema_version");
                return TR_WG_ACCEPT_CONFIG;
            }
            seen |= 1u;
            if (js_i32(&j, &out->schema_version, "schema_version") != TR_WG_ACCEPT_OK)
                return TR_WG_ACCEPT_CONFIG;
        } else if (strcmp(key, "pass_id") == 0) {
            if (seen & 2u) {
                js_fail(&j, "duplicate pass_id");
                return TR_WG_ACCEPT_CONFIG;
            }
            seen |= 2u;
            if (js_i32(&j, &out->pass_id, "pass_id") != TR_WG_ACCEPT_OK)
                return TR_WG_ACCEPT_CONFIG;
        } else if (strcmp(key, "pass_name") == 0) {
            size_t pn = 0;
            if (seen & 4u) {
                js_fail(&j, "duplicate pass_name");
                return TR_WG_ACCEPT_CONFIG;
            }
            seen |= 4u;
            if (js_string(&j, out->pass_name, sizeof(out->pass_name), &pn,
                          "pass_name") != TR_WG_ACCEPT_OK)
                return TR_WG_ACCEPT_CONFIG;
        } else if (strcmp(key, "block_calls") == 0) {
            if (seen & 8u) {
                js_fail(&j, "duplicate block_calls");
                return TR_WG_ACCEPT_CONFIG;
            }
            seen |= 8u;
            if (js_u64(&j, &out->block_calls, "block_calls") != TR_WG_ACCEPT_OK)
                return TR_WG_ACCEPT_CONFIG;
        } else if (strcmp(key, "gen") == 0) {
            if (seen & 16u) {
                js_fail(&j, "duplicate gen");
                return TR_WG_ACCEPT_CONFIG;
            }
            seen |= 16u;
            if (parse_sidecar_stream(&j, &out->gen) != TR_WG_ACCEPT_OK)
                return TR_WG_ACCEPT_CONFIG;
        } else if (strcmp(key, "main") == 0) {
            if (seen & 32u) {
                js_fail(&j, "duplicate main");
                return TR_WG_ACCEPT_CONFIG;
            }
            seen |= 32u;
            if (parse_sidecar_stream(&j, &out->main) != TR_WG_ACCEPT_OK)
                return TR_WG_ACCEPT_CONFIG;
        } else {
            js_fail(&j, "unknown sidecar key");
            return TR_WG_ACCEPT_CONFIG;
        }
    }
    if (seen != 63u) {
        js_fail(&j, "missing sidecar field");
        return TR_WG_ACCEPT_CONFIG;
    }
    if (js_eat(&j, '}', "sidecar close") != TR_WG_ACCEPT_OK)
        return TR_WG_ACCEPT_CONFIG;
    js_skip(&j);
    if (j.p != j.end) {
        js_fail(&j, "trailing sidecar json");
        return TR_WG_ACCEPT_CONFIG;
    }
    if (out->schema_version != TR_WG_ACCEPT_SIDECAR_SCHEMA)
        return (fail_config(err, "malformed data", "schema_version"),
                TR_WG_ACCEPT_CONFIG);
    if (out->block_calls != (uint64_t)TR_WG_ACCEPT_BLOCK_CALLS)
        return (fail_config(err, "malformed data", "block_calls"),
                TR_WG_ACCEPT_CONFIG);
    if (sidecar_blocks_consistent(&out->gen, err) != TR_WG_ACCEPT_OK)
        return TR_WG_ACCEPT_CONFIG;
    if (sidecar_blocks_consistent(&out->main, err) != TR_WG_ACCEPT_OK)
        return TR_WG_ACCEPT_CONFIG;
    return TR_WG_ACCEPT_OK;
}

int tr_wg_accept_parse_sidecar(const char *path, tr_wg_accept_sidecar_t *out,
                               FILE *err)
{
    char *bytes = NULL;
    size_t n = 0;
    int rc;
    if (!regular_file_exists(path))
        return (fail_config(err, "missing evidence", "oracle.rng_sidecar"),
                TR_WG_ACCEPT_CONFIG);
    rc = read_entire_file(path, &bytes, &n, err);
    if (rc != TR_WG_ACCEPT_OK)
        return rc;
    rc = tr_wg_accept_parse_sidecar_bytes(bytes, n, out, err);
    free(bytes);
    return rc;
}

static size_t native_block_count(const tr_rng_stream_t *s)
{
    size_t n;
    if (!s)
        return 0;
    n = s->block_count;
    if (s->current_block_calls != 0)
        n++;
    return n;
}

static int native_block_at(const tr_rng_stream_t *s, size_t i, uint64_t *calls,
                           uint64_t *digest)
{
    if (!s || !calls || !digest)
        return -1;
    if (i < s->block_count) {
        if (!s->blocks)
            return -1;
        *calls = s->blocks[i].calls;
        *digest = s->blocks[i].digest;
        return 0;
    }
    if (i == s->block_count && s->current_block_calls != 0) {
        *calls = s->current_block_calls;
        *digest = s->block_digest;
        return 0;
    }
    return -1;
}

static int fail_mismatch(FILE *err, const char *field, const char *expected,
                         const char *actual)
{
    if (err)
        fprintf(err, "FAIL oracle rng %s expected=%s actual=%s\n", field, expected,
                actual);
    return TR_WG_ACCEPT_FAIL;
}

static int fail_u64_mismatch(FILE *err, const char *field, uint64_t expected,
                             uint64_t actual)
{
    char exp[32];
    char act[32];
    (void)snprintf(exp, sizeof(exp), "%llu", (unsigned long long)expected);
    (void)snprintf(act, sizeof(act), "%llu", (unsigned long long)actual);
    return fail_mismatch(err, field, exp, act);
}

static int fail_hex64_mismatch(FILE *err, const char *field, uint64_t expected,
                               uint64_t actual)
{
    char exp[17];
    char act[17];
    (void)snprintf(exp, sizeof(exp), "%016llx", (unsigned long long)expected);
    (void)snprintf(act, sizeof(act), "%016llx", (unsigned long long)actual);
    return fail_mismatch(err, field, exp, act);
}

static int compare_one_stream(const char *name, const tr_wg_accept_rng_stream_t *want,
                              const tr_rng_stream_t *got, uint64_t block_calls,
                              FILE *err)
{
    size_t native_n;
    size_t i;
    uint64_t state;
    char field[64];
    if (!want || !got)
        return (fail_config(err, "missing evidence", name), TR_WG_ACCEPT_CONFIG);
    if (!got->verify)
        return (fail_config(err, "missing evidence", "native verification"),
                TR_WG_ACCEPT_CONFIG);
    if (got->overflow || got->block_overflow) {
        if (err)
            fprintf(err, "FAIL oracle rng %s overflow\n", name);
        return TR_WG_ACCEPT_FAIL;
    }
    if (got->block_calls != block_calls)
        return fail_u64_mismatch(err, "block_calls", block_calls, got->block_calls);
    if (got->call_count != want->calls) {
        (void)snprintf(field, sizeof(field), "%s.calls", name);
        return fail_u64_mismatch(err, field, want->calls, got->call_count);
    }
    if (got->draw_count != want->draws) {
        (void)snprintf(field, sizeof(field), "%s.draws", name);
        return fail_u64_mismatch(err, field, want->draws, got->draw_count);
    }
    state = tr_rng_state_digest(got);
    native_n = native_block_count(got);
    if (native_n > want->block_count) {
        (void)snprintf(field, sizeof(field), "%s.blocks extra", name);
        return fail_u64_mismatch(err, field, want->block_count, native_n);
    }
    if (native_n < want->block_count) {
        (void)snprintf(field, sizeof(field), "%s.blocks missing", name);
        return fail_u64_mismatch(err, field, want->block_count, native_n);
    }
    for (i = 0; i < want->block_count; i++) {
        uint64_t calls = 0;
        uint64_t digest = 0;
        if (native_block_at(got, i, &calls, &digest) != 0) {
            (void)snprintf(field, sizeof(field), "%s.blocks missing", name);
            return fail_u64_mismatch(err, field, want->block_count, i);
        }
        if (calls != want->blocks[i].calls) {
            (void)snprintf(field, sizeof(field), "%s.block[%zu].calls", name, i);
            return fail_u64_mismatch(err, field, want->blocks[i].calls, calls);
        }
        if (digest != want->blocks[i].digest) {
            size_t k;
            size_t start = i * (size_t)block_calls;
            size_t end = start + 12;

            (void)snprintf(field, sizeof(field), "%s.block[%zu].digest", name, i);
            if (err && got->calls != NULL) {
                if (end > (size_t)got->call_count)
                    end = (size_t)got->call_count;
                for (k = start; k < end; k++) {
                    const tr_rng_call_t *c = &got->calls[k];

                    fprintf(err,
                            "rng call[%zu] site=%u op=%u arg0=%d arg1=%d res=%d\n",
                            k, (unsigned)c->site, (unsigned)c->op,
                            (int)c->arg0, (int)c->arg1, (int)c->result_i32);
                }
            }
            return fail_hex64_mismatch(err, field, want->blocks[i].digest, digest);
        }
    }
    if (got->oracle_digest != want->digest) {
        (void)snprintf(field, sizeof(field), "%s.digest", name);
        return fail_hex64_mismatch(err, field, want->digest, got->oracle_digest);
    }
    if (state != want->state) {
        (void)snprintf(field, sizeof(field), "%s.state", name);
        return fail_hex64_mismatch(err, field, want->state, state);
    }
    return TR_WG_ACCEPT_OK;
}

int tr_wg_accept_compare_sidecar(const tr_wg_accept_sidecar_t *side,
                                 const tr_rng_stream_t *gen,
                                 const tr_rng_stream_t *main, int32_t pass_id,
                                 FILE *err)
{
    int rc;
    if (!side || !gen || !main)
        return (fail_config(err, "missing evidence", "sidecar"), TR_WG_ACCEPT_CONFIG);
    if (side->schema_version != TR_WG_ACCEPT_SIDECAR_SCHEMA)
        return (fail_config(err, "malformed data", "schema_version"),
                TR_WG_ACCEPT_CONFIG);
    if (side->pass_id != pass_id) {
        char exp[32];
        char act[32];
        (void)snprintf(exp, sizeof(exp), "%d", (int)pass_id);
        (void)snprintf(act, sizeof(act), "%d", (int)side->pass_id);
        return fail_mismatch(err, "pass_id", exp, act);
    }
    if (side->block_calls != (uint64_t)TR_WG_ACCEPT_BLOCK_CALLS)
        return (fail_config(err, "malformed data", "block_calls"),
                TR_WG_ACCEPT_CONFIG);
    rc = compare_one_stream("gen", &side->gen, gen, (uint64_t)TR_WG_ACCEPT_BLOCK_CALLS,
                            err);
    if (rc != TR_WG_ACCEPT_OK)
        return rc;
    return compare_one_stream("main", &side->main, main,
                              (uint64_t)TR_WG_ACCEPT_BLOCK_CALLS, err);
}

static int validate_oracle_contract(const tr_wg_accept_config_t *config, FILE *err)
{
    int have_any;
    int have_all;
    int i;
    tr_wg_accept_sidecar_t *side;
    int rc;
    have_any = config->binary_seen || config->source_seen || config->schema_seen
        || config->sidecar_seen;
    have_all = config->binary_seen && config->source_seen && config->schema_seen
        && config->sidecar_seen;
    if (is_single_pass(config)) {
        if (!config->binary_seen)
            return (fail_config(err, "missing evidence", "oracle.binary_sha256"),
                    TR_WG_ACCEPT_CONFIG);
        if (!config->source_seen)
            return (fail_config(err, "missing evidence", "oracle.source_sha256"),
                    TR_WG_ACCEPT_CONFIG);
        if (!config->schema_seen)
            return (fail_config(err, "missing evidence", "oracle.schema_sha256"),
                    TR_WG_ACCEPT_CONFIG);
        if (!config->sidecar_seen)
            return (fail_config(err, "missing evidence", "oracle.rng_sidecar"),
                    TR_WG_ACCEPT_CONFIG);
    } else if (have_any && !have_all) {
        return (fail_config(err, "missing evidence", "oracle identity sidecar set"),
                TR_WG_ACCEPT_CONFIG);
    } else if (have_any) {
        return (fail_config(err, "inconsistent evidence",
                            "oracle.rng_sidecar requires a single pass"),
                TR_WG_ACCEPT_CONFIG);
    } else {
        return TR_WG_ACCEPT_OK;
    }

    for (i = 0; i < TR_WG_ACCEPT_BOUNDARIES; i++) {
        if (config->fixture[i][0] == '\0')
            continue;
        rc = tr_wg_accept_check_fixture_identity(config->fixture[i],
                                                 config->oracle_binary_sha256,
                                                 config->oracle_source_sha256,
                                                 config->oracle_schema_sha256,
                                                 err);
        if (rc != TR_WG_ACCEPT_OK)
            return rc;
    }

    side = (tr_wg_accept_sidecar_t *)calloc(1, sizeof(*side));
    if (!side)
        return (fail_config(err, "out of memory", "sidecar"), TR_WG_ACCEPT_CONFIG);
    rc = tr_wg_accept_parse_sidecar(config->oracle_rng_sidecar, side, err);
    if (rc == TR_WG_ACCEPT_OK && side->pass_id != config->start) {
        fail_config(err, "inconsistent evidence", "pass_id");
        rc = TR_WG_ACCEPT_CONFIG;
    }
    if (rc == TR_WG_ACCEPT_OK
        && side->block_calls != (uint64_t)TR_WG_ACCEPT_BLOCK_CALLS) {
        fail_config(err, "malformed data", "block_calls");
        rc = TR_WG_ACCEPT_CONFIG;
    }
    free(side);
    return rc;
}

int tr_wg_accept_validate(const tr_wg_accept_config_t *config, FILE *err)
{
    int32_t prefix_end;
    int i;
    if (!config)
        return (fail_config(err, "missing evidence", "config"), TR_WG_ACCEPT_CONFIG);
    if (!config->have_start || !config->have_end)
        return (fail_config(err, "pass.start and pass.end or pass.id are required",
                            NULL),
                TR_WG_ACCEPT_CONFIG);
    if (config->start < 0 || config->end > TR_WG_PASS_COUNT
        || config->end <= config->start)
        return (fail_config(err, "unsupported pass range", NULL), TR_WG_ACCEPT_CONFIG);
    if (config->diff_center_x_seen != config->diff_center_y_seen)
        return (fail_config(err, "diff.center_x and diff.center_y are a pair", NULL),
                TR_WG_ACCEPT_CONFIG);
    if (config->diff_radius < 0 || config->diff_radius > 256)
        return (fail_config(err, "diff.radius range is 0..256", NULL),
                TR_WG_ACCEPT_CONFIG);
    if (config->diff_max_samples < 1 || config->diff_max_samples > 4096)
        return (fail_config(err, "diff.max_samples range is 1..4096", NULL),
                TR_WG_ACCEPT_CONFIG);

    if (require_supported_range(config->start, config->end, err) != TR_WG_ACCEPT_OK)
        return TR_WG_ACCEPT_CONFIG;
    prefix_end = proven_prefix_end(config->start);

    if (config->fixture[config->start][0] == '\0')
        return (fail_config(err, "missing fixture", "isolated input"),
                TR_WG_ACCEPT_CONFIG);
    if (config->fixture[config->end][0] == '\0')
        return (fail_config(err, "missing fixture", "isolated output"),
                TR_WG_ACCEPT_CONFIG);
    if (!config->isolated_only) {
        if (config->start > 0 && config->fixture[0][0] == '\0')
            return (fail_config(err, "missing fixture", "prefix input"),
                    TR_WG_ACCEPT_CONFIG);
        if (prefix_end != 0 && prefix_end != config->start
            && config->fixture[prefix_end][0] == '\0') {
            int synthesized = 0;
            if (config->fixture[0][0] != '\0') {
                const char *slash = strrchr(config->fixture[0], '/');
                if (slash != NULL) {
                    char synth[TR_WG_ACCEPT_PATH_CAP];
                    int n = snprintf(synth, sizeof(synth), "%.*s/b%03d",
                                     (int)(slash - config->fixture[0]),
                                     config->fixture[0], (int)prefix_end);
                    if (n > 0 && (size_t)n < sizeof(synth) && fixture_exists(synth)) {
                        (void)snprintf(((tr_wg_accept_config_t *)config)->fixture[prefix_end],
                                       sizeof(config->fixture[prefix_end]), "%s", synth);
                        synthesized = 1;
                    }
                }
            }
            if (!synthesized)
                return (fail_config(err, "missing fixture", "prefix output"),
                        TR_WG_ACCEPT_CONFIG);
        }
    }

    for (i = 0; i < TR_WG_ACCEPT_BOUNDARIES; i++) {
        char key[40];
        if (config->fixture[i][0] == '\0')
            continue;
        (void)snprintf(key, sizeof(key), "fixture.boundary_%d", i);
        if (!is_abs_path(config->fixture[i]))
            return (fail_config(err, "fixture path must be absolute", key),
                    TR_WG_ACCEPT_CONFIG);
        if (!fixture_exists(config->fixture[i]))
            return (fail_config(err, "missing evidence", key), TR_WG_ACCEPT_CONFIG);
    }

    if (!tr_worldgen_loader_present()) {
        (void)tr_worldgen_pass_table(NULL);
        if (!tr_worldgen_loader_present())
            return (fail_config(err, "missing evidence", "checkpoint loader"),
                    TR_WG_ACCEPT_CONFIG);
    }
    return validate_oracle_contract(config, err);
}

static void print_native_rng(FILE *out, const char *label, const tr_worldgen_sim_t *sim)
{
    if (!out || !sim)
        return;
    fprintf(out,
            "%s native_rng gen_draws=%llu main_draws=%llu gen_state=%016llx "
            "main_state=%016llx\n",
            label, (unsigned long long)sim->gen_rand.draw_count,
            (unsigned long long)sim->main_rand.draw_count,
            (unsigned long long)tr_rng_state_digest(&sim->gen_rand),
            (unsigned long long)tr_rng_state_digest(&sim->main_rand));
}

static int run_named(const char *in_path, int32_t start, int32_t end,
                     const char *out_path, const char *name,
                     const tr_wg_accept_sidecar_t *sidecar, FILE *out, FILE *err)
{
    tr_worldgen_identity_t id;
    tr_worldgen_sim_t sim;
    tr_rng_block_t *gen_blocks = NULL;
    tr_rng_block_t *main_blocks = NULL;
    int rc;
    tr_worldgen_identity_default(&id);
    rc = tr_worldgen_sim_init(&sim, &id);
    if (rc != TR_WG_OK) {
        if (err)
            fprintf(err, "FAIL %s init %d\n", name, rc);
        return TR_WG_ACCEPT_FAIL;
    }
    rc = tr_worldgen_load_boundary(&sim, in_path);
    if (rc == TR_WG_ERR_NO_LOADER) {
        fail_config(err, "missing evidence", "checkpoint loader");
        tr_worldgen_sim_free(&sim);
        return TR_WG_ACCEPT_CONFIG;
    }
    if (rc != TR_WG_OK) {
        if (err)
            fprintf(err, "FAIL %s load rc=%d\n", name, rc);
        tr_worldgen_sim_free(&sim);
        return TR_WG_ACCEPT_FAIL;
    }
    /* Site-free verify uses a null call buffer and capacity zero. sim.verify
     * stays false so run_range cannot restore the 1048576-call site buffer. */
    sim.verify = false;
    (void)tr_rng_stream_set_verify(&sim.gen_rand, NULL, 0);
    (void)tr_rng_stream_set_verify(&sim.main_rand, NULL, 0);
    if (sidecar) {
        gen_blocks = (tr_rng_block_t *)calloc((size_t)TR_WG_ACCEPT_SIDECAR_BLOCK_CAP,
                                              sizeof(*gen_blocks));
        main_blocks = (tr_rng_block_t *)calloc((size_t)TR_WG_ACCEPT_SIDECAR_BLOCK_CAP,
                                               sizeof(*main_blocks));
        if (!gen_blocks || !main_blocks) {
            fail_config(err, "out of memory", "rng blocks");
            free(gen_blocks);
            free(main_blocks);
            tr_worldgen_sim_free(&sim);
            return TR_WG_ACCEPT_CONFIG;
        }
        if (tr_rng_stream_set_blocks(&sim.gen_rand, gen_blocks,
                                     (size_t)TR_WG_ACCEPT_SIDECAR_BLOCK_CAP,
                                     (uint64_t)TR_WG_ACCEPT_BLOCK_CALLS) != 0
            || tr_rng_stream_set_blocks(&sim.main_rand, main_blocks,
                                        (size_t)TR_WG_ACCEPT_SIDECAR_BLOCK_CAP,
                                        (uint64_t)TR_WG_ACCEPT_BLOCK_CALLS) != 0) {
            fail_config(err, "malformed data", "block_calls");
            free(gen_blocks);
            free(main_blocks);
            tr_worldgen_sim_free(&sim);
            return TR_WG_ACCEPT_CONFIG;
        }
    }
    rc = tr_worldgen_run_range(&sim, start, end);
    if (rc == TR_WG_ERR_UNIMPLEMENTED) {
        fail_config(err, "unsupported pass", name);
        free(gen_blocks);
        free(main_blocks);
        tr_worldgen_sim_free(&sim);
        return TR_WG_ACCEPT_CONFIG;
    }
    if (rc == TR_WG_ERR_OVERFLOW) {
        if (err)
            fprintf(err, "FAIL %s overflow\n", name);
        free(gen_blocks);
        free(main_blocks);
        tr_worldgen_sim_free(&sim);
        return TR_WG_ACCEPT_FAIL;
    }
    if (rc != TR_WG_OK) {
        if (err)
            fprintf(err, "FAIL %s run_range [%d,%d) rc=%d\n", name, (int)start,
                    (int)end, rc);
        free(gen_blocks);
        free(main_blocks);
        tr_worldgen_sim_free(&sim);
        return TR_WG_ACCEPT_FAIL;
    }
    if (sim.gen_rand.overflow || sim.main_rand.overflow
        || sim.gen_rand.block_overflow || sim.main_rand.block_overflow
        || sim.gen_rand.calls != NULL || sim.main_rand.calls != NULL
        || sim.gen_rand.call_cap != 0 || sim.main_rand.call_cap != 0) {
        if (err)
            fprintf(err, "FAIL %s overflow\n", name);
        free(gen_blocks);
        free(main_blocks);
        tr_worldgen_sim_free(&sim);
        return TR_WG_ACCEPT_FAIL;
    }
    print_native_rng(out, name, &sim);
    if (sidecar) {
        rc = tr_wg_accept_compare_sidecar(sidecar, &sim.gen_rand, &sim.main_rand,
                                          start, err);
        if (rc != TR_WG_ACCEPT_OK) {
            free(gen_blocks);
            free(main_blocks);
            tr_worldgen_sim_free(&sim);
            return rc;
        }
    }
    rc = tr_worldgen_match_boundary(&sim, out_path, err);
    if (rc != TR_WG_OK) {
        if (err)
            fprintf(err, "FAIL %s match rc=%d\n", name, rc);
        free(gen_blocks);
        free(main_blocks);
        tr_worldgen_sim_free(&sim);
        return TR_WG_ACCEPT_FAIL;
    }
    if (out)
        fprintf(out, "PASS %s\n", name);
    free(gen_blocks);
    free(main_blocks);
    tr_worldgen_sim_free(&sim);
    return TR_WG_ACCEPT_OK;
}

int tr_wg_accept_run(const tr_wg_accept_config_t *config, FILE *out, FILE *err)
{
    char isolated_name[64];
    int32_t prefix_end;
    int rc;
    tr_wg_accept_sidecar_t *side = NULL;
    if (!config)
        return (fail_config(err, "missing evidence", "config"), TR_WG_ACCEPT_CONFIG);
    tr_worldgen_matcher_set_diff_region(config->diff_center_x,
                                        config->diff_center_y,
                                        config->diff_radius,
                                        config->diff_max_samples,
                                        config->diff_center_x_seen != 0u);
    if (tr_worldgen_matcher_selftest(err) != TR_WG_OK)
        return TR_WG_ACCEPT_FAIL;

    if (is_single_pass(config) && config->sidecar_seen) {
        side = (tr_wg_accept_sidecar_t *)calloc(1, sizeof(*side));
        if (!side)
            return (fail_config(err, "out of memory", "sidecar"), TR_WG_ACCEPT_CONFIG);
        rc = tr_wg_accept_parse_sidecar(config->oracle_rng_sidecar, side, err);
        if (rc != TR_WG_ACCEPT_OK) {
            free(side);
            return rc;
        }
        if (side->pass_id != config->start) {
            fail_config(err, "inconsistent evidence", "pass_id");
            free(side);
            return TR_WG_ACCEPT_CONFIG;
        }
    }

    prefix_end = proven_prefix_end(config->start);
    (void)snprintf(isolated_name, sizeof(isolated_name), "isolated [%d,%d)",
                   (int)config->start, (int)config->end);
    rc = run_named(config->fixture[config->start], config->start, config->end,
                   config->fixture[config->end], isolated_name, side, out, err);
    if (rc != TR_WG_ACCEPT_OK) {
        free(side);
        return rc;
    }

    if (config->isolated_only) {
        if (out)
            fprintf(out, "validation_level=isolated\n");
        free(side);
        return TR_WG_ACCEPT_OK;
    }

    if (prefix_end > 0) {
        char prefix_name[64];
        (void)snprintf(prefix_name, sizeof(prefix_name), "prefix [%d,%d)", 0,
                       (int)prefix_end);
        rc = run_named(config->fixture[0], 0, prefix_end,
                       config->fixture[prefix_end], prefix_name, NULL, out, err);
        if (rc != TR_WG_ACCEPT_OK) {
            free(side);
            return rc;
        }
        if (prefix_end == config->start) {
            (void)snprintf(prefix_name, sizeof(prefix_name), "prefix [%d,%d)", 0,
                           (int)config->end);
            rc = run_named(config->fixture[0], 0, config->end,
                           config->fixture[config->end], prefix_name, NULL, out,
                           err);
            if (rc != TR_WG_ACCEPT_OK) {
                free(side);
                return rc;
            }
        }
    }

    if (out) {
        if (side) {
            fprintf(out, "oracle_rng_transcript_comparison=PASS\n");
            fprintf(out, "oracle_rng_draw_count_comparison=PASS\n");
        } else {
            fprintf(out, "oracle_rng_transcript_comparison=UNAVAILABLE\n");
            fprintf(out, "oracle_rng_draw_count_comparison=UNAVAILABLE\n");
        }
    }
    free(side);
    return TR_WG_ACCEPT_OK;
}
