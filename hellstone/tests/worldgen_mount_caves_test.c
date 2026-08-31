#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "terraria/numeric.h"
#include "terraria/world.h"
#include "terraria/worldgen_mount_caves.h"

#define B006 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b006"
#define B007 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b007"

enum {
    SITE_MC_X = 600,
    SITE_MT_NUM = 830,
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

static void print_rng(const char *tag, const tr_worldgen_sim_t *sim)
{
    printf("%s gen_draws=%llu main_draws=%llu gen_state=%016llx "
           "main_state=%016llx gen_transcript=%016llx main_transcript=%016llx "
           "overflow=%d native_pin_not_oracle_rng_transcript\n",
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

static void set_row(tr_world_t *w, int32_t y, uint16_t type, int active)
{
    int32_t x;
    for (x = 0; x < w->width; x++)
        set_tile(w, x, y, type, active);
}

static void make_placeable(tr_worldgen_sim_t *sim, tr_world_t *w)
{
    sim->main_world_surface = 50.0;
    fill(w, 0, 0);
    set_row(w, 25, 0, 1);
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
    sim->m_cave_cap = TR_WG_MCAVE_CAP;
    sim->m_cave_x = (int32_t *)calloc((size_t)TR_WG_MCAVE_CAP, sizeof(int32_t));
    sim->m_cave_y = (int32_t *)calloc((size_t)TR_WG_MCAVE_CAP, sizeof(int32_t));
    check(sim->m_cave_x != NULL && sim->m_cave_y != NULL, "unit mCave alloc");
    tr_rng_stream_init(&sim->gen_rand, (uint8_t)TR_RNG_STREAM_GEN);
    tr_rng_stream_init(&sim->main_rand, (uint8_t)TR_RNG_STREAM_MAIN);
    (void)tr_rng_stream_set_verify(&sim->gen_rand, calls, UNIT_CALL_CAP);
    tr_rng_stream_seed(&sim->gen_rand, seed);
    tr_rng_stream_seed(&sim->main_rand, seed);
}

static void free_unit(tr_worldgen_sim_t *sim, tr_world_t *w)
{
    free(sim->m_cave_x);
    free(sim->m_cave_y);
    sim->m_cave_x = NULL;
    sim->m_cave_y = NULL;
    tr_world_free(w);
}

static void test_units(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    tr_rng_call_t calls[UNIT_CALL_CAP];
    const tr_rng_call_t *c;
    int32_t i;
    int32_t *hold;
    uint64_t draws;

    check(tr_worldgen_pass_mount_caves(NULL) == TR_WG_ERR_INVAL, "null sim");

    check_i32(tr_f64_to_i32(4200.0 * 0.001), 4,
              "native pin classic count 4200 * 0.001");
    check_i32(tr_f64_to_i32((double)tr_f64_to_i32(4200.0 * 0.001) * 1.5), 6,
              "native pin remix count (int)(4 * 1.5)");
    check_i32(tr_f64_to_i32(6400.0 * 0.001), 6,
              "native pin classic count 6400 * 0.001");
    check_i32(tr_f64_to_i32((double)6 * 1.5), 9,
              "native pin remix count (int)(6 * 1.5)");
    check_i32(tr_f64_to_i32(8400.0 * 0.001), 8,
              "native pin classic count 8400 * 0.001");
    check_i32(tr_f64_to_i32((double)8 * 1.5), 12,
              "native pin remix count (int)(8 * 1.5)");
    check_i32(tr_f64_to_i32(1000.0 * 0.001), 1,
              "native pin classic count 1000 * 0.001");
    check_i32(tr_f64_to_i32(999.0 * 0.001), 0,
              "native pin classic count 999 truncates to 0");
    check_i32(4200 / 2 - 90, 2010, "native pin spawn-band lo 4200/2-90");
    check_i32(4200 / 2 + 90, 2190, "native pin spawn-band hi 4200/2+90");
    check_i32(4200 / 5, 840, "native pin retry cap 4200/5");
    check_i32(tr_f64_to_i32(4200.0 * 0.25), 1050, "native pin X min 0.25");
    check_i32(tr_f64_to_i32(4200.0 * 0.75), 3150, "native pin X max 0.75");

    setup_unit(&sim, &w, 1000, 40, 12345, calls);
    fill(&w, 0, 1);
    sim.num_mcaves = 3;
    sim.m_cave_x[0] = 42;
    sim.m_cave_y[0] = 7;
    draws = sim.gen_rand.draw_count;
    hold = sim.m_cave_x;
    sim.m_cave_x = NULL;
    check(tr_worldgen_pass_mount_caves(&sim) == TR_WG_ERR_INVAL,
          "null m_cave_x");
    check(sim.gen_rand.draw_count == draws, "null m_cave_x no RNG");
    check_i32(sim.num_mcaves, 3, "null m_cave_x no clear");
    check_i32(hold[0], 42, "null m_cave_x no write");
    sim.m_cave_x = hold;
    hold = sim.m_cave_y;
    sim.m_cave_y = NULL;
    check(tr_worldgen_pass_mount_caves(&sim) == TR_WG_ERR_INVAL,
          "null m_cave_y");
    check(sim.gen_rand.draw_count == draws, "null m_cave_y no RNG");
    check_i32(sim.num_mcaves, 3, "null m_cave_y no clear");
    sim.m_cave_y = hold;
    sim.m_cave_cap = 0;
    check(tr_worldgen_pass_mount_caves(&sim) == TR_WG_ERR_INVAL, "cap 0");
    check(sim.gen_rand.draw_count == draws, "cap 0 no RNG");
    check_i32(sim.num_mcaves, 3, "cap 0 no clear");
    check_i32(sim.m_cave_x[0], 42, "cap 0 no write");
    sim.m_cave_cap = -5;
    check(tr_worldgen_pass_mount_caves(&sim) == TR_WG_ERR_INVAL,
          "cap negative");
    check(sim.gen_rand.draw_count == draws, "cap negative no RNG");
    check_i32(sim.num_mcaves, 3, "cap negative no clear");
    sim.m_cave_cap = TR_WG_MCAVE_CAP;
    free_unit(&sim, &w);

    setup_unit(&sim, &w, 999, 40, 12345, calls);
    fill(&w, 0, 1);
    check(tr_worldgen_pass_mount_caves(&sim) == TR_WG_OK,
          "native pin width 999 count 0 rc");
    check_i32(sim.num_mcaves, 0, "native pin width 999 places none");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_MC_X), 0,
              "native pin width 999 no X draws");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_MT_NUM), 0,
              "native pin width 999 does not call Mountinater");
    free_unit(&sim, &w);

    setup_unit(&sim, &w, 1000, 80, 12345, calls);
    make_placeable(&sim, &w);
    check(tr_worldgen_pass_mount_caves(&sim) == TR_WG_OK,
          "native pin width 1000 rc");
    c = first_site(&sim.gen_rand, SITE_MC_X);
    check(c != NULL, "native pin width 1000 X present");
    if (c != NULL) {
        check_i32(c->arg0, 250, "native pin X min (int)(1000*0.25)");
        check_i32(c->arg1, 750, "native pin X max (int)(1000*0.75)");
    }
    check(count_site(&sim.gen_rand, SITE_MT_NUM) >= 1u
          && sim.num_mcaves == 1,
          "native pin Mountinater called when a cave is kept");
    check(sim.main_rand.draw_count == 0, "native pin main_rand unused");
    free_unit(&sim, &w);

    setup_unit(&sim, &w, 1000, 80, 12345, calls);
    sim.identity.remix = true;
    make_placeable(&sim, &w);
    check(tr_worldgen_pass_mount_caves(&sim) == TR_WG_OK,
          "native pin remix width 1000 rc");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_MC_X), 1,
              "native pin remix count 1 draws X once, no spawn-band resample");
    free_unit(&sim, &w);

    setup_unit(&sim, &w, 1000, 80, 7, calls);
    sim.identity.remix = true;
    make_placeable(&sim, &w);
    set_row(&w, 25, 53, 1);
    check(tr_worldgen_pass_mount_caves(&sim) == TR_WG_OK,
          "native pin sand nearby skips placement");
    check_i32(sim.num_mcaves, 0, "native pin sand nearby places none");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_MT_NUM), 0,
              "native pin sand nearby does not call Mountinater");
    free_unit(&sim, &w);

    setup_unit(&sim, &w, 1000, 40, 12345, calls);
    sim.identity.remix = true;
    fill(&w, 0, 1);
    check(tr_worldgen_pass_mount_caves(&sim) == TR_WG_ERR_RANGE,
          "sand_nearby OOB y returns RANGE");
    check_i32(sim.num_mcaves, 0, "OOB does not append");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_MT_NUM), 0,
              "OOB does not call Mountinater");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_MC_X), 1,
              "OOB is after the X draw");
    free_unit(&sim, &w);

    setup_unit(&sim, &w, 2000, 80, 12345, calls);
    sim.identity.remix = true;
    make_placeable(&sim, &w);
    sim.m_cave_cap = 1;
    check(tr_worldgen_pass_mount_caves(&sim) == TR_WG_ERR_OVERFLOW,
          "cap 1 overflows when append exceeds cap");
    check_i32(sim.num_mcaves, 1, "overflow leaves cap filled");
    check(count_site(&sim.gen_rand, SITE_MT_NUM) >= 2u,
          "overflow after a second Mountinater then failed append");
    free_unit(&sim, &w);

    setup_unit(&sim, &w, 80, 40, 1, calls);
    fill(&w, 0, 1);
    sim.m_cave_cap = TR_WG_MCAVE_CAP;
    check(tr_worldgen_append_mcave(&sim, 10, 20) == TR_WG_OK,
          "native pin append first");
    check(tr_worldgen_clear_mcaves(&sim) == TR_WG_OK, "native pin clear");
    check_i32(sim.num_mcaves, 0, "native pin clear length");
    check_i32(sim.m_cave_x[0], 10, "native pin clear leaves slot 0");
    check_i32(sim.m_cave_y[0], 20, "native pin clear leaves slot 0 y");
    for (i = 0; i < TR_WG_MCAVE_CAP; i++)
        check(tr_worldgen_append_mcave(&sim, i, i) == TR_WG_OK,
              "native pin fill mCave cap");
    check(tr_worldgen_append_mcave(&sim, 1, 2) == TR_WG_ERR_OVERFLOW,
          "native pin append overflow");
    free_unit(&sim, &w);
}

static const tr_ck_field_t *find_gen(const tr_worldgen_sim_t *sim, const char *name)
{
    int32_t i;
    const tr_ck_section_t *sec;
    if (sim == NULL || !sim->has_checkpoint || name == NULL)
        return NULL;
    sec = &sim->checkpoint.bin_section[1];
    for (i = 0; i < sec->field_count; i++) {
        if (strcmp(sec->fields[i].name, name) == 0)
            return &sec->fields[i];
    }
    return NULL;
}

static int expect_used(const char *name, const int32_t *got, int32_t n,
                       const int32_t *want, int32_t want_n)
{
    int32_t i;
    if (n != want_n) {
        fprintf(stderr, "FAIL %s count expected=%d actual=%d\n",
                name, (int)want_n, (int)n);
        return 1;
    }
    for (i = 0; i < n; i++) {
        if (got[i] != want[i]) {
            fprintf(stderr, "FAIL %s[%d] expected=%d actual=%d\n",
                    name, (int)i, (int)want[i], (int)got[i]);
            return 1;
        }
    }
    return 0;
}

static const char *blame_mismatch(const char *diag, const tr_worldgen_sim_t *sim)
{
    if (strstr(diag, "GenVars.numMCaves") != NULL
        || strstr(diag, "GenVars.mCaveX") != NULL
        || strstr(diag, "GenVars.mCaveY") != NULL)
        return "pass 6";
    if (strstr(diag, "mismatch tile") != NULL) {
        if (sim->num_mcaves <= 0
            || count_site(&sim->gen_rand, SITE_MT_NUM) == 0)
            return "pass 6";
        return "terrain_runners";
    }
    if (strstr(diag, "WorldGen._genRand") != NULL) {
        if (sim->num_mcaves <= 0)
            return "pass 6";
        return "terrain_runners";
    }
    if (strstr(diag, "Main._rand") != NULL)
        return "pass 6";
    return "pass 6";
}

int main(void)
{
    tr_worldgen_identity_t id;
    tr_worldgen_sim_t sim;
    tr_worldgen_sim_t want;
    int rc;
    char diag[512];
    FILE *diagf;
    const tr_ck_field_t *fx;
    const tr_ck_field_t *fy;
    const tr_ck_field_t *fn;
    int32_t i;

    if (tr_worldgen_matcher_selftest(stderr) != TR_WG_OK)
        return 1;

    test_units();
    if (g_fails != 0) {
        fprintf(stderr, "FAIL mount_caves unit checks fails=%d\n", g_fails);
        return 1;
    }
    printf("PASS mount_caves unit native pins\n");

    tr_worldgen_identity_default(&id);
    rc = tr_worldgen_sim_init(&sim, &id);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL mount_caves init %d\n", rc);
        return 1;
    }
    rc = tr_worldgen_sim_init(&want, &id);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL mount_caves want init %d\n", rc);
        tr_worldgen_sim_free(&sim);
        return 1;
    }

    rc = tr_worldgen_load_boundary(&want, B007);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL mount_caves load b007 rc=%d\n", rc);
        tr_worldgen_sim_free(&sim);
        tr_worldgen_sim_free(&want);
        return 1;
    }

    rc = tr_worldgen_load_boundary(&sim, B006);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL mount_caves load b006 rc=%d\n", rc);
        tr_worldgen_sim_free(&sim);
        tr_worldgen_sim_free(&want);
        return 1;
    }

    seed_pass_streams(&sim);
    sim.last_pass_id = 6;
    rc = tr_worldgen_pass_mount_caves(&sim);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL mount_caves pass rc=%d\n", rc);
        tr_worldgen_sim_free(&sim);
        tr_worldgen_sim_free(&want);
        return 1;
    }
    if (sim.gen_rand.overflow || sim.main_rand.overflow) {
        fprintf(stderr, "FAIL mount_caves rng overflow\n");
        tr_worldgen_sim_free(&sim);
        tr_worldgen_sim_free(&want);
        return 1;
    }

    fn = find_gen(&want, "GenVars.numMCaves");
    fx = find_gen(&want, "GenVars.mCaveX");
    fy = find_gen(&want, "GenVars.mCaveY");
    if (fn == NULL || fn->value.kind != TR_CK_KIND_I32
        || fx == NULL || fx->value.kind != TR_CK_KIND_ARRAY
        || fy == NULL || fy->value.kind != TR_CK_KIND_ARRAY) {
        fprintf(stderr, "FAIL mount_caves b007 mCave fields missing\n");
        tr_worldgen_sim_free(&sim);
        tr_worldgen_sim_free(&want);
        return 1;
    }
    if (fx->value.n != want.m_cave_cap || fy->value.n != want.m_cave_cap) {
        fprintf(stderr, "FAIL mount_caves b007 mCave array length "
                "x=%d y=%d cap=%d\n",
                (int)fx->value.n, (int)fy->value.n, (int)want.m_cave_cap);
        tr_worldgen_sim_free(&sim);
        tr_worldgen_sim_free(&want);
        return 1;
    }
    if (sim.num_mcaves != want.num_mcaves
        || sim.num_mcaves != fn->value.u.i32) {
        fprintf(stderr, "FAIL mount_caves numMCaves native=%d b007=%d field=%d\n",
                (int)sim.num_mcaves, (int)want.num_mcaves,
                (int)fn->value.u.i32);
        tr_worldgen_sim_free(&sim);
        tr_worldgen_sim_free(&want);
        return 1;
    }
    if (expect_used("mCaveX", sim.m_cave_x, sim.num_mcaves,
                    want.m_cave_x, want.num_mcaves) != 0
        || expect_used("mCaveY", sim.m_cave_y, sim.num_mcaves,
                       want.m_cave_y, want.num_mcaves) != 0) {
        tr_worldgen_sim_free(&sim);
        tr_worldgen_sim_free(&want);
        return 1;
    }
    for (i = 0; i < want.m_cave_cap; i++) {
        int32_t wx = fx->value.u.seq.items[i].u.i32;
        int32_t wy = fy->value.u.seq.items[i].u.i32;
        if (sim.m_cave_x[i] != wx || sim.m_cave_y[i] != wy
            || want.m_cave_x[i] != wx || want.m_cave_y[i] != wy) {
            fprintf(stderr,
                    "FAIL mount_caves full array [%d] native=(%d,%d) "
                    "b007=(%d,%d) field=(%d,%d)\n",
                    (int)i, (int)sim.m_cave_x[i], (int)sim.m_cave_y[i],
                    (int)want.m_cave_x[i], (int)want.m_cave_y[i],
                    (int)wx, (int)wy);
            tr_worldgen_sim_free(&sim);
            tr_worldgen_sim_free(&want);
            return 1;
        }
    }
    printf("native.numMCaves=%d mCaveX=", (int)sim.num_mcaves);
    for (i = 0; i < sim.num_mcaves; i++) {
        if (i)
            putchar(',');
        printf("%d", (int)sim.m_cave_x[i]);
    }
    printf(" mCaveY=");
    for (i = 0; i < sim.num_mcaves; i++) {
        if (i)
            putchar(',');
        printf("%d", (int)sim.m_cave_y[i]);
    }
    putchar('\n');

    memset(diag, 0, sizeof(diag));
    diagf = tmpfile();
    if (diagf == NULL) {
        fprintf(stderr, "FAIL mount_caves tmpfile\n");
        tr_worldgen_sim_free(&sim);
        tr_worldgen_sim_free(&want);
        return 1;
    }
    rc = tr_worldgen_match_boundary(&sim, B007, diagf);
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
                "FAIL mount_caves b006->b007 rc=%d first field above blame=%s\n",
                rc, blame);
        print_rng("mount_caves mismatch", &sim);
        tr_worldgen_sim_free(&sim);
        tr_worldgen_sim_free(&want);
        return 1;
    }

    printf("PASS mount_caves b006->b007 ");
    print_rng("mount_caves", &sim);
    tr_worldgen_sim_free(&sim);
    tr_worldgen_sim_free(&want);
    return 0;
}
