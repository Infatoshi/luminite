#include <stdio.h>
#include <string.h>

#include "terraria/numeric.h"
#include "terraria/world.h"
#include "terraria/worldgen_tunnels.h"

#define B005 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b005/manifest.json"
#define B006 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b006/manifest.json"

static const char k_input_root[] =
    "f8674d1e1561373b458427efc03ae872e13ae020ca4e49ce2d8cfa0ef05c23a4";
static const char k_output_root[] =
    "03e68a2a81dd3f340c72659dc61de88b6bb6bb20b580b45844f34ec9eb25c04e";

static const int32_t k_b006_tunnel_x[] = {705, 677, 3729, 3321, 3363, 3375};

enum {
    SITE_TN_X = 500,
    SITE_TN_X_TENTH = 501,
    SITE_TN_STR = 504,
    SITE_TR_VEL_X = 805,
    UNIT_CALL_CAP = 4096,
    UNIT_W = 1125,
    UNIT_H = 40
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

static void set_tile(tr_world_t *w, int32_t x, int32_t y, uint16_t type, int active)
{
    size_t id = tr_tile_id(w, x, y);
    w->tile_type[id] = type;
    if (active)
        w->state[id].bits |= TR_STATE_ACTIVE;
    else
        w->state[id].bits &= ~TR_STATE_ACTIVE;
}

static void fill_floor(tr_world_t *w, int32_t y, uint16_t type)
{
    int32_t x;
    for (x = 0; x < w->width; x++)
        set_tile(w, x, y, type, 1);
}

static void setup_unit(tr_worldgen_sim_t *sim, tr_world_t *w, int32_t *tunnels,
                       int32_t width, int32_t height, int32_t seed,
                       tr_rng_call_t *calls)
{
    memset(sim, 0, sizeof(*sim));
    memset(w, 0, sizeof(*w));
    memset(tunnels, 0, (size_t)TR_WG_TUNNEL_CAP * sizeof(*tunnels));
    check(tr_world_alloc(w, width, height) == 0, "unit world alloc");
    sim->world = w;
    sim->identity.effective_seed = seed;
    sim->identity.max_tiles_x = width;
    sim->identity.max_tiles_y = height;
    sim->identity.dedicated_server = true;
    sim->tunnel_x = tunnels;
    sim->tunnel_cap = TR_WG_TUNNEL_CAP;
    sim->num_tunnels = 0;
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
    int32_t tunnels[TR_WG_TUNNEL_CAP];
    tr_rng_call_t calls[UNIT_CALL_CAP];

    check(tr_worldgen_pass_tunnels(NULL) == TR_WG_ERR_INVAL, "null sim");

    check_i32(tr_f64_to_i32(4200.0 * 0.0015), 6, "classic count 4200 * 0.0015");
    check_i32(tr_f64_to_i32(6.0 * 1.5), 9, "remix count 6 * 1.5");
    check_i32(tr_f64_to_i32(667.0 * 0.0015), 1, "classic count 667 * 0.0015");
    check_i32(tr_f64_to_i32(666.0 * 0.0015), 0, "classic count 666 truncates to 0");
    check_i32(tr_f64_to_i32((double)UNIT_W * 0.0015), 1, "unit width one tunnel");

    setup_unit(&sim, &w, tunnels, UNIT_W, UNIT_H, 12345, calls);
    check(tr_worldgen_pass_tunnels(&sim) == TR_WG_ERR_RANGE, "no active tiles");
    check_i32(sim.num_tunnels, 0, "range fail writes no tunnels");
    tr_world_free(&w);

    setup_unit(&sim, &w, tunnels, UNIT_W, UNIT_H, 12345, calls);
    fill_floor(&w, 8, 0);
    sim.mud_wall = true;
    check(tr_worldgen_pass_tunnels(&sim) == TR_WG_ERR_UNIMPLEMENTED,
          "mudWall true fail-closed");
    tr_world_free(&w);

    setup_unit(&sim, &w, tunnels, UNIT_W, UNIT_H, 12345, calls);
    fill_floor(&w, 8, 0);
    sim.identity.tenth_anniversary = true;
    check(tr_worldgen_pass_tunnels(&sim) == TR_WG_OK, "tenth anniversary rc");
    check(count_site(&sim.gen_rand, SITE_TN_X) >= 1u,
          "tenth still draws Next(450, max-450)");
    check(count_site(&sim.gen_rand, SITE_TN_X_TENTH) >= 1u,
          "tenth redraws 0.2-0.8");
    check(count_site(&sim.gen_rand, SITE_TN_STR) == 20u,
          "tenth one tunnel twenty strength draws");
    check(count_site(&sim.gen_rand, SITE_TR_VEL_X) == 20u,
          "tenth calls TileRunner twenty times");
    check_i32(sim.num_tunnels, 1, "tenth writes one tunnel");
    tr_world_free(&w);

    setup_unit(&sim, &w, tunnels, UNIT_W, UNIT_H, 12345, calls);
    fill_floor(&w, 8, 0);
    sim.num_tunnels = 1;
    sim.tunnel_cap = 1;
    check(tr_worldgen_pass_tunnels(&sim) == TR_WG_ERR_OVERFLOW,
          "short cap fail-closed");
    tr_world_free(&w);
}

static const char *blame_mismatch(const char *diag, const tr_worldgen_sim_t *sim)
{
    uint32_t runners = count_site(&sim->gen_rand, SITE_TR_VEL_X);
    if (strstr(diag, "GenVars.numTunnels") != NULL
        || strstr(diag, "GenVars.tunnelX") != NULL)
        return "pass 5";
    if (strstr(diag, "mismatch tile") != NULL) {
        if (sim->num_tunnels != 6 || runners == 0u)
            return "pass 5";
        return "terrain_runners";
    }
    if (strstr(diag, "WorldGen._genRand") != NULL
        || strstr(diag, "Main._rand") != NULL) {
        if (sim->num_tunnels != 6)
            return "pass 5";
        return "terrain_runners";
    }
    return "pass 5";
}

int main(void)
{
    tr_worldgen_identity_t id;
    tr_worldgen_sim_t sim;
    int rc;
    char diag[512];
    FILE *diagf;
    int32_t i;

    if (tr_worldgen_matcher_selftest(stderr) != TR_WG_OK)
        return 1;

    test_units();
    if (g_fails != 0) {
        fprintf(stderr, "FAIL tunnels unit checks fails=%d\n", g_fails);
        return 1;
    }
    printf("PASS tunnels unit fail-closed and tenth branch\n");

    tr_worldgen_identity_default(&id);
    rc = tr_worldgen_sim_init(&sim, &id);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL tunnels init %d\n", rc);
        return 1;
    }

    rc = tr_worldgen_load_boundary(&sim, B005);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL tunnels load b005 rc=%d\n", rc);
        tr_worldgen_sim_free(&sim);
        return 1;
    }
    if (strcmp(sim.checkpoint.root_hex, k_input_root) != 0) {
        fprintf(stderr, "FAIL tunnels input root got=%s want=%s\n",
                sim.checkpoint.root_hex, k_input_root);
        tr_worldgen_sim_free(&sim);
        return 1;
    }
    if (sim.mud_wall) {
        fprintf(stderr, "FAIL tunnels b005 mudWall true; TileRunner path blocked\n");
        tr_worldgen_sim_free(&sim);
        return 1;
    }

    seed_pass_streams(&sim);
    sim.last_pass_id = 5;
    rc = tr_worldgen_pass_tunnels(&sim);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL tunnels pass rc=%d\n", rc);
        tr_worldgen_sim_free(&sim);
        return 1;
    }
    if (sim.gen_rand.overflow || sim.main_rand.overflow) {
        fprintf(stderr, "FAIL tunnels rng overflow\n");
        tr_worldgen_sim_free(&sim);
        return 1;
    }

    check_i32(sim.num_tunnels, 6, "b006 numTunnels");
    for (i = 0; i < 6; i++)
        check_i32(sim.tunnel_x[i], k_b006_tunnel_x[i], "b006 tunnelX");
    for (i = 6; i < sim.tunnel_cap; i++)
        check_i32(sim.tunnel_x[i], 0, "unused tunnelX");
    if (g_fails != 0) {
        fprintf(stderr, "FAIL tunnels numTunnels/tunnelX vs b006 fails=%d\n",
                g_fails);
        print_rng("tunnels mismatch scalars", &sim);
        tr_worldgen_sim_free(&sim);
        return 1;
    }

    print_rng("tunnels after pass", &sim);

    memset(diag, 0, sizeof(diag));
    diagf = tmpfile();
    if (diagf == NULL) {
        fprintf(stderr, "FAIL tunnels tmpfile\n");
        tr_worldgen_sim_free(&sim);
        return 1;
    }
    rc = tr_worldgen_match_boundary(&sim, B006, diagf);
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
                "FAIL tunnels b005->b006 rc=%d first=%s blame=%s want_root=%s\n",
                rc, diag, blame, k_output_root);
        print_rng("tunnels mismatch", &sim);
        tr_worldgen_sim_free(&sim);
        return 1;
    }

    printf("PASS tunnels b005->b006 numTunnels=6 ");
    print_rng("tunnels", &sim);
    tr_worldgen_sim_free(&sim);
    return 0;
}
