#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "terraria/worldgen_driver.h"

typedef struct {
    tr_worldgen_identity_t id;
    int32_t start;
    int32_t end;
    char boundary_path[1024];
    char match_path[1024];
    char matrix_root[1024];
    int verify;
    uint64_t block_calls;
} range_conf_t;

#define RANGE_BLOCK_CAP 65536u

static void strip_quotes(char *s)
{
    size_t n;
    if (s[0] != '"' && s[0] != '\'')
        return;
    n = strlen(s);
    if (n >= 2 && s[n - 1] == s[0]) {
        memmove(s, s + 1, n - 2);
        s[n - 2] = '\0';
    }
}

static int parse_bool(const char *v, int *out)
{
    if (strcmp(v, "true") == 0 || strcmp(v, "1") == 0) {
        *out = 1;
        return 0;
    }
    if (strcmp(v, "false") == 0 || strcmp(v, "0") == 0) {
        *out = 0;
        return 0;
    }
    return -1;
}

static int apply_kv(range_conf_t *c, const char *key, const char *value)
{
    if (strcmp(key, "world.seed") == 0) {
        c->id.effective_seed = (int32_t)strtol(value, NULL, 10);
        return 0;
    }
    if (strcmp(key, "world.width") == 0) {
        c->id.max_tiles_x = (int32_t)strtol(value, NULL, 10);
        return 0;
    }
    if (strcmp(key, "world.height") == 0) {
        c->id.max_tiles_y = (int32_t)strtol(value, NULL, 10);
        return 0;
    }
    if (strcmp(key, "world.size") == 0) {
        if (strcmp(value, "small") == 0) {
            c->id.max_tiles_x = 4200;
            c->id.max_tiles_y = 1200;
        } else if (strcmp(value, "medium") == 0) {
            c->id.max_tiles_x = 6400;
            c->id.max_tiles_y = 1800;
        } else if (strcmp(value, "large") == 0) {
            c->id.max_tiles_x = 8400;
            c->id.max_tiles_y = 2400;
        } else {
            return -1;
        }
        return 0;
    }
    if (strcmp(key, "world.evil") == 0) {
        if (strcmp(value, "random") == 0)
            c->id.evil = -1;
        else if (strcmp(value, "corruption") == 0)
            c->id.evil = 0;
        else if (strcmp(value, "crimson") == 0)
            c->id.evil = 1;
        else
            c->id.evil = (int32_t)strtol(value, NULL, 10);
        return 0;
    }
    if (strcmp(key, "world.game_mode") == 0) {
        c->id.game_mode = (int32_t)strtol(value, NULL, 10);
        return 0;
    }
    if (strcmp(key, "calendar_date") == 0) {
        int y = 0, m = 0, d = 0;
        if (sscanf(value, "%d-%d-%d", &y, &m, &d) != 3)
            return -1;
        c->id.calendar_year = y;
        c->id.calendar_month = m;
        c->id.calendar_day = d;
        return 0;
    }
    if (strcmp(key, "pass.start") == 0) {
        c->start = (int32_t)strtol(value, NULL, 10);
        return 0;
    }
    if (strcmp(key, "pass.end") == 0) {
        c->end = (int32_t)strtol(value, NULL, 10);
        return 0;
    }
    if (strcmp(key, "boundary.path") == 0) {
        snprintf(c->boundary_path, sizeof(c->boundary_path), "%s", value);
        return 0;
    }
    if (strcmp(key, "match.path") == 0) {
        snprintf(c->match_path, sizeof(c->match_path), "%s", value);
        return 0;
    }
    if (strcmp(key, "matrix.root") == 0) {
        snprintf(c->matrix_root, sizeof(c->matrix_root), "%s", value);
        return 0;
    }
    if (strcmp(key, "verify.transcript") == 0)
        return parse_bool(value, &c->verify);
    if (strcmp(key, "verify.block_calls") == 0) {
        c->block_calls = (uint64_t)strtoull(value, NULL, 10);
        return c->block_calls == 0 ? -1 : 0;
    }
    if (strcmp(key, "dedicated_server") == 0) {
        int v = 1;
        if (parse_bool(value, &v) != 0)
            return -1;
        c->id.dedicated_server = v != 0;
        return 0;
    }
    if (strcmp(key, "secret.remix") == 0) {
        int v = 0;
        if (parse_bool(value, &v) != 0)
            return -1;
        c->id.remix = v != 0;
        return 0;
    }
    if (strcmp(key, "secret.drunk") == 0) {
        int v = 0;
        if (parse_bool(value, &v) != 0)
            return -1;
        c->id.drunk = v != 0;
        return 0;
    }
    if (strcmp(key, "secret.dont_starve") == 0) {
        int v = 0;
        if (parse_bool(value, &v) != 0)
            return -1;
        c->id.dont_starve = v != 0;
        return 0;
    }
    if (strcmp(key, "secret.tenth_anniversary") == 0) {
        int v = 0;
        if (parse_bool(value, &v) != 0)
            return -1;
        c->id.tenth_anniversary = v != 0;
        return 0;
    }
    fprintf(stderr, "unknown config key '%s'\n", key);
    return -1;
}

static int load_conf_file(range_conf_t *c, const char *path)
{
    FILE *f = fopen(path, "r");
    char line[1024];
    int lineno = 0;
    if (f == NULL) {
        fprintf(stderr, "config not found: %s\n", path);
        return -1;
    }
    while (fgets(line, (int)sizeof(line), f) != NULL) {
        char *eq;
        char *key;
        char *val;
        char *nl;
        lineno++;
        nl = strchr(line, '\n');
        if (nl)
            *nl = '\0';
        key = line;
        while (*key == ' ' || *key == '\t')
            key++;
        if (*key == '\0' || *key == '#')
            continue;
        eq = strchr(key, '=');
        if (eq == NULL) {
            fprintf(stderr, "config line %d missing '='\n", lineno);
            fclose(f);
            return -1;
        }
        *eq = '\0';
        val = eq + 1;
        while (*val == ' ' || *val == '\t')
            val++;
        {
            char *end = key + strlen(key);
            while (end > key && (end[-1] == ' ' || end[-1] == '\t')) {
                end--;
                *end = '\0';
            }
        }
        strip_quotes(val);
        if (apply_kv(c, key, val) != 0) {
            fclose(f);
            return -1;
        }
    }
    fclose(f);
    return 0;
}

static void print_report(const tr_worldgen_sim_t *sim)
{
    printf("pass.last=%d\n", sim->last_pass_id);
    printf("rng.gen.draws=%llu\n", (unsigned long long)sim->gen_rand.draw_count);
    printf("rng.main.draws=%llu\n", (unsigned long long)sim->main_rand.draw_count);
    printf("rng.gen.transcript=%016llx\n", (unsigned long long)sim->gen_rand.digest);
    printf("rng.main.transcript=%016llx\n", (unsigned long long)sim->main_rand.digest);
    printf("rng.gen.oracle_transcript=%016llx\n", (unsigned long long)sim->gen_rand.oracle_digest);
    printf("rng.main.oracle_transcript=%016llx\n", (unsigned long long)sim->main_rand.oracle_digest);
	for (size_t i = 0; i < sim->gen_rand.block_count; i++)
		printf("rng.gen.block.%zu=%llu:%016llx\n", i,
		       (unsigned long long)sim->gen_rand.blocks[i].calls,
		       (unsigned long long)sim->gen_rand.blocks[i].digest);
	if (sim->gen_rand.current_block_calls != 0)
		printf("rng.gen.block.%zu=%llu:%016llx\n", sim->gen_rand.block_count,
		       (unsigned long long)sim->gen_rand.current_block_calls,
		       (unsigned long long)sim->gen_rand.block_digest);
	for (size_t i = 0; i < sim->main_rand.block_count; i++)
		printf("rng.main.block.%zu=%llu:%016llx\n", i,
		       (unsigned long long)sim->main_rand.blocks[i].calls,
		       (unsigned long long)sim->main_rand.blocks[i].digest);
	if (sim->main_rand.current_block_calls != 0)
		printf("rng.main.block.%zu=%llu:%016llx\n", sim->main_rand.block_count,
		       (unsigned long long)sim->main_rand.current_block_calls,
		       (unsigned long long)sim->main_rand.block_digest);
    printf("rng.gen.state=%016llx\n", (unsigned long long)tr_rng_state_digest(&sim->gen_rand));
    printf("rng.main.state=%016llx\n", (unsigned long long)tr_rng_state_digest(&sim->main_rand));
    printf("reset.digest=%016llx\n", (unsigned long long)tr_worldgen_reset_fields_digest(sim));
    printf("world.id=%d\n", sim->world_id);
    printf("crimson=%d\n", sim->crimson ? 1 : 0);
    printf("jungle.hut=%u\n", (unsigned)sim->jungle_hut);
    printf("dungeon.side=%d\n", sim->dungeon_side);
    printf("jungle.origin_x=%d\n", sim->jungle_origin_x);
    printf("snow.left=%d\n", sim->snow_origin_left);
    printf("snow.right=%d\n", sim->snow_origin_right);
    printf("beach.left_end=%d\n", sim->left_beach_end);
    printf("beach.right_start=%d\n", sim->right_beach_start);
    printf("dungeon.location=%d\n", sim->dungeon_location);
}

int main(int argc, char **argv)
{
    range_conf_t conf;
    tr_worldgen_sim_t sim;
    int i;
    int rc;
    const char *conf_path = NULL;
    tr_rng_block_t *gen_blocks = NULL;
    tr_rng_block_t *main_blocks = NULL;

    memset(&conf, 0, sizeof(conf));
    tr_worldgen_identity_default(&conf.id);
    conf.start = TR_WG_PASS_RESET;
    conf.end = TR_WG_PASS_TERRAIN;
    conf.verify = 1;
    conf.block_calls = 4096;

    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--conf") == 0 && i + 1 < argc) {
            conf_path = argv[++i];
        } else if (strcmp(argv[i], "--set") == 0 && i + 1 < argc) {
            char buf[1024];
            char *eq;
            snprintf(buf, sizeof(buf), "%s", argv[++i]);
            eq = strchr(buf, '=');
            if (eq == NULL) {
                fprintf(stderr, "usage: --set key=value\n");
                return 2;
            }
            *eq = '\0';
            if (apply_kv(&conf, buf, eq + 1) != 0)
                return 2;
        } else {
            fprintf(stderr, "usage: %s [--conf PATH] [--set key=value]\n", argv[0]);
            return 2;
        }
    }

    if (conf_path != NULL && load_conf_file(&conf, conf_path) != 0)
        return 2;

    if (conf.matrix_root[0] != '\0') {
        rc = tr_worldgen_accept_reset_matrix(conf.matrix_root, stdout);
        if (rc == TR_WG_ERR_NO_LOADER || rc == TR_WG_ERR_NO_MATRIX) {
            printf("verdict=BLOCKED rc=%d\n", rc);
            return 2;
        }
        return rc == TR_WG_OK ? 0 : 1;
    }

    rc = tr_worldgen_sim_init(&sim, &conf.id);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "sim init failed %d\n", rc);
        return 1;
    }
    sim.verify = conf.verify != 0;
	if (sim.verify) {
		gen_blocks = calloc(RANGE_BLOCK_CAP, sizeof(*gen_blocks));
		main_blocks = calloc(RANGE_BLOCK_CAP, sizeof(*main_blocks));
		if (gen_blocks == NULL || main_blocks == NULL) {
			fprintf(stderr, "rng block allocation failed\n");
			free(gen_blocks);
			free(main_blocks);
			tr_worldgen_sim_free(&sim);
			return 1;
		}
		(void)tr_rng_stream_set_blocks(&sim.gen_rand, gen_blocks, RANGE_BLOCK_CAP, conf.block_calls);
		(void)tr_rng_stream_set_blocks(&sim.main_rand, main_blocks, RANGE_BLOCK_CAP, conf.block_calls);
	}

    if (conf.boundary_path[0] != '\0') {
        rc = tr_worldgen_load_boundary(&sim, conf.boundary_path);
        if (rc == TR_WG_ERR_NO_LOADER) {
            printf("verdict=BLOCKED missing loader\n");
            tr_worldgen_sim_free(&sim);
            free(gen_blocks);
            free(main_blocks);
            return 2;
        }
        if (rc != TR_WG_OK) {
            fprintf(stderr, "load boundary failed %d\n", rc);
            tr_worldgen_sim_free(&sim);
            free(gen_blocks);
            free(main_blocks);
            return 1;
        }
    } else {
        rc = tr_worldgen_sim_apply_prepare_defaults(&sim);
        if (rc != TR_WG_OK) {
            tr_worldgen_sim_free(&sim);
            free(gen_blocks);
            free(main_blocks);
            return 1;
        }
    }

    rc = tr_worldgen_run_range(&sim, conf.start, conf.end);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "run_range [%d,%d) failed %d\n", conf.start, conf.end, rc);
        tr_worldgen_sim_free(&sim);
        free(gen_blocks);
        free(main_blocks);
        return 1;
    }
    print_report(&sim);
    if (conf.match_path[0] != '\0') {
        rc = tr_worldgen_match_boundary(&sim, conf.match_path, stderr);
        if (rc != TR_WG_OK) {
            fprintf(stderr, "match failed rc=%d\n", rc);
            tr_worldgen_sim_free(&sim);
            free(gen_blocks);
            free(main_blocks);
            return 1;
        }
        printf("match=PASS\n");
    }
    tr_worldgen_sim_free(&sim);
    free(gen_blocks);
    free(main_blocks);
    return 0;
}
