#define _POSIX_C_SOURCE 200809L

#include "worldgen_accept.h"

#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "terraria/worldgen_driver.h"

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

void tr_wg_accept_config_init(tr_wg_accept_config_t *config)
{
    if (!config)
        return;
    memset(config, 0, sizeof(*config));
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

    if (require_supported_range(config->start, config->end, err) != TR_WG_ACCEPT_OK)
        return TR_WG_ACCEPT_CONFIG;
    prefix_end = proven_prefix_end(config->start);

    if (config->fixture[config->start][0] == '\0')
        return (fail_config(err, "missing fixture", "isolated input"),
                TR_WG_ACCEPT_CONFIG);
    if (config->fixture[config->end][0] == '\0')
        return (fail_config(err, "missing fixture", "isolated output"),
                TR_WG_ACCEPT_CONFIG);
    if (config->start > 0 && config->fixture[0][0] == '\0')
        return (fail_config(err, "missing fixture", "prefix input"),
                TR_WG_ACCEPT_CONFIG);
    if (prefix_end != 0 && prefix_end != config->start
        && config->fixture[prefix_end][0] == '\0')
        return (fail_config(err, "missing fixture", "prefix output"),
                TR_WG_ACCEPT_CONFIG);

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
    return TR_WG_ACCEPT_OK;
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
                     const char *out_path, const char *name, FILE *out, FILE *err)
{
    tr_worldgen_identity_t id;
    tr_worldgen_sim_t sim;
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
    rc = tr_worldgen_run_range(&sim, start, end);
    if (rc == TR_WG_ERR_UNIMPLEMENTED) {
        fail_config(err, "unsupported pass", name);
        tr_worldgen_sim_free(&sim);
        return TR_WG_ACCEPT_CONFIG;
    }
    if (rc != TR_WG_OK) {
        if (err)
            fprintf(err, "FAIL %s run_range [%d,%d) rc=%d\n", name, (int)start,
                    (int)end, rc);
        tr_worldgen_sim_free(&sim);
        return TR_WG_ACCEPT_FAIL;
    }
    print_native_rng(out, name, &sim);
    rc = tr_worldgen_match_boundary(&sim, out_path, err);
    if (rc != TR_WG_OK) {
        if (err)
            fprintf(err, "FAIL %s match rc=%d\n", name, rc);
        tr_worldgen_sim_free(&sim);
        return TR_WG_ACCEPT_FAIL;
    }
    if (out)
        fprintf(out, "PASS %s\n", name);
    tr_worldgen_sim_free(&sim);
    return TR_WG_ACCEPT_OK;
}

int tr_wg_accept_run(const tr_wg_accept_config_t *config, FILE *out, FILE *err)
{
    char isolated_name[64];
    int32_t prefix_end;
    int rc;
    if (!config)
        return (fail_config(err, "missing evidence", "config"), TR_WG_ACCEPT_CONFIG);
    if (tr_worldgen_matcher_selftest(err) != TR_WG_OK)
        return TR_WG_ACCEPT_FAIL;

    prefix_end = proven_prefix_end(config->start);
    (void)snprintf(isolated_name, sizeof(isolated_name), "isolated [%d,%d)",
                   (int)config->start, (int)config->end);
    rc = run_named(config->fixture[config->start], config->start, config->end,
                   config->fixture[config->end], isolated_name, out, err);
    if (rc != TR_WG_ACCEPT_OK)
        return rc;

    if (prefix_end > 0) {
        char prefix_name[64];
        (void)snprintf(prefix_name, sizeof(prefix_name), "prefix [%d,%d)", 0,
                       (int)prefix_end);
        rc = run_named(config->fixture[0], 0, prefix_end,
                       config->fixture[prefix_end], prefix_name, out, err);
        if (rc != TR_WG_ACCEPT_OK)
            return rc;
        if (prefix_end == config->start) {
            (void)snprintf(prefix_name, sizeof(prefix_name), "prefix [%d,%d)", 0,
                           (int)config->end);
            rc = run_named(config->fixture[0], 0, config->end,
                           config->fixture[config->end], prefix_name, out, err);
            if (rc != TR_WG_ACCEPT_OK)
                return rc;
        }
    }

    if (out) {
        fprintf(out, "oracle_rng_transcript_comparison=UNAVAILABLE\n");
        fprintf(out, "oracle_rng_draw_count_comparison=UNAVAILABLE\n");
    }
    return TR_WG_ACCEPT_OK;
}
