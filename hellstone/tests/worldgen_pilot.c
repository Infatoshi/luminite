#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "terraria/worldgen_driver.h"

enum { FIXTURE_COUNT = 4, FIXTURE_PATH_CAP = 4096 };

typedef struct {
    char boundary[FIXTURE_COUNT][FIXTURE_PATH_CAP];
    unsigned seen;
    unsigned override_seen;
} pilot_config_t;

static void fail_config(const char *message, const char *detail)
{
    if (detail)
        fprintf(stderr, "config error: %s: %s\n", message, detail);
    else
        fprintf(stderr, "config error: %s\n", message);
    exit(2);
}

static int fixture_index(const char *key)
{
    static const char *const names[FIXTURE_COUNT] = {
        "fixture.boundary_0", "fixture.boundary_1",
        "fixture.boundary_2", "fixture.boundary_3"
    };
    int i;
    for (i = 0; i < FIXTURE_COUNT; i++) {
        if (strcmp(key, names[i]) == 0)
            return i;
    }
    return -1;
}

static void set_key(pilot_config_t *config, const char *key, const char *value,
                    int is_override)
{
    int index = fixture_index(key);
    size_t length;
    if (index < 0)
        fail_config("unknown key", key);
    if (is_override
        && (config->override_seen & (1u << (unsigned)index)) != 0)
        fail_config("duplicate key", key);
    if (!is_override && (config->seen & (1u << (unsigned)index)) != 0)
        fail_config("duplicate key", key);
    if (!value || value[0] != '/')
        fail_config("fixture path must be absolute", key);
    length = strlen(value);
    if (length == 0 || length >= FIXTURE_PATH_CAP)
        fail_config("fixture path is too long", key);
    memcpy(config->boundary[index], value, length + 1);
    config->seen |= 1u << (unsigned)index;
    if (is_override)
        config->override_seen |= 1u << (unsigned)index;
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

static void parse_assignment(pilot_config_t *config, char *text, const char *origin,
                             int line_number, int is_override)
{
    char *equals = strchr(text, '=');
    char *key;
    char *value;
    if (!equals) {
        char detail[256];
        (void)snprintf(detail, sizeof(detail), "%s:%d", origin, line_number);
        fail_config("assignment needs '='", detail);
    }
    *equals = '\0';
    key = trim_left(text);
    trim_right(key);
    value = trim_left(equals + 1);
    trim_right(value);
    if (*key == '\0' || *value == '\0')
        fail_config("empty key or value", origin);
    set_key(config, key, value, is_override);
}

static void parse_conf(pilot_config_t *config, const char *path)
{
    FILE *file = fopen(path, "r");
    char line[8192];
    int line_number = 0;
    if (!file)
        fail_config("cannot open --conf", path);
    while (fgets(line, (int)sizeof(line), file)) {
        char *text;
        line_number++;
        text = trim_left(line);
        trim_right(text);
        if (*text == '\0' || *text == '#')
            continue;
        parse_assignment(config, text, path, line_number, 0);
    }
    if (ferror(file)) {
        fclose(file);
        fail_config("cannot read --conf", path);
    }
    fclose(file);
}

static void parse_args(int argc, char **argv, pilot_config_t *config)
{
    int i;
    int saw_conf = 0;
    memset(config, 0, sizeof(*config));
    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--conf") == 0) {
            if (saw_conf)
                fail_config("duplicate --conf", NULL);
            if (i + 1 >= argc)
                fail_config("--conf needs PATH", NULL);
            saw_conf = 1;
            parse_conf(config, argv[++i]);
        } else if (strcmp(argv[i], "--set") == 0) {
            char assignment[8192];
            size_t length;
            if (i + 1 >= argc)
                fail_config("--set needs key=value", NULL);
            length = strlen(argv[++i]);
            if (length >= sizeof(assignment))
                fail_config("--set is too long", NULL);
            memcpy(assignment, argv[i], length + 1);
            parse_assignment(config, assignment, "--set", 0, 1);
        } else if (strncmp(argv[i], "--set=", 6) == 0) {
            char assignment[8192];
            size_t length = strlen(argv[i] + 6);
            if (length >= sizeof(assignment))
                fail_config("--set is too long", NULL);
            memcpy(assignment, argv[i] + 6, length + 1);
            parse_assignment(config, assignment, "--set", 0, 1);
        } else {
            fail_config("unknown argument", argv[i]);
        }
    }
    if (!saw_conf)
        fail_config("--conf PATH is required", NULL);
    if (config->seen != (1u << FIXTURE_COUNT) - 1u)
        fail_config("fixture.boundary_0 through fixture.boundary_3 are required", NULL);
}

static void print_rng(const char *name, const tr_worldgen_pass_rng_evidence_t *e)
{
    printf("%s gen_draws=%llu main_draws=%llu gen_state=%016llx main_state=%016llx "
           "gen_transcript=%016llx main_transcript=%016llx\n",
           name, (unsigned long long)e->gen_draw_count,
           (unsigned long long)e->main_draw_count,
           (unsigned long long)e->gen_state_digest,
           (unsigned long long)e->main_state_digest,
           (unsigned long long)e->gen_transcript_digest,
           (unsigned long long)e->main_transcript_digest);
}

static int run_one(const char *in_path, int32_t start, int32_t end,
                   const char *out_path, const char *name)
{
    tr_worldgen_identity_t id;
    tr_worldgen_sim_t sim;
    int rc;
    tr_worldgen_identity_default(&id);
    rc = tr_worldgen_sim_init(&sim, &id);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL %s init %d\n", name, rc);
        return 1;
    }
    rc = tr_worldgen_load_boundary(&sim, in_path);
    if (rc == TR_WG_OK)
        rc = tr_worldgen_run_range(&sim, start, end);
    if (rc == TR_WG_OK)
        rc = tr_worldgen_match_boundary(&sim, out_path, stderr);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL %s rc=%d structures=%d protected_structures=%d\n",
                name, rc, (int)sim.structure_count,
                (int)sim.protected_structure_count);
        tr_worldgen_sim_free(&sim);
        return 1;
    }
    printf("PASS %s ", name);
    print_rng("rng", &sim.pass_rng[start]);
    tr_worldgen_sim_free(&sim);
    return 0;
}

static int run_chain(const pilot_config_t *config)
{
    tr_worldgen_identity_t id;
    tr_worldgen_sim_t sim;
    int rc;
    int pass;
    tr_worldgen_identity_default(&id);
    rc = tr_worldgen_sim_init(&sim, &id);
    if (rc == TR_WG_OK)
        rc = tr_worldgen_load_boundary(&sim, config->boundary[0]);
    if (rc == TR_WG_OK)
        rc = tr_worldgen_run_range(&sim, 0, 3);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL chain b0 run [0,3) rc=%d\n", rc);
        tr_worldgen_sim_free(&sim);
        return 1;
    }
    for (pass = 0; pass < 3; pass++) {
        if (!sim.pass_rng[pass].valid) {
            fprintf(stderr, "FAIL chain missing RNG evidence pass=%d\n", pass);
            tr_worldgen_sim_free(&sim);
            return 1;
        }
        print_rng(tr_worldgen_pass_info(pass)->name, &sim.pass_rng[pass]);
    }
    printf("chain structures=%d protected_structures=%d\n",
           (int)sim.structure_count, (int)sim.protected_structure_count);
    rc = tr_worldgen_match_boundary(&sim, config->boundary[3], stderr);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL chain b0 run [0,3) match b3 rc=%d\n", rc);
        tr_worldgen_sim_free(&sim);
        return 1;
    }
    puts("PASS chain b0 run [0,3) match b3");
    tr_worldgen_sim_free(&sim);
    return 0;
}

int main(int argc, char **argv)
{
    pilot_config_t config;
    int failures = 0;
    parse_args(argc, argv, &config);
    if (tr_worldgen_matcher_selftest(stderr) != TR_WG_OK)
        return 1;
    if (run_one(config.boundary[0], 0, 1, config.boundary[1], "reset b0->b1") != 0)
        failures++;
    if (run_one(config.boundary[1], 1, 2, config.boundary[2], "terrain b1->b2") != 0)
        failures++;
    if (run_one(config.boundary[2], 2, 3, config.boundary[3], "dunes b2->b3") != 0)
        failures++;
    if (run_chain(&config) != 0)
        failures++;
    return failures == 0 ? 0 : 1;
}
