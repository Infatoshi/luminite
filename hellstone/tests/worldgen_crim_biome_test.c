#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "terraria/rng_stream.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_crim_biome.h"
#include "terraria/worldgen_sim.h"

enum {
    SMALL_W = 256,
    SMALL_H = 256,
    START_W = 800,
    START_H = 500,
    SURF_Y = 50,
    ROCK_Y = 80,
    SEED = 12345,
    CX = 128,
    CY = 128,
    START_X = 400,
    START_J = 10,
    LAVA_LINE = 300,
    CALL_CAP = 524288,
    SITE_CS_VEL_X = 30000,
    SITE_CS_VEL_Y = 30001,
    SITE_CS_RADIUS = 30002,
    SITE_CE_RADIUS = 30025,
    SITE_CE_VY = 30026,
    SITE_CE_RAD_JIT = 30027,
    SITE_CV_RADIUS = 30028,
    SITE_CV_LEN = 30029,
    SITE_CV_RAD_JIT = 30030,
    SITE_CH_OUTER = 30033,
    SITE_CH_INNER = 30034
};

static int g_fails;
static tr_rng_call_t g_calls[CALL_CAP];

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

static void check_u64(uint64_t got, uint64_t want, const char *name)
{
    if (got != want) {
        fprintf(stderr, "FAIL %s got=%llu want=%llu\n", name,
                (unsigned long long)got, (unsigned long long)want);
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
        char nxt = (i + 1 < n) ? text[i + 1] : 0;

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
        if (state == 3) {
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
    }
    code[code_n] = 0;
    free(text);
    if (strstr(code, "malloc") != NULL || strstr(code, "calloc") != NULL
        || strstr(code, "realloc") != NULL
        || strstr(code, "aligned_alloc") != NULL
        || strstr(code, "posix_memalign") != NULL
        || strstr(code, "mmap") != NULL || strstr(code, "free") != NULL
        || strstr(code, "grow_") != NULL || strstr(code, "_grow") != NULL
        || strstr(code, "alloc_") != NULL || strstr(code, "_alloc") != NULL
        || strstr(code, "(*)(") != NULL || strstr(code, ")(*") != NULL) {
        fprintf(stderr, "FAIL allocator or indirect token in %s\n", path);
        free(code);
        return 1;
    }
    free(code);
    return 0;
}

static void fill_tables(tr_worldgen_sim_t *sim)
{
    int32_t i;

    for (i = 0; i < sim->tile_solid_len && i < TR_TILE_ID_COUNT_QUERY; i++)
        sim->tile_solid[i] = (uint8_t)tr_worldgen_tbl_solid(i);
    for (i = 0; i < sim->tile_solid_top_len && i < TR_TILE_ID_COUNT_QUERY; i++)
        sim->tile_solid_top[i] = (uint8_t)tr_worldgen_tbl_solid_top(i);
}

static void fill_all(tr_world_t *w, uint16_t type, int active)
{
    int32_t x;
    int32_t y;

    for (x = 0; x < w->width; x++) {
        for (y = 0; y < w->height; y++) {
            size_t id = tr_tile_id(w, x, y);

            w->tile_type[id] = type;
            w->wall_type[id] = 0;
            w->liquid[id].amount = 0;
            w->liquid[id].flags = 0;
            w->visibility[id] = 0;
            w->state[id].frame_x = 0;
            w->state[id].frame_y = 0;
            w->state[id].bits = active ? TR_STATE_ACTIVE : 0;
        }
    }
}

static int setup_dim(tr_worldgen_sim_t *sim, tr_world_t *world, int32_t width,
                     int32_t height)
{
    tr_worldgen_identity_t id;

    tr_worldgen_identity_default(&id);
    id.max_tiles_x = width;
    id.max_tiles_y = height;
    id.effective_seed = SEED;
    id.worldfile_seed = SEED;
    if (tr_worldgen_sim_init(sim, &id) != TR_WG_OK)
        return -1;
    if (tr_world_alloc(world, width, height) != 0) {
        tr_worldgen_sim_free(sim);
        return -1;
    }
    tr_worldgen_sim_attach_world(sim, world);
    fill_tables(sim);
    (void)tr_worldgen_sim_apply_prepare_defaults(sim);
    sim->generating_world = true;
    sim->gen = true;
    sim->no_tile_actions = true;
    sim->skip_framing_during_gen = false;
    sim->crimson = true;
    sim->heart_count = 0;
    sim->main_world_surface = (double)SURF_Y;
    sim->main_rock_layer = (double)ROCK_Y;
    sim->gen_world_surface = (double)SURF_Y;
    sim->gen_rock_layer = (double)ROCK_Y;
    sim->lava_line = LAVA_LINE;
    (void)tr_rng_stream_set_verify(&sim->gen_rand, g_calls, CALL_CAP);
    tr_rng_stream_seed(&sim->gen_rand, SEED);
    tr_rng_stream_seed(&sim->main_rand, SEED);
    return 0;
}

static void teardown(tr_worldgen_sim_t *sim, tr_world_t *world)
{
    tr_world_free(world);
    sim->world = NULL;
    tr_worldgen_sim_free(sim);
}

static tr_worldgen_crim_workspace_t *make_ws(void)
{
    return (tr_worldgen_crim_workspace_t *)calloc(
        1, sizeof(tr_worldgen_crim_workspace_t));
}

static int is_active(const tr_world_t *w, int32_t x, int32_t y)
{
    return (w->state[tr_tile_id(w, x, y)].bits & TR_STATE_ACTIVE) != 0;
}

static uint16_t ttype(const tr_world_t *w, int32_t x, int32_t y)
{
    return w->tile_type[tr_tile_id(w, x, y)];
}

static uint16_t twall(const tr_world_t *w, int32_t x, int32_t y)
{
    return w->wall_type[tr_tile_id(w, x, y)];
}

static void test_tokens(void)
{
    char *body;

    check(scan_tokens("hellstone/include/terraria/worldgen_crim_biome.h") == 0,
          "header closed tokens");
    check(scan_tokens("hellstone/src/worldgen/crim_biome.c") == 0,
          "body closed tokens");
    body = read_all("hellstone/src/worldgen/crim_biome.c");
    check(body != NULL, "read body");
    if (body != NULL) {
        check(strstr(body, "WorldGen.cs:55662") != NULL, "cite CrimStart");
        check(strstr(body, "WorldGen.cs:55870") != NULL, "cite CrimPlaceHearts");
        check(strstr(body, "WorldGen.cs:55911") != NULL, "cite CrimEnt");
        check(strstr(body, "WorldGen.cs:55946") != NULL, "cite CrimVein");
        check(strstr(body, "tr_worldgen_solid_tile") != NULL, "reuse SolidTile");
        check(strstr(body, "tr_worldgen_add_shadow_orb") != NULL,
              "uses AddShadowOrb owner");
        check(strstr(body, "203") != NULL, "crimstone 203");
        check(strstr(body, "83") != NULL, "crimson wall 83");
        free(body);
    }
}

static void test_inval_and_secret(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    tr_worldgen_crim_workspace_t *ws;
    tr_vec2d_t pos;
    tr_vec2d_t vel;

    pos.x = (double)CX;
    pos.y = (double)CY;
    vel.x = 1.5;
    vel.y = 1.5;
    check_i32(tr_worldgen_crim_start(NULL, 0, 0, NULL), TR_WG_ERR_INVAL,
              "start null sim");
    check_i32(tr_worldgen_crim_ent(NULL, pos, 1), TR_WG_ERR_INVAL,
              "ent null sim");
    check_i32(tr_worldgen_crim_vein(NULL, pos, vel, NULL), TR_WG_ERR_INVAL,
              "vein null sim");
    check_i32(tr_worldgen_crim_place_hearts(NULL, NULL), TR_WG_ERR_INVAL,
              "hearts null sim");
    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "secret setup");
    fill_all(&world, 1, 1);
    ws = make_ws();
    check(ws != NULL, "ws");
    check_i32(tr_worldgen_crim_start(&sim, CX, 8, NULL), TR_WG_ERR_INVAL,
              "start null ws");
    sim.identity.drunk = true;
    check_i32(tr_worldgen_crim_start(&sim, CX, 8, ws), TR_WG_ERR_UNIMPLEMENTED,
              "drunk start");
    check_i32(tr_worldgen_crim_ent(&sim, pos, 1), TR_WG_ERR_UNIMPLEMENTED,
              "drunk ent");
    sim.identity.drunk = false;
    sim.identity.remix = true;
    check_i32(tr_worldgen_crim_vein(&sim, pos, vel, ws),
              TR_WG_ERR_UNIMPLEMENTED, "remix vein");
    sim.identity.remix = false;
    sim.identity.zenith = true;
    check_i32(tr_worldgen_crim_place_hearts(&sim, ws), TR_WG_ERR_UNIMPLEMENTED,
              "zenith hearts");
    sim.identity.zenith = false;
    free(ws);
    teardown(&sim, &world);
}

static void test_crim_ent_sequence(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    tr_vec2d_t pos;
    int32_t x;
    int rc;
    int cleared = 0;
    int still_203 = 0;

    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "ent setup");
    fill_all(&world, 1, 1);
    {
        int32_t bx;
        int32_t by;

        for (bx = CX - 18; bx <= CX + 18; bx++) {
            for (by = CY - 12; by <= CY + 12; by++) {
                size_t id = tr_tile_id(&world, bx, by);

                world.tile_type[id] = (uint16_t)TR_CRIM_TILE;
                world.state[id].bits |= TR_STATE_ACTIVE;
            }
        }
    }
    pos.x = (double)CX;
    pos.y = (double)CY;
    rc = tr_worldgen_crim_ent(&sim, pos, 1);
    check_i32(rc, TR_WG_OK, "ent rc");
    check(sim.gen_rand.call_count >= 3, "ent draws radius vy jit");
    if (sim.gen_rand.call_count >= 3) {
        check_u64((uint64_t)g_calls[0].site, (uint64_t)SITE_CE_RADIUS,
                  "ent draw0 Next(6,11)");
        check_i32(g_calls[0].op, TR_RNG_OP_NEXT_RANGE, "ent draw0 op");
        check_i32(g_calls[0].arg0, 6, "ent draw0 min");
        check_i32(g_calls[0].arg1, 11, "ent draw0 max");
        check_u64((uint64_t)g_calls[1].site, (uint64_t)SITE_CE_VY,
                  "ent draw1 Next(-20,0)");
        check_i32(g_calls[1].arg0, -20, "ent draw1 min");
        check_i32(g_calls[1].arg1, 0, "ent draw1 max");
        check_u64((uint64_t)g_calls[2].site, (uint64_t)SITE_CE_RAD_JIT,
                  "ent draw2 Next(-10,11)");
        check_i32(g_calls[2].arg0, -10, "ent draw2 min");
        check_i32(g_calls[2].arg1, 11, "ent draw2 max");
    }
    for (x = 0; x < world.width; x++) {
        int32_t y;

        for (y = 0; y < world.height; y++) {
            if (ttype(&world, x, y) == (uint16_t)TR_CRIM_TILE
                && !is_active(&world, x, y))
                cleared++;
            if (ttype(&world, x, y) == (uint16_t)TR_CRIM_TILE
                && is_active(&world, x, y))
                still_203++;
        }
    }
    check(cleared > 0, "ent deactivated crimstone");
    check(still_203 > 0, "ent left some crimstone");
    check_i32((int32_t)sim.main_rand.draw_count, 0, "ent unused Main.rand");
    teardown(&sim, &world);
}

static void test_crim_vein_heart(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    tr_worldgen_crim_workspace_t *ws;
    tr_vec2d_t pos;
    tr_vec2d_t vel;
    int32_t x;
    int rc;
    int stone = 0;
    int wall = 0;
    int hollow = 0;

    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "vein setup");
    fill_all(&world, 1, 1);
    ws = make_ws();
    check(ws != NULL, "vein ws");
    pos.x = (double)CX;
    pos.y = 48.0;
    vel.x = 0.15;
    vel.y = 1.7;
    rc = tr_worldgen_crim_vein(&sim, pos, vel, ws);
    check_i32(rc, TR_WG_OK, "vein rc");
    check_i32(sim.heart_count, 1, "vein heartCount++");
    check(sim.gen_rand.call_count >= 3, "vein draws radius len jit");
    if (sim.gen_rand.call_count >= 3) {
        check_u64((uint64_t)g_calls[0].site, (uint64_t)SITE_CV_RADIUS,
                  "vein draw0 Next(15,26)");
        check_i32(g_calls[0].arg0, 15, "vein draw0 min");
        check_i32(g_calls[0].arg1, 26, "vein draw0 max");
        check_u64((uint64_t)g_calls[1].site, (uint64_t)SITE_CV_LEN,
                  "vein draw1 Next(100,150)");
        check_i32(g_calls[1].arg0, 100, "vein draw1 min");
        check_i32(g_calls[1].arg1, 150, "vein draw1 max");
        check_u64((uint64_t)g_calls[2].site, (uint64_t)SITE_CV_RAD_JIT,
                  "vein draw2 Next(-50,51)");
    }
    for (x = 0; x < world.width; x++) {
        int32_t y;

        for (y = 0; y < world.height; y++) {
            if (ttype(&world, x, y) == (uint16_t)TR_CRIM_TILE
                && is_active(&world, x, y))
                stone++;
            if (twall(&world, x, y) == (uint16_t)TR_CRIM_WALL)
                wall++;
            if (twall(&world, x, y) == (uint16_t)TR_CRIM_WALL
                && !is_active(&world, x, y))
                hollow++;
        }
    }
    check(stone > 0, "vein wrote crimstone 203");
    check(wall > 0, "vein wrote wall 83");
    check(hollow > 0, "vein hollowed core");
    check(ws->heart_x[0] >= 0 && ws->heart_x[0] < SMALL_W, "heart x in world");
    check(ws->heart_y[0] >= 0 && ws->heart_y[0] < SMALL_H, "heart y in world");
    check_i32((int32_t)sim.main_rand.draw_count, 0, "vein unused Main.rand");
    free(ws);
    teardown(&sim, &world);
}

static void test_place_hearts_orb(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    tr_worldgen_crim_workspace_t *ws;
    int rc;
    int stone = 0;
    int orbs = 0;
    size_t id;

    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "hearts setup");
    fill_all(&world, 1, 1);
    ws = make_ws();
    check(ws != NULL, "hearts ws");
    sim.heart_count = 1;
    ws->heart_x[0] = CX;
    ws->heart_y[0] = CY;
    sim.crimson = true;
    rc = tr_worldgen_crim_place_hearts(&sim, ws);
    check_i32(rc, TR_WG_OK, "hearts rc");
    check(sim.gen_rand.call_count >= 2, "hearts outer then inner");
    if (sim.gen_rand.call_count >= 2) {
        check_u64((uint64_t)g_calls[0].site, (uint64_t)SITE_CH_OUTER,
                  "hearts draw0 Next(16,21)");
        check_i32(g_calls[0].arg0, 16, "hearts draw0 min");
        check_i32(g_calls[0].arg1, 21, "hearts draw0 max");
        check_u64((uint64_t)g_calls[1].site, (uint64_t)SITE_CH_INNER,
                  "hearts draw1 Next(10,14)");
        check_i32(g_calls[1].arg0, 10, "hearts draw1 min");
        check_i32(g_calls[1].arg1, 14, "hearts draw1 max");
    }
    id = tr_tile_id(&world, CX, CY);
    check(twall(&world, CX, CY) == (uint16_t)TR_CRIM_WALL, "heart core wall");
    check(!is_active(&world, CX, CY)
              || world.tile_type[id] == (uint16_t)TR_CRIM_ORB_TILE,
          "heart core hollow or orb");
    {
        int32_t x;

        for (x = 0; x < world.width; x++) {
            int32_t y;

            for (y = 0; y < world.height; y++) {
                if (ttype(&world, x, y) == (uint16_t)TR_CRIM_TILE
                    && is_active(&world, x, y))
                    stone++;
                if (ttype(&world, x, y) == (uint16_t)TR_CRIM_ORB_TILE
                    && is_active(&world, x, y))
                    orbs++;
            }
        }
    }
    check(stone > 0, "hearts placed crimstone ring");
    check_i32(orbs, 4, "AddShadowOrb 2x2");
    check_i32((int32_t)world.state[tr_tile_id(&world, CX - 1, CY - 1)].frame_x,
              36, "crimson orb frameX 36");
    check_i32((int32_t)sim.main_rand.draw_count, 0, "hearts unused Main.rand");
    free(ws);
    teardown(&sim, &world);
}

static void test_crim_start_synthetic(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    tr_worldgen_crim_workspace_t *ws;
    tr_worldgen_crim_workspace_t *ws2;
    int rc;
    int stone = 0;
    int wall = 0;
    uint64_t draws;
    uint64_t state;
    int32_t x;

    check(setup_dim(&sim, &world, START_W, START_H) == 0, "start setup");
    fill_all(&world, 0, 1);
    for (x = 0; x < world.width; x++) {
        int32_t y;

        for (y = 0; y < SURF_Y; y++)
            world.state[tr_tile_id(&world, x, y)].bits &= ~TR_STATE_ACTIVE;
    }
    ws = make_ws();
    check(ws != NULL, "start ws");
    rc = tr_worldgen_crim_start(&sim, START_X, START_J, ws);
    check_i32(rc, TR_WG_OK, "start rc");
    check(sim.heart_count >= 5 && sim.heart_count <= 8, "vein count Next(5,9)");
    check(sim.gen_rand.call_count >= 3, "start vel then radius");
    if (sim.gen_rand.call_count >= 3) {
        check_u64((uint64_t)g_calls[0].site, (uint64_t)SITE_CS_VEL_X,
                  "start draw0 Next(-20,21)");
        check_i32(g_calls[0].arg0, -20, "start draw0 min");
        check_i32(g_calls[0].arg1, 21, "start draw0 max");
        check_u64((uint64_t)g_calls[1].site, (uint64_t)SITE_CS_VEL_Y,
                  "start draw1 Next(20,201)");
        check_i32(g_calls[1].arg0, 20, "start draw1 min");
        check_i32(g_calls[1].arg1, 201, "start draw1 max");
        check_u64((uint64_t)g_calls[2].site, (uint64_t)SITE_CS_RADIUS,
                  "start draw2 Next(15,26)");
        check_i32(g_calls[2].arg0, 15, "start draw2 min");
        check_i32(g_calls[2].arg1, 26, "start draw2 max");
    }
    for (x = 0; x < world.width; x++) {
        int32_t y;

        for (y = 0; y < world.height; y++) {
            if (ttype(&world, x, y) == (uint16_t)TR_CRIM_TILE
                && is_active(&world, x, y))
                stone++;
            if (twall(&world, x, y) == (uint16_t)TR_CRIM_WALL)
                wall++;
        }
    }
    check(stone > 0, "start wrote crimstone");
    check(wall > 0, "start wrote crimson wall");
    check_i32((int32_t)sim.main_rand.draw_count, 0, "start unused Main.rand");
    draws = sim.gen_rand.draw_count;
    state = tr_rng_state_digest(&sim.gen_rand);
    check(draws > 0, "start consumed genRand");
    fprintf(stderr, "INFO crim_start gen_draws=%llu gen_state=%016llx\n",
            (unsigned long long)draws, (unsigned long long)state);
    teardown(&sim, &world);

    check(setup_dim(&sim, &world, START_W, START_H) == 0, "start2 setup");
    fill_all(&world, 0, 1);
    for (x = 0; x < world.width; x++) {
        int32_t y;

        for (y = 0; y < SURF_Y; y++)
            world.state[tr_tile_id(&world, x, y)].bits &= ~TR_STATE_ACTIVE;
    }
    ws2 = make_ws();
    check(ws2 != NULL, "start2 ws");
    rc = tr_worldgen_crim_start(&sim, START_X, START_J, ws2);
    check_i32(rc, TR_WG_OK, "start2 rc");
    check_u64(sim.gen_rand.draw_count, draws, "start deterministic draws");
    check_u64(tr_rng_state_digest(&sim.gen_rand), state,
              "start deterministic state");
    free(ws);
    free(ws2);
    teardown(&sim, &world);
}

int main(void)
{
    test_tokens();
    test_inval_and_secret();
    test_crim_ent_sequence();
    test_crim_vein_heart();
    test_place_hearts_orb();
    test_crim_start_synthetic();
    if (g_fails != 0) {
        fprintf(stderr, "FAIL crim biome fails=%d\n", g_fails);
        return 1;
    }
    printf("PASS unit crim biome\n");
    return 0;
}
