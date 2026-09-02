#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "terraria/numeric.h"
#include "terraria/tables/tile_sets.h"
#include "terraria/tile_query.h"
#include "terraria/world.h"
#include "terraria/worldgen_place_3x2.h"
#include "terraria/worldgen_sim.h"

enum {
    SMALL_W = 32,
    SMALL_H = 32,
    OX = 10,
    OY = 10,
    SEED = 12345,
    ALTAR_CAP = 64
};

#define B031 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b031"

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

static const char *pick_path(const char *a, const char *b)
{
    FILE *f;

    f = fopen(a, "rb");
    if (f != NULL) {
        fclose(f);
        return a;
    }
    f = fopen(b, "rb");
    if (f != NULL) {
        fclose(f);
        return b;
    }
    return a;
}

static void fill_tables(tr_worldgen_sim_t *sim)
{
    int32_t i;

    for (i = 0; i < sim->tile_solid_len && i < TR_TILE_ID_COUNT_QUERY; i++)
        sim->tile_solid[i] = (uint8_t)tr_worldgen_tbl_solid(i);
    for (i = 0; i < sim->tile_solid_top_len && i < TR_TILE_ID_COUNT_QUERY; i++)
        sim->tile_solid_top[i] = (uint8_t)tr_worldgen_tbl_solid_top(i);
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

static size_t tid(const tr_world_t *w, int32_t x, int32_t y)
{
    return tr_tile_id(w, x, y);
}

static int boulder_type(void)
{
    int32_t i;

    for (i = 0; i < TR_TILE_SETS_COUNT; i++) {
        if (tr_tile_sets_boulders(i))
            return i;
    }
    return -1;
}

static void test_tokens(void)
{
    check(scan_tokens(pick_path("include/terraria/worldgen_place_3x2.h",
                                "hellstone/include/terraria/worldgen_place_3x2.h"))
              == 0,
          "place_3x2 header tokens");
    check(scan_tokens(pick_path("src/worldgen/place_multitile.c",
                                "hellstone/src/worldgen/place_multitile.c"))
              == 0,
          "place_multitile body tokens");
}

static void test_inval_secret_unknown(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    int placed;

    check_i32(tr_worldgen_place_3x2(NULL, OX, OY, 26, 0), TR_WG_ERR_INVAL,
              "null sim");
    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "setup");
    fill_all(&world, 0, 0);
    check_i32(tr_worldgen_place_3x2(&sim, OX, OY, 187, 0),
              TR_WG_ERR_UNIMPLEMENTED, "type 187 fail closed");
    check_i32(tr_worldgen_place_3x2(&sim, OX, OY, 1, 0),
              TR_WG_ERR_UNIMPLEMENTED, "type 1 fail closed");
    sim.identity.drunk = true;
    check_i32(tr_worldgen_place_3x2(&sim, OX, OY, 26, 0),
              TR_WG_ERR_UNIMPLEMENTED, "drunk");
    sim.identity.drunk = false;
    sim.identity.remix = true;
    check_i32(tr_worldgen_place_3x2(&sim, OX, OY, 26, 0),
              TR_WG_ERR_UNIMPLEMENTED, "remix");
    sim.identity.remix = false;
    placed = (int)world.tile_type[tid(&world, OX, OY)];
    check_i32(placed, 0, "unknown type did not mutate");
    teardown(&sim, &world);
}

static void place_support(tr_world_t *w, int32_t x, int32_t y)
{
    int32_t i;

    for (i = x - 1; i < x + 2; i++) {
        size_t id = tid(w, i, y + 1);

        w->tile_type[id] = 1;
        w->state[id].bits = TR_STATE_ACTIVE;
        w->state[id].frame_x = 0;
        w->state[id].frame_y = 0;
    }
}

static void test_place_styles(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    int16_t base;
    int32_t dx;
    int32_t dy;
    int32_t style;

    for (style = 0; style <= 1; style++) {
        check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "style setup");
        fill_all(&world, 0, 0);
        place_support(&world, OX, OY);
        check_i32(tr_worldgen_place_3x2(&sim, OX, OY, 26, style), TR_WG_OK,
                  "style rc");
        base = tr_i32_to_i16(54 * style);
        for (dx = -1; dx <= 1; dx++) {
            for (dy = -1; dy <= 0; dy++) {
                size_t id = tid(&world, OX + dx, OY + dy);
                int16_t want_x = (int16_t)(base + (int16_t)((dx + 1) * 18));
                int16_t want_y = (int16_t)((dy + 1) * 18);

                check_i32((int32_t)world.tile_type[id], 26, "altar type");
                check((world.state[id].bits & TR_STATE_ACTIVE) != 0,
                      "altar active");
                check_i32((int32_t)world.state[id].frame_x, (int32_t)want_x,
                          "altar fx");
                check_i32((int32_t)world.state[id].frame_y, (int32_t)want_y,
                          "altar fy");
            }
        }
        teardown(&sim, &world);
    }
}

static void test_reject_cases(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t world;
    int btype;
    size_t id;

    check(setup_dim(&sim, &world, SMALL_W, SMALL_H) == 0, "reject setup");
    fill_all(&world, 0, 0);
    check_i32(tr_worldgen_place_3x2(&sim, OX, OY, 26, 0), TR_WG_OK,
              "no support rc");
    check_i32((int32_t)world.tile_type[tid(&world, OX, OY)], 0, "no support");

    fill_all(&world, 0, 0);
    place_support(&world, OX, OY);
    id = tid(&world, OX, OY);
    world.state[id].bits = TR_STATE_ACTIVE;
    world.tile_type[id] = 1;
    check_i32(tr_worldgen_place_3x2(&sim, OX, OY, 26, 0), TR_WG_OK,
              "occupied rc");
    check_i32((int32_t)world.tile_type[tid(&world, OX - 1, OY - 1)], 0,
              "occupied no write");

    fill_all(&world, 0, 0);
    place_support(&world, OX, OY);
    btype = boulder_type();
    check(btype >= 0, "have boulder id");
    if (btype >= 0) {
        id = tid(&world, OX, OY + 1);
        world.tile_type[id] = (uint16_t)btype;
        world.state[id].bits = TR_STATE_ACTIVE;
        check_i32(tr_worldgen_place_3x2(&sim, OX, OY, 26, 0), TR_WG_OK,
                  "boulder rc");
        check_i32((int32_t)world.tile_type[tid(&world, OX, OY)], 0,
                  "boulder blocked");
    }

    fill_all(&world, 0, 0);
    check_i32(tr_worldgen_place_3x2(&sim, 2, OY, 26, 0), TR_WG_OK, "x<5 rc");
    check_i32((int32_t)world.tile_type[tid(&world, 2, OY)], 0, "x<5 no-op");
    teardown(&sim, &world);
}

typedef struct {
    int32_t x;
    int32_t y;
    int32_t style;
    uint16_t support_type[3];
    uint32_t support_bits[3];
    uint16_t want_type[6];
    int16_t want_fx[6];
    int16_t want_fy[6];
    uint32_t want_bits[6];
} altar_rec_t;

static int cell_index(int32_t dx, int32_t dy)
{
    return (dy + 1) * 3 + (dx + 1);
}

static int load_altars(altar_rec_t *out, int cap, int *n_out)
{
    tr_worldgen_identity_t id;
    tr_worldgen_sim_t sim;
    const tr_world_t *w;
    int32_t x;
    int32_t y;
    int n;
    int rc;

    *n_out = 0;
    tr_worldgen_identity_default(&id);
    rc = tr_worldgen_sim_init(&sim, &id);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL altar init %d\n", rc);
        return 0;
    }
    rc = tr_worldgen_load_boundary(&sim, B031);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL load b031 rc=%d\n", rc);
        tr_worldgen_sim_free(&sim);
        return 0;
    }
    w = sim.world;
    n = 0;
    for (x = 1; x < w->width - 1 && n < cap; x++) {
        for (y = 1; y < w->height - 1 && n < cap; y++) {
            size_t idc = tr_tile_id(w, x, y);
            int16_t fx;
            int32_t style;
            int32_t dx;
            altar_rec_t *r;

            if ((w->state[idc].bits & TR_STATE_ACTIVE) == 0)
                continue;
            if (w->tile_type[idc] != 26)
                continue;
            if (w->state[idc].frame_y != 18)
                continue;
            fx = w->state[idc].frame_x;
            if (fx != 18 && fx != 72)
                continue;
            style = (fx == 18) ? 0 : 1;
            r = &out[n];
            r->x = x;
            r->y = y;
            r->style = style;
            for (dx = -1; dx <= 1; dx++) {
                size_t sid = tr_tile_id(w, x + dx, y + 1);
                int k = dx + 1;

                r->support_type[k] = w->tile_type[sid];
                r->support_bits[k] = w->state[sid].bits;
            }
            for (dx = -1; dx <= 1; dx++) {
                int32_t dy;

                for (dy = -1; dy <= 0; dy++) {
                    size_t aid = tr_tile_id(w, x + dx, y + dy);
                    int idx = cell_index(dx, dy);

                    r->want_type[idx] = w->tile_type[aid];
                    r->want_fx[idx] = w->state[aid].frame_x;
                    r->want_fy[idx] = w->state[aid].frame_y;
                    r->want_bits[idx] = w->state[aid].bits;
                }
            }
            n++;
        }
    }
    *n_out = n;
    tr_worldgen_sim_free(&sim);
    return 1;
}

static void test_fixture_altars(void)
{
    altar_rec_t recs[ALTAR_CAP];
    int n;
    int i;
    int matched;

    if (!load_altars(recs, ALTAR_CAP, &n)) {
        g_fails++;
        return;
    }
    check(n > 0, "b031 has type-26 altars");
    matched = 0;
    for (i = 0; i < n; i++) {
        tr_worldgen_sim_t sim;
        tr_world_t world;
        int32_t dx;
        altar_rec_t *r = &recs[i];

        if (setup_dim(&sim, &world, SMALL_W, SMALL_H) != 0) {
            check(0, "fixture setup");
            return;
        }
        fill_all(&world, 0, 0);
        for (dx = -1; dx <= 1; dx++) {
            size_t sid = tid(&world, OX + dx, OY + 1);

            world.tile_type[sid] = r->support_type[dx + 1];
            world.state[sid].bits = r->support_bits[dx + 1];
        }
        check_i32(tr_worldgen_place_3x2(&sim, OX, OY, 26, r->style), TR_WG_OK,
                  "fixture place rc");
        for (dx = -1; dx <= 1; dx++) {
            int32_t dy;

            for (dy = -1; dy <= 0; dy++) {
                size_t id = tid(&world, OX + dx, OY + dy);
                int idx = cell_index(dx, dy);

                if (world.tile_type[id] != r->want_type[idx]
                    || world.state[id].frame_x != r->want_fx[idx]
                    || world.state[id].frame_y != r->want_fy[idx]
                    || (world.state[id].bits & TR_STATE_ACTIVE)
                           != (r->want_bits[idx] & TR_STATE_ACTIVE)) {
                    fprintf(stderr,
                            "FAIL altar fixture tile x=%d y=%d dx=%d dy=%d "
                            "type got=%u want=%u fx got=%d want=%d fy got=%d "
                            "want=%d\n",
                            (int)r->x, (int)r->y, (int)dx, (int)dy,
                            (unsigned)world.tile_type[id],
                            (unsigned)r->want_type[idx],
                            (int)world.state[id].frame_x, (int)r->want_fx[idx],
                            (int)world.state[id].frame_y, (int)r->want_fy[idx]);
                    g_fails++;
                } else {
                    matched++;
                }
            }
        }
        teardown(&sim, &world);
    }
    printf("place_3x2 fixture altars=%d tiles_matched=%d\n", n, matched);
}

int main(void)
{
    test_tokens();
    test_inval_secret_unknown();
    test_place_styles();
    test_reject_cases();
    test_fixture_altars();
    if (g_fails != 0) {
        fprintf(stderr, "FAIL place_3x2 fails=%d\n", g_fails);
        return 1;
    }
    printf("PASS unit place_3x2 type 26\n");
    return 0;
}
