#include <stdio.h>
#include <string.h>

#include "terraria/numeric.h"
#include "terraria/world.h"
#include "terraria/worldgen_sand_patches.h"

#define B004 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b004/manifest.json"
#define B005 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b005/manifest.json"

enum {
    SITE_SP_X = 400,
    SITE_SP_Y = 401,
    SITE_SP_Y_REMIX = 402,
    SITE_SP_STRENGTH = 403,
    SITE_SP_STEPS = 404,
    SITE_TR_VEL_X = 805,
    UNIT_CALL_CAP = 4096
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

static void check_u64(uint64_t got, uint64_t want, const char *name)
{
    if (got != want) {
        fprintf(stderr, "FAIL %s got=%llu want=%llu\n", name,
                (unsigned long long)got, (unsigned long long)want);
        g_fails++;
    }
}

static void print_rng(const char *tag, const tr_worldgen_sim_t *sim)
{
    printf("%s gen_draws=%llu main_draws=%llu gen_state=%016llx "
           "main_state=%016llx gen_transcript=%016llx main_transcript=%016llx "
           "overflow=%d\n",
           tag,
           (unsigned long long)sim->gen_rand.draw_count,
           (unsigned long long)sim->main_rand.draw_count,
           (unsigned long long)tr_rng_state_digest(&sim->gen_rand),
           (unsigned long long)tr_rng_state_digest(&sim->main_rand),
           (unsigned long long)sim->gen_rand.digest,
           (unsigned long long)sim->main_rand.digest,
           sim->gen_rand.overflow || sim->main_rand.overflow);
}

static void seed_pass_streams(tr_worldgen_sim_t *sim)
{
    int32_t seed = sim->identity.effective_seed;
    if (sim->verify) {
        (void)tr_rng_stream_set_verify(&sim->gen_rand, sim->gen_calls,
                                       TR_WG_RNG_CALL_CAP);
        (void)tr_rng_stream_set_verify(&sim->main_rand, sim->main_calls,
                                       TR_WG_RNG_CALL_CAP);
    }
    tr_rng_stream_seed(&sim->gen_rand, seed);
    tr_rng_stream_seed(&sim->main_rand, seed);
}

static size_t tid(const tr_world_t *w, int32_t x, int32_t y)
{
    return tr_tile_id(w, x, y);
}

static int is_active(const tr_world_t *w, int32_t x, int32_t y)
{
    return (w->state[tid(w, x, y)].bits & TR_STATE_ACTIVE) != 0;
}

static void set_tile(tr_world_t *w, int32_t x, int32_t y, uint16_t type, int active)
{
    size_t id = tid(w, x, y);
    w->tile_type[id] = type;
    if (active)
        w->state[id].bits |= TR_STATE_ACTIVE;
    else
        w->state[id].bits &= ~TR_STATE_ACTIVE;
}

static void fill(tr_world_t *w, uint16_t type, int active)
{
    int32_t x;
    int32_t y;
    for (x = 0; x < w->width; x++) {
        for (y = 0; y < w->height; y++)
            set_tile(w, x, y, type, active);
    }
}

static int32_t count_type(const tr_world_t *w, uint16_t type)
{
    int32_t x;
    int32_t y;
    int32_t n = 0;
    for (x = 0; x < w->width; x++) {
        for (y = 0; y < w->height; y++) {
            if (w->tile_type[tid(w, x, y)] == type)
                n++;
        }
    }
    return n;
}

static int32_t count_active(const tr_world_t *w)
{
    int32_t x;
    int32_t y;
    int32_t n = 0;
    for (x = 0; x < w->width; x++) {
        for (y = 0; y < w->height; y++) {
            if (is_active(w, x, y))
                n++;
        }
    }
    return n;
}

static uint32_t count_site(const tr_rng_stream_t *s, uint32_t site)
{
    uint64_t i;
    uint32_t n = 0;
    uint64_t cap = s->call_count;
    if (s->calls == NULL)
        return 0;
    if (cap > s->call_cap)
        cap = s->call_cap;
    for (i = 0; i < cap; i++) {
        if (s->calls[i].site == site)
            n++;
    }
    return n;
}

static const tr_rng_call_t *first_site(const tr_rng_stream_t *s, uint32_t site)
{
    uint64_t i;
    uint64_t cap = s->call_count;
    if (s->calls == NULL)
        return NULL;
    if (cap > s->call_cap)
        cap = s->call_cap;
    for (i = 0; i < cap; i++) {
        if (s->calls[i].site == site)
            return &s->calls[i];
    }
    return NULL;
}

static int remix_reject_used_classic_y(const tr_rng_stream_t *s)
{
    uint64_t i;
    uint64_t cap = s->call_count;
    if (s->calls == NULL)
        return 0;
    if (cap > s->call_cap)
        cap = s->call_cap;
    for (i = 0; i + 2 < cap; i++) {
        if (s->calls[i].site == SITE_SP_Y_REMIX
            && s->calls[i + 1].site == SITE_SP_X
            && s->calls[i + 2].site == SITE_SP_Y)
            return 1;
    }
    return 0;
}

static void setup_unit(tr_worldgen_sim_t *sim, tr_world_t *w, int32_t width,
                       int32_t height, int32_t seed, tr_rng_call_t *calls)
{
    memset(sim, 0, sizeof(*sim));
    memset(w, 0, sizeof(*w));
    check(tr_world_alloc(w, width, height) == 0, "unit world alloc");
    sim->world = w;
    sim->identity.effective_seed = seed;
    sim->identity.max_tiles_x = width;
    sim->identity.max_tiles_y = height;
    sim->identity.dedicated_server = true;
    sim->main_world_surface = 20.0;
    sim->main_rock_layer = 40.0;
    sim->water_line = 25;
    sim->lava_line = 50;
    tr_rng_stream_init(&sim->gen_rand, (uint8_t)TR_RNG_STREAM_GEN);
    tr_rng_stream_init(&sim->main_rand, (uint8_t)TR_RNG_STREAM_MAIN);
    (void)tr_rng_stream_set_verify(&sim->gen_rand, calls, UNIT_CALL_CAP);
    tr_rng_stream_seed(&sim->gen_rand, seed);
    tr_rng_stream_seed(&sim->main_rand, seed);
}

static void test_units(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    tr_rng_call_t calls[UNIT_CALL_CAP];
    const tr_rng_call_t *c;
    int32_t want_classic;
    int32_t sand;
    int seed;

    check(tr_worldgen_sand_patches(NULL) == TR_WG_ERR_INVAL, "null sim");

    want_classic = tr_f64_to_i32(200.0 * 0.013);
    check_i32(want_classic, 2, "classic count 200 * 0.013");
    check_i32(tr_f64_to_i32(76.0 * 0.013), 0, "classic count 76 truncates to 0");
    check_i32(want_classic / 4, 0, "remix divides count 2 to 0");
    check_i32(tr_f64_to_i32(400.0 * 0.013) / 4, 1, "remix divides count 5 to 1");
    check_i32(tr_f64_to_i32(4200.0 * 0.013), 54, "classic count 4200 * 0.013");

    setup_unit(&sim, &w, 77, 80, 12345, calls);
    fill(&w, 0, 1);
    check(tr_worldgen_sand_patches(&sim) == TR_WG_OK, "classic one-patch rc");
    check_u64(sim.main_rand.draw_count, 0, "classic main_rand unused");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_SP_STRENGTH), 1,
              "classic one strength draw");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_SP_STEPS), 1,
              "classic one steps draw");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_SP_Y_REMIX), 0,
              "classic skips remix Y");
    c = first_site(&sim.gen_rand, SITE_SP_Y);
    check(c != NULL, "classic Y present");
    if (c != NULL) {
        check_i32(c->arg0, 20, "classic Y min (int)worldSurface");
        check_i32(c->arg1, 40, "classic Y max (int)rockLayer");
    }
    c = first_site(&sim.gen_rand, SITE_SP_STRENGTH);
    check(c != NULL && c->arg0 == 15 && c->arg1 == 70, "strength Next(15,70)");
    c = first_site(&sim.gen_rand, SITE_SP_STEPS);
    check(c != NULL && c->arg0 == 20 && c->arg1 == 130, "steps Next(20,130)");
    check(first_site(&sim.gen_rand, SITE_TR_VEL_X) != NULL,
          "classic calls TileRunner");
    sand = count_type(&w, 53);
    check(sand > 0, "classic writes sand type 53");
    tr_world_free(&w);

    setup_unit(&sim, &w, 77, 80, 9, calls);
    fill(&w, 1, 0);
    check(tr_worldgen_sand_patches(&sim) == TR_WG_OK, "inactive addTile rc");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_SP_STRENGTH), 1,
              "width 77 one patch");
    check_i32(count_active(&w), 0, "addTile false leaves inactive");
    check(count_type(&w, 53) > 0, "overRide still writes type 53");
    tr_world_free(&w);

    setup_unit(&sim, &w, 200, 80, 12345, calls);
    sim.identity.remix = true;
    fill(&w, 0, 1);
    check(tr_worldgen_sand_patches(&sim) == TR_WG_OK, "remix zero-count rc");
    check_u64(sim.gen_rand.draw_count, 0, "remix count 0 draws nothing");
    check_i32(count_type(&w, 53), 0, "remix count 0 writes no sand");
    tr_world_free(&w);

    setup_unit(&sim, &w, 400, 800, 12345, calls);
    sim.identity.remix = true;
    sim.main_world_surface = 200.0;
    sim.main_rock_layer = 300.0;
    fill(&w, 0, 1);
    check(tr_worldgen_sand_patches(&sim) == TR_WG_OK, "remix one-patch rc");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_SP_STRENGTH), 1,
              "remix one patch");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_SP_Y_REMIX), 1,
              "remix draws Y once before reject");
    c = first_site(&sim.gen_rand, SITE_SP_Y);
    check(c != NULL, "remix still draws unused classic Y");
    if (c != NULL) {
        check_i32(c->arg0, 200, "remix unused classic Y min");
        check_i32(c->arg1, 300, "remix unused classic Y max");
    }
    c = first_site(&sim.gen_rand, SITE_SP_Y_REMIX);
    check(c != NULL, "remix Y present");
    if (c != NULL) {
        check_i32(c->arg0, 200, "remix Y min (int)rockLayer-100");
        check_i32(c->arg1, 450, "remix Y max maxTilesY-350");
    }
    check(count_site(&sim.gen_rand, SITE_TR_VEL_X) == 1,
          "remix calls TileRunner once");
    tr_world_free(&w);

    for (seed = 1; seed <= 200; seed++) {
        setup_unit(&sim, &w, 400, 800, seed, calls);
        sim.identity.remix = true;
        sim.main_world_surface = 200.0;
        sim.main_rock_layer = 300.0;
        fill(&w, 0, 1);
        check(tr_worldgen_sand_patches(&sim) == TR_WG_OK, "remix reject hunt rc");
        if (remix_reject_used_classic_y(&sim.gen_rand)) {
            check(count_site(&sim.gen_rand, SITE_SP_Y_REMIX) == 1,
                  "reject does not resample remix Y");
            tr_world_free(&w);
            break;
        }
        tr_world_free(&w);
        if (seed == 200)
            check(0, "remix reject loop never resampled classic Y");
    }
}

static const char *blame_mismatch(const char *diag, const tr_worldgen_sim_t *sim)
{
    uint32_t patches = count_site(&sim->gen_rand, SITE_SP_STRENGTH);
    uint32_t runners = count_site(&sim->gen_rand, SITE_TR_VEL_X);
    if (strstr(diag, "mismatch tile") != NULL) {
        if (patches != 54u || runners == 0u)
            return "pass 4";
        return "terrain_runners";
    }
    if (strstr(diag, "WorldGen._genRand") != NULL
        || strstr(diag, "Main._rand") != NULL) {
        if (patches != 54u)
            return "pass 4";
        return "terrain_runners";
    }
    return "pass 4";
}

int main(void)
{
    tr_worldgen_identity_t id;
    tr_worldgen_sim_t sim;
    int rc;
    char diag[512];
    FILE *diagf;

    if (tr_worldgen_matcher_selftest(stderr) != TR_WG_OK)
        return 1;

    test_units();
    if (g_fails != 0) {
        fprintf(stderr, "FAIL sand_patches unit checks fails=%d\n", g_fails);
        return 1;
    }
    printf("PASS sand_patches unit classic and remix\n");

    tr_worldgen_identity_default(&id);
    rc = tr_worldgen_sim_init(&sim, &id);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL sand_patches init %d\n", rc);
        return 1;
    }

    rc = tr_worldgen_load_boundary(&sim, B004);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL sand_patches load b004 rc=%d\n", rc);
        tr_worldgen_sim_free(&sim);
        return 1;
    }

    seed_pass_streams(&sim);
    sim.last_pass_id = 4;
    rc = tr_worldgen_sand_patches(&sim);
    if (rc != 0) {
        fprintf(stderr, "FAIL sand_patches pass rc=%d\n", rc);
        tr_worldgen_sim_free(&sim);
        return 1;
    }

    print_rng("sand_patches after pass", &sim);

    memset(diag, 0, sizeof(diag));
    diagf = tmpfile();
    if (diagf == NULL) {
        fprintf(stderr, "FAIL sand_patches tmpfile\n");
        tr_worldgen_sim_free(&sim);
        return 1;
    }
    rc = tr_worldgen_match_boundary(&sim, B005, diagf);
    rewind(diagf);
    if (fgets(diag, (int)sizeof(diag), diagf) == NULL)
        diag[0] = '\0';
    rewind(diagf);
    {
        char line[512];
        while (fgets(line, (int)sizeof(line), diagf) != NULL)
            fputs(line, stderr);
    }
    fclose(diagf);

    if (rc != TR_WG_OK) {
        const char *blame = blame_mismatch(diag, &sim);
        fprintf(stderr,
                "FAIL sand_patches b004->b005 rc=%d first field above blame=%s\n",
                rc, blame);
        print_rng("sand_patches mismatch", &sim);
        tr_worldgen_sim_free(&sim);
        return 1;
    }

    printf("PASS sand_patches b004->b005 ");
    print_rng("sand_patches", &sim);
    tr_worldgen_sim_free(&sim);
    return 0;
}
