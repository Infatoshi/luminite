#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "terraria/world.h"
#include "terraria/worldgen_pass_102_micro_biomes.h"
#include "terraria/worldgen_sim.h"

enum {
    SMALL_W = 80,
    SMALL_H = 150,
    SURF_Y = 50,
    ROCK_Y = 80,
    SEED = 12345
};

static int g_fails;

static void check(int ok, const char *name)
{
    if (!ok) {
        fprintf(stderr, "FAIL %s\n", name);
        g_fails++;
    }
}

static void check_i32(int32_t got, int32_t want, const char *name)
{
    if (got != want) {
        fprintf(stderr, "FAIL %s got=%d want=%d\n", name, (int)got, (int)want);
        g_fails++;
    }
}

static char *read_all(const char *path)
{
    FILE *f;
    char *text;
    long len;

    f = fopen(path, "rb");
    if (f == NULL)
        return NULL;
    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        return NULL;
    }
    len = ftell(f);
    if (len <= 0) {
        fclose(f);
        return NULL;
    }
    if (fseek(f, 0, SEEK_SET) != 0) {
        fclose(f);
        return NULL;
    }
    text = (char *)malloc((size_t)len + 1u);
    if (text == NULL) {
        fclose(f);
        return NULL;
    }
    if (fread(text, 1, (size_t)len, f) != (size_t)len) {
        free(text);
        fclose(f);
        return NULL;
    }
    text[len] = 0;
    fclose(f);
    return text;
}

static int scan_tokens(const char *path)
{
    char *text;
    char *code;
    size_t n;
    size_t i;
    size_t code_n = 0;
    int state = 0;
    char quote = 0;
    int escape = 0;

    text = read_all(path);
    if (text == NULL) {
        fprintf(stderr, "FAIL missing %s\n", path);
        return 1;
    }
    n = strlen(text);
    code = (char *)malloc(n + 1u);
    if (code == NULL) {
        free(text);
        return 1;
    }
    for (i = 0; i < n; i++) {
        char ch = text[i];

        if (state == 0) {
            if (ch == '/' && i + 1 < n && text[i + 1] == '/') {
                state = 1;
                i++;
                continue;
            }
            if (ch == '/' && i + 1 < n && text[i + 1] == '*') {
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
        } else if (state == 1) {
            if (ch == '\n')
                state = 0;
        } else if (state == 2) {
            if (ch == '*' && i + 1 < n && text[i + 1] == '/') {
                state = 0;
                i++;
            }
        } else if (state == 3) {
            if (escape)
                escape = 0;
            else if (ch == '\\')
                escape = 1;
            else if (ch == quote)
                state = 0;
        }
    }
    code[code_n] = 0;
    free(text);
    {
        int bad = 0;

        if (strstr(code, "malloc(") != NULL)
            bad = 1;
        if (strstr(code, "calloc(") != NULL)
            bad = 1;
        if (strstr(code, "realloc(") != NULL)
            bad = 1;
        if (strstr(code, "strdup(") != NULL)
            bad = 1;
        free(code);
        return bad;
    }
}

static const char *first_existing(const char *a, const char *b)
{
    FILE *f = fopen(a, "rb");

    if (f != NULL) {
        fclose(f);
        return a;
    }
    return b;
}

static void test_allocators(void)
{
    const char *h_pass;
    const char *c_pass;

    h_pass = first_existing(
        "include/terraria/worldgen_pass_102_micro_biomes.h",
        "hellstone/include/terraria/worldgen_pass_102_micro_biomes.h");
    c_pass = first_existing("src/worldgen/pass_102_micro_biomes.c",
                            "hellstone/src/worldgen/pass_102_micro_biomes.c");
    check(scan_tokens(h_pass) == 0, "pass header closed tokens");
    check(scan_tokens(c_pass) == 0, "pass body closed tokens");
    check(scan_tokens(first_existing(
              "src/worldgen/micro_biome_dead_mans_chest.c",
              "hellstone/src/worldgen/micro_biome_dead_mans_chest.c"))
              == 0,
          "dead man closed tokens");
    check(scan_tokens(first_existing("src/worldgen/track_generator.c",
                                     "hellstone/src/worldgen/track_generator.c"))
              == 0,
          "track closed tokens");
    check(scan_tokens(first_existing(
              "src/worldgen/micro_biome_mahogany.c",
              "hellstone/src/worldgen/micro_biome_mahogany.c"))
              == 0,
          "mahogany closed tokens");
    {
        const char *mah = first_existing(
            "src/worldgen/micro_biome_mahogany.c",
            "hellstone/src/worldgen/micro_biome_mahogany.c");
        char *text = read_all(mah);

        check(text != NULL, "mahogany source");
        if (text != NULL) {
            check(strstr(text, "drunkWorldGen") != NULL,
                  "mahogany cites drunkWorldGen");
            check(strstr(text, "Next(50)") != NULL, "mahogany cites Next(50)");
            free(text);
        }
    }
}

static void test_inval(void)
{
    tr_worldgen_sim_t sim;
    tr_worldgen_pass_102_workspace_t *ws;
    static tr_worldgen_pass_102_workspace_t storage;

    ws = &storage;
    memset(ws, 0, sizeof(*ws));
    check_i32(tr_worldgen_pass_102_micro_biomes(NULL, ws), TR_WG_ERR_INVAL,
              "null sim");
    memset(&sim, 0, sizeof(sim));
    check_i32(tr_worldgen_pass_102_micro_biomes(&sim, ws), TR_WG_ERR_INVAL,
              "zero sim");
    check_i32(tr_worldgen_pass_102_micro_biomes(&sim, NULL), TR_WG_ERR_INVAL,
              "null ws");
}

static void test_secret(void)
{
    tr_worldgen_sim_t sim;
    tr_worldgen_identity_t id;
    static tr_worldgen_pass_102_workspace_t ws;
    int rc;

    tr_worldgen_identity_default(&id);
    id.max_tiles_x = SMALL_W;
    id.max_tiles_y = SMALL_H;
    id.effective_seed = SEED;
    rc = tr_worldgen_sim_init(&sim, &id);
    check_i32(rc, TR_WG_OK, "secret init");
    if (rc != TR_WG_OK)
        return;
    {
        tr_world_t *world = &sim.owned_world;

        if (tr_world_alloc(world, SMALL_W, SMALL_H) != 0) {
            tr_worldgen_sim_free(&sim);
            g_fails++;
            fprintf(stderr, "FAIL secret world alloc\n");
            return;
        }
        tr_worldgen_sim_attach_world(&sim, world);
        sim.world_owned = 1;
    }
    memset(&ws, 0, sizeof(ws));
    sim.identity.remix = true;
    check_i32(tr_worldgen_pass_102_micro_biomes(&sim, &ws),
              TR_WG_ERR_UNIMPLEMENTED, "remix");
    sim.identity.remix = false;
    sim.identity.not_the_bees = true;
    check_i32(tr_worldgen_pass_102_micro_biomes(&sim, &ws),
              TR_WG_ERR_UNIMPLEMENTED, "notTheBees");
    tr_worldgen_sim_free(&sim);
}

int main(void)
{
    test_allocators();
    test_inval();
    test_secret();
    if (g_fails != 0) {
        fprintf(stderr, "FAIL unit checks fails=%d\n", g_fails);
        return 1;
    }
    printf("PASS unit micro biomes pass 102\n");
    return 0;
}
