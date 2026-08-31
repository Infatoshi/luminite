#define _POSIX_C_SOURCE 200809L
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "terraria/worldgen_desert_work.h"

#define B020 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b020"

#define CHECK(expr) do { \
    if (!(expr)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #expr); \
        return 1; \
    } \
} while (0)

static int scan_tokens(const char *path, int allow_alloc)
{
    FILE *f;
    char *text;
    long n;
    size_t i;
    int state = 0;
    char quote = 0;
    int escape = 0;
    char *code;
    size_t code_n = 0;

    f = fopen(path, "rb");
    if (f == NULL) {
        fprintf(stderr, "FAIL missing %s\n", path);
        return 1;
    }
    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        return 1;
    }
    n = ftell(f);
    if (n < 0 || fseek(f, 0, SEEK_SET) != 0) {
        fclose(f);
        return 1;
    }
    text = (char *)malloc((size_t)n + 1u);
    code = (char *)malloc((size_t)n + 1u);
    if (text == NULL || code == NULL) {
        free(text);
        free(code);
        fclose(f);
        return 1;
    }
    if (fread(text, 1, (size_t)n, f) != (size_t)n) {
        free(text);
        free(code);
        fclose(f);
        return 1;
    }
    fclose(f);
    text[n] = 0;
    for (i = 0; i < (size_t)n; i++) {
        char ch = text[i];
        char nxt = (i + 1 < (size_t)n) ? text[i + 1] : 0;
        if (state == 0) {
            if (ch == '/' && nxt == '/') {
                state = 1;
                i++;
                continue;
            }
            if (ch == '/' && nxt == '*') {
                state = 2;
                i++;
                continue;
            }
            if (ch == '"' || ch == '\'') {
                state = 3;
                quote = ch;
                continue;
            }
            code[code_n++] = ch;
            continue;
        }
        if (state == 1) {
            if (ch == '\n')
                state = 0;
            continue;
        }
        if (state == 2) {
            if (ch == '*' && nxt == '/') {
                state = 0;
                i++;
            }
            continue;
        }
        if (escape) {
            escape = 0;
            continue;
        }
        if (ch == '\\') {
            escape = 1;
            continue;
        }
        if (ch == quote)
            state = 0;
    }
    code[code_n] = 0;
    free(text);
    if (!allow_alloc) {
        if (strstr(code, "stdlib.h") != NULL
            || strstr(code, "malloc") != NULL
            || strstr(code, "calloc") != NULL
            || strstr(code, "realloc") != NULL
            || strstr(code, "aligned_alloc") != NULL
            || strstr(code, "posix_memalign") != NULL
            || strstr(code, "mmap") != NULL
            || strstr(code, "free") != NULL) {
            fprintf(stderr, "FAIL allocator token in %s\n", path);
            free(code);
            return 1;
        }
    }
    free(code);
    return 0;
}

static int function_has_alloc(const char *code, const char *name)
{
    const char *p = strstr(code, name);
    const char *end;
    if (p == NULL)
        return 0;
    end = strchr(p, '{');
    if (end == NULL)
        return 0;
    {
        int depth = 0;
        const char *q;
        for (q = end; *q; q++) {
            if (*q == '{')
                depth++;
            else if (*q == '}') {
                depth--;
                if (depth == 0) {
                    size_t n = (size_t)(q - p + 1);
                    char *body = (char *)malloc(n + 1u);
                    if (body == NULL)
                        return 1;
                    memcpy(body, p, n);
                    body[n] = 0;
                    if (strstr(body, "malloc") != NULL
                        || strstr(body, "calloc") != NULL
                        || strstr(body, "realloc") != NULL
                        || strstr(body, "aligned_alloc") != NULL
                        || strstr(body, "posix_memalign") != NULL
                        || strstr(body, "mmap") != NULL
                        || strstr(body, "free") != NULL) {
                        free(body);
                        return 1;
                    }
                    free(body);
                    return 0;
                }
            }
        }
    }
    return 0;
}

static int scan_worldgen_sim_hot(void)
{
    static const char *hot[] = {
        "tr_worldgen_identity_default",
        "tr_worldgen_sim_attach_world",
        "tr_worldgen_append_tunnel",
        "tr_worldgen_clear_mcaves",
        "tr_worldgen_append_mcave",
        "tr_worldgen_sim_apply_prepare_defaults",
        "tr_worldgen_reset_fields_digest",
        "tr_worldgen_register_loader",
        "tr_worldgen_load_boundary",
        "tr_worldgen_match_boundary",
        "tr_worldgen_loader_present"
    };
    FILE *f;
    char *text;
    long n;
    size_t i;
    int rc = 0;

    f = fopen("hellstone/src/worldgen/worldgen_sim.c", "rb");
    if (f == NULL) {
        fprintf(stderr, "FAIL missing worldgen_sim.c\n");
        return 1;
    }
    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        return 1;
    }
    n = ftell(f);
    if (n < 0 || fseek(f, 0, SEEK_SET) != 0) {
        fclose(f);
        return 1;
    }
    text = (char *)malloc((size_t)n + 1u);
    if (text == NULL) {
        fclose(f);
        return 1;
    }
    if (fread(text, 1, (size_t)n, f) != (size_t)n) {
        free(text);
        fclose(f);
        return 1;
    }
    fclose(f);
    text[n] = 0;
    for (i = 0; i < sizeof(hot) / sizeof(hot[0]); i++) {
        if (function_has_alloc(text, hot[i])) {
            fprintf(stderr, "FAIL hot worldgen_sim entry %s reaches allocator\n",
                    hot[i]);
            rc = 1;
        }
    }
    if (!function_has_alloc(text, "tr_worldgen_sim_init")
        || !function_has_alloc(text, "tr_worldgen_sim_free")) {
        fprintf(stderr, "FAIL named init roots do not reach allocation\n");
        rc = 1;
    }
    free(text);
    return rc;
}

static int test_capacity_reset_overflow(void)
{
    tr_worldgen_identity_t id;
    tr_worldgen_sim_t sim;
    int16_t h = 0;
    uint8_t b = 1;
    int32_t c = 1;
    uint8_t p = 1;
    int present = 1;
    const tr_point16_t *pts = NULL;
    int32_t n = -1;
    int32_t i;

    tr_worldgen_identity_default(&id);
    CHECK(id.effective_seed == 12345);
    CHECK(id.worldfile_seed == 12345);
    CHECK(tr_worldgen_sim_init(&sim, &id) == TR_WG_OK);
    CHECK(sim.desert_surface_cap == TR_WG20_SURFACE_HEIGHT_CAP);
    CHECK(sim.desert_hive_w_cap == TR_WG20_HIVE_MAP_W_CAP);
    CHECK(sim.desert_hive_h_cap == TR_WG20_HIVE_MAP_H_CAP);
    CHECK(sim.desert_post_w_cap == TR_WG20_POST_W_CAP);
    CHECK(sim.desert_post_h_cap == TR_WG20_POST_H_CAP);
    CHECK(sim.desert_shape_point_cap == TR_WG20_SHAPE_POINT_CAP);
    CHECK(sim.desert_shape_slot_cap == TR_WG20_SHAPE_SLOT_CAP);
    CHECK(sim.desert_surface_heights != NULL);
    CHECK(sim.desert_hive_blocks != NULL);
    CHECK(sim.desert_hive_clusters != NULL);
    CHECK(sim.desert_post_effects != NULL);
    CHECK(sim.desert_shape_points != NULL);
    CHECK(sim.desert_surface_len == 0);
    CHECK(sim.desert_hive_w == 0 && sim.desert_hive_h == 0);
    CHECK(sim.desert_post_w == 0 && sim.desert_post_h == 0);
    CHECK(sim.desert_shape_count[0] == 0);

    CHECK(tr_worldgen_desert_surface_begin(&sim, 40, 8) == TR_WG_OK);
    CHECK(sim.desert_surface_len == 8);
    CHECK(sim.desert_surface_x == 40);
    CHECK(tr_worldgen_desert_surface_put(&sim, 40, 12) == TR_WG_OK);
    CHECK(tr_worldgen_desert_surface_put(&sim, 47, 99) == TR_WG_OK);
    CHECK(tr_worldgen_desert_surface_at(&sim, 40, &h) == TR_WG_OK && h == 12);
    CHECK(tr_worldgen_desert_surface_at(&sim, 47, &h) == TR_WG_OK && h == 99);
    CHECK(tr_worldgen_desert_surface_put(&sim, 39, 1) == TR_WG_ERR_RANGE);
    CHECK(tr_worldgen_desert_surface_put(&sim, 48, 1) == TR_WG_ERR_RANGE);
    CHECK(tr_worldgen_desert_surface_at(&sim, 40, &h) == TR_WG_OK && h == 12);

    CHECK(tr_worldgen_desert_hive_maps_begin(&sim, 3, 2) == TR_WG_OK);
    CHECK(tr_worldgen_desert_hive_block_set(&sim, 2, 1, 1) == TR_WG_OK);
    CHECK(tr_worldgen_desert_hive_cluster_set(&sim, 2, 1, -3) == TR_WG_OK);
    CHECK(tr_worldgen_desert_hive_block_at(&sim, 2, 1, &b) == TR_WG_OK && b == 1);
    CHECK(tr_worldgen_desert_hive_cluster_at(&sim, 2, 1, &c) == TR_WG_OK && c == -3);
    CHECK(tr_worldgen_desert_hive_block_set(&sim, 3, 0, 1) == TR_WG_ERR_RANGE);
    CHECK(tr_worldgen_desert_hive_cluster_set(&sim, 0, 2, 1) == TR_WG_ERR_RANGE);

    CHECK(tr_worldgen_desert_post_begin(&sim, 4, 5) == TR_WG_OK);
    CHECK(tr_worldgen_desert_post_set(&sim, 3, 4, 1) == TR_WG_OK);
    CHECK(tr_worldgen_desert_post_at(&sim, 3, 4, &p) == TR_WG_OK && p == 1);
    CHECK(tr_worldgen_desert_post_set(&sim, 4, 0, 1) == TR_WG_ERR_RANGE);

    CHECK(tr_worldgen_desert_shape_add(&sim, 0, 1, 2) == TR_WG_OK);
    CHECK(tr_worldgen_desert_shape_add(&sim, 0, 1, 2) == TR_WG_OK);
    CHECK(tr_worldgen_desert_shape_add(&sim, 1, 3, 4) == TR_WG_OK);
    CHECK(tr_worldgen_desert_shape_contains(&sim, 0, 1, 2, &present) == TR_WG_OK
          && present == 1);
    CHECK(tr_worldgen_desert_shape_contains(&sim, 0, 3, 4, &present) == TR_WG_OK
          && present == 0);
    CHECK(tr_worldgen_desert_shape_view(&sim, 0, &pts, &n) == TR_WG_OK);
    CHECK(n == 1 && pts != NULL && pts[0].x == 1 && pts[0].y == 2);
    CHECK(sim.desert_shape_count[1] == 1);

    CHECK(tr_worldgen_desert_work_reset(&sim) == TR_WG_OK);
    CHECK(sim.desert_surface_len == 0);
    CHECK(sim.desert_hive_w == 0 && sim.desert_hive_h == 0);
    CHECK(sim.desert_post_w == 0 && sim.desert_post_h == 0);
    CHECK(sim.desert_shape_count[0] == 0 && sim.desert_shape_count[1] == 0);
    CHECK(sim.desert_surface_cap == TR_WG20_SURFACE_HEIGHT_CAP);
    CHECK(sim.desert_hive_blocks != NULL);
    CHECK(tr_worldgen_desert_surface_put(&sim, 40, 1) == TR_WG_ERR_INVAL);
    CHECK(tr_worldgen_desert_hive_block_set(&sim, 0, 0, 1) == TR_WG_ERR_INVAL);
    CHECK(tr_worldgen_desert_post_set(&sim, 0, 0, 1) == TR_WG_ERR_INVAL);

    CHECK(tr_worldgen_desert_surface_begin(&sim, 0, TR_WG20_SURFACE_HEIGHT_CAP)
          == TR_WG_OK);
    CHECK(tr_worldgen_desert_surface_begin(&sim, 0, TR_WG20_SURFACE_HEIGHT_CAP + 1)
          == TR_WG_ERR_OVERFLOW);
    CHECK(sim.desert_surface_len == TR_WG20_SURFACE_HEIGHT_CAP);

    CHECK(tr_worldgen_desert_hive_maps_begin(&sim, TR_WG20_HIVE_MAP_W_CAP,
                                             TR_WG20_HIVE_MAP_H_CAP) == TR_WG_OK);
    CHECK(tr_worldgen_desert_hive_maps_begin(&sim, TR_WG20_HIVE_MAP_W_CAP + 1, 1)
          == TR_WG_ERR_OVERFLOW);
    CHECK(sim.desert_hive_w == TR_WG20_HIVE_MAP_W_CAP);
    CHECK(sim.desert_hive_h == TR_WG20_HIVE_MAP_H_CAP);
    CHECK(tr_worldgen_desert_hive_maps_begin(&sim, INT32_MAX, 2)
          == TR_WG_ERR_OVERFLOW);
    CHECK(sim.desert_hive_w == TR_WG20_HIVE_MAP_W_CAP);

    CHECK(tr_worldgen_desert_post_begin(&sim, TR_WG20_POST_W_CAP,
                                        TR_WG20_POST_H_CAP) == TR_WG_OK);
    CHECK(tr_worldgen_desert_post_begin(&sim, 1, TR_WG20_POST_H_CAP + 1)
          == TR_WG_ERR_OVERFLOW);
    CHECK(sim.desert_post_h == TR_WG20_POST_H_CAP);

    CHECK(tr_worldgen_desert_shape_reset(&sim, 0) == TR_WG_OK);
    for (i = 0; i < TR_WG20_SHAPE_POINT_CAP; i++)
        CHECK(tr_worldgen_desert_shape_add(&sim, 0, (int16_t)(i % 20000),
                                           (int16_t)(i / 20000)) == TR_WG_OK);
    CHECK(sim.desert_shape_count[0] == TR_WG20_SHAPE_POINT_CAP);
    CHECK(tr_worldgen_desert_shape_add(&sim, 0, 1, 1) == TR_WG_ERR_OVERFLOW);
    CHECK(sim.desert_shape_count[0] == TR_WG20_SHAPE_POINT_CAP);
    CHECK(tr_worldgen_desert_shape_add(&sim, 4, 0, 0) == TR_WG_ERR_RANGE);
    CHECK(tr_worldgen_desert_shape_add(NULL, 0, 0, 0) == TR_WG_ERR_INVAL);
    CHECK(tr_worldgen_desert_work_reset(NULL) == TR_WG_ERR_INVAL);
    CHECK(tr_worldgen_desert_surface_begin(&sim, 0, 0) == TR_WG_ERR_INVAL);
    CHECK(tr_worldgen_desert_hive_maps_begin(&sim, 0, 1) == TR_WG_ERR_INVAL);

    tr_worldgen_sim_free(&sim);
    CHECK(sim.desert_surface_heights == NULL);
    CHECK(sim.desert_hive_blocks == NULL);
    CHECK(sim.desert_hive_clusters == NULL);
    CHECK(sim.desert_post_effects == NULL);
    CHECK(sim.desert_shape_points == NULL);
    return 0;
}

static int test_size_overflow_before_mutation(void)
{
    tr_worldgen_identity_t id;
    tr_worldgen_sim_t sim;
    tr_worldgen_sim_t before;

    tr_worldgen_identity_default(&id);
    id.max_tiles_x = TR_WG_HARDENED_MAX_TILES_X + 1;
    memset(&sim, 0xa5, sizeof(sim));
    before = sim;
    CHECK(tr_worldgen_sim_init(&sim, &id) == TR_WG_ERR_OVERFLOW);
    CHECK(memcmp(&sim, &before, sizeof(sim)) == 0);

    tr_worldgen_identity_default(&id);
    id.max_tiles_y = TR_WG_HARDENED_MAX_TILES_Y + 1;
    memset(&sim, 0xa5, sizeof(sim));
    before = sim;
    CHECK(tr_worldgen_sim_init(&sim, &id) == TR_WG_ERR_OVERFLOW);
    CHECK(memcmp(&sim, &before, sizeof(sim)) == 0);

    tr_worldgen_identity_default(&id);
    id.max_tiles_x = TR_WG_HARDENED_MAX_TILES_X;
    id.max_tiles_y = TR_WG_HARDENED_MAX_TILES_Y;
    CHECK(tr_worldgen_sim_init(&sim, &id) == TR_WG_OK);
    CHECK(sim.identity.worldfile_seed == 12345);
    tr_worldgen_sim_free(&sim);
    return 0;
}

static int test_duplicate_identity(void)
{
    tr_worldgen_identity_t id;
    tr_worldgen_sim_t sim;
    char line[1024];
    FILE *capture;
    int rc;

    tr_worldgen_identity_default(&id);
    id.effective_seed = 111;
    id.worldfile_seed = 222;
    CHECK(tr_worldgen_sim_init(&sim, &id) == TR_WG_OK);
    CHECK(sim.identity.effective_seed == 111);
    CHECK(sim.identity.worldfile_seed == 222);
    CHECK(sim.identity.effective_seed != sim.identity.worldfile_seed);
    tr_worldgen_sim_free(&sim);

    tr_worldgen_identity_default(&id);
    CHECK(tr_worldgen_sim_init(&sim, &id) == TR_WG_OK);
    rc = tr_worldgen_load_boundary(&sim, B020);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL load b020 rc=%d\n", rc);
        tr_worldgen_sim_free(&sim);
        return 1;
    }
    CHECK(sim.identity.worldfile_seed == 12345);
    CHECK(sim.identity.effective_seed == 12345);
    CHECK(tr_worldgen_match_boundary(&sim, B020, stderr) == TR_WG_OK);

    sim.identity.worldfile_seed = 999;
    memset(line, 0, sizeof(line));
    capture = fmemopen(line, sizeof(line), "w");
    CHECK(capture != NULL);
    rc = tr_worldgen_match_boundary(&sim, B020, capture);
    fflush(capture);
    fclose(capture);
    CHECK(rc == TR_WG_ERR_MISMATCH);
    CHECK(strstr(line, "mismatch identity.worldfile_seed") != NULL);

    sim.identity.worldfile_seed = 12345;
    sim.identity.effective_seed = 1;
    memset(line, 0, sizeof(line));
    capture = fmemopen(line, sizeof(line), "w");
    CHECK(capture != NULL);
    rc = tr_worldgen_match_boundary(&sim, B020, capture);
    fflush(capture);
    fclose(capture);
    CHECK(rc == TR_WG_ERR_MISMATCH);
    CHECK(strstr(line, "mismatch identity.effective_seed") != NULL);

    sim.identity.effective_seed = 12345;
    CHECK(tr_worldgen_match_boundary(&sim, B020, stderr) == TR_WG_OK);
    CHECK(tr_worldgen_matcher_selftest(stderr) == TR_WG_OK);
    tr_worldgen_sim_free(&sim);
    return 0;
}

static int test_closed_callgraph(void)
{
    CHECK(scan_tokens("hellstone/src/worldgen/desert_work.c", 0) == 0);
    CHECK(scan_tokens("hellstone/include/terraria/worldgen_desert_work.h", 0) == 0);
    CHECK(scan_worldgen_sim_hot() == 0);
    return 0;
}

int main(void)
{
    if (test_capacity_reset_overflow() != 0)
        return 1;
    if (test_size_overflow_before_mutation() != 0)
        return 1;
    if (test_duplicate_identity() != 0)
        return 1;
    if (test_closed_callgraph() != 0)
        return 1;
    printf("PASS worldgen_desert_work capacity reset overflow identity callgraph\n");
    return 0;
}
