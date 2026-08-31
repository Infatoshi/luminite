#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "terraria/numeric.h"
#include "terraria/world.h"
#include "terraria/worldgen_cave_tunnels.h"

enum {
    SITE_CV_KIND = 1450,
    SITE_CV_TR_STR = 1464,
    SITE_DT_MANHATTAN = 1470,
    SITE_DT_SIZE = 1471,
    SITE_DT_ACCEL_X = 1472,
    SITE_DT_ACCEL_Y = 1473,
    SITE_TR_VEL_X = 805,
    UNIT_CALL_CAP = 65536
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

static void fill(tr_world_t *w, uint16_t type, int active)
{
    int32_t x;
    int32_t y;

    for (x = 0; x < w->width; x++) {
        for (y = 0; y < w->height; y++) {
            size_t id = tr_tile_id(w, x, y);

            w->tile_type[id] = type;
            if (active)
                w->state[id].bits |= TR_STATE_ACTIVE;
            else
                w->state[id].bits &= ~TR_STATE_ACTIVE;
        }
    }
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
    sim->main_world_surface = 15.0;
    sim->main_rock_layer = 25.0;
    sim->gen_world_surface = 15.0;
    sim->gen_world_surface_high = 19.5;
    sim->water_line = 30;
    sim->lava_line = 50;
    tr_rng_stream_init(&sim->gen_rand, (uint8_t)TR_RNG_STREAM_GEN);
    tr_rng_stream_init(&sim->main_rand, (uint8_t)TR_RNG_STREAM_MAIN);
    (void)tr_rng_stream_set_verify(&sim->gen_rand, calls, UNIT_CALL_CAP);
    tr_rng_stream_seed(&sim->gen_rand, seed);
    tr_rng_stream_seed(&sim->main_rand, seed);
    fill(w, 1, 1);
}

typedef struct {
    char tiles[17];
    uint64_t gen_draws;
    uint64_t main_draws;
    uint64_t gen_state;
    uint64_t main_state;
    uint64_t gen_digest;
    uint64_t main_digest;
} snap_t;

static void take_snap(const tr_worldgen_sim_t *sim, snap_t *s)
{
    memset(s, 0, sizeof(*s));
    if (sim->world != NULL)
        tr_world_hash(sim->world, s->tiles);
    s->gen_draws = sim->gen_rand.draw_count;
    s->main_draws = sim->main_rand.draw_count;
    s->gen_state = tr_rng_state_digest(&sim->gen_rand);
    s->main_state = tr_rng_state_digest(&sim->main_rand);
    s->gen_digest = sim->gen_rand.digest;
    s->main_digest = sim->main_rand.digest;
}

static int snap_eq(const snap_t *a, const snap_t *b)
{
    return memcmp(a->tiles, b->tiles, 16) == 0 && a->gen_draws == b->gen_draws
        && a->main_draws == b->main_draws && a->gen_state == b->gen_state
        && a->main_state == b->main_state && a->gen_digest == b->gen_digest
        && a->main_digest == b->main_digest;
}

static int tile_active(const tr_world_t *w, int32_t x, int32_t y)
{
    size_t id;

    if (x < 0 || y < 0 || x >= w->width || y >= w->height)
        return 0;
    id = tr_tile_id(w, x, y);
    return (w->state[id].bits & TR_STATE_ACTIVE) != 0;
}

static void test_fail_closed(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    tr_rng_call_t calls[UNIT_CALL_CAP];
    tr_vec2d_t out;
    snap_t before;
    snap_t after;
    tr_liquid_t *hold;

    memset(&out, 0, sizeof(out));
    check(tr_worldgen_dig_tunnel(NULL, 1.0, 1.0, 0.0, 0.0, 1, 2, false, &out)
              == TR_WG_ERR_INVAL,
          "dig null sim");
    check(tr_worldgen_caverer(NULL, 1, 1) == TR_WG_ERR_INVAL, "caverer null");

    setup_unit(&sim, &w, 10, 10, 12345, calls);
    take_snap(&sim, &before);
    check(tr_worldgen_dig_tunnel(&sim, 5.0, 5.0, 0.0, 0.0, 1, 2, false, NULL)
              == TR_WG_ERR_INVAL,
          "dig null out");
    take_snap(&sim, &after);
    check(snap_eq(&before, &after), "dig null out atomic");
    hold = w.liquid;
    take_snap(&sim, &before);
    w.liquid = NULL;
    check(tr_worldgen_dig_tunnel(&sim, 5.0, 5.0, 0.0, 0.0, 1, 2, false, &out)
              == TR_WG_ERR_INVAL,
          "dig null liquid");
    check(tr_worldgen_caverer(&sim, 5, 5) == TR_WG_ERR_INVAL,
          "caverer null liquid");
    w.liquid = hold;
    take_snap(&sim, &after);
    check(snap_eq(&before, &after), "null liquid atomic");
    tr_world_free(&w);
}

static void test_inclusive_and_bounds(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    tr_rng_call_t calls[UNIT_CALL_CAP];
    tr_vec2d_t out;
    uint32_t man;
    size_t id;

    setup_unit(&sim, &w, 10, 10, 12345, calls);
    check(tr_worldgen_dig_tunnel(&sim, 5.0, 5.0, 0.0, 0.0, 1, 8, false, &out)
              == TR_WG_OK,
          "dig clamp min>max rc");
    check(out.x == 1.0 && out.y == 1.0, "Utils.Clamp min>max returns max");
    man = count_site(&sim.gen_rand, SITE_DT_MANHATTAN);
    check_i32((int32_t)man, 17 * 17, "inclusive box Next(-10,11) 17x17");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_DT_SIZE), 1,
              "size jitter after cells");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_DT_ACCEL_X), 1,
              "accel x after size");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_DT_ACCEL_Y), 1,
              "accel y after accel x");
    check(!tile_active(&w, 1, 1), "center of clamped tunnel is inactive");
    check(man > 100u, "OOB cells still draw Next(-10,11)");
    tr_world_free(&w);

    setup_unit(&sim, &w, 10, 10, 12345, calls);
    id = tr_tile_id(&w, 1, 1);
    w.liquid[id].amount = 7;
    w.liquid[id].flags = (uint8_t)0xC3;
    check(tr_worldgen_dig_tunnel(&sim, 5.0, 5.0, 0.0, 0.0, 1, 8, false, &out)
              == TR_WG_OK,
          "dry rc");
    check(!tile_active(&w, 1, 1), "dry carves");
    check_i32((int32_t)w.liquid[id].amount, 7, "dry leaves liquid amount");
    check_i32((int32_t)w.liquid[id].flags, 0xC3, "dry leaves liquid flags");
    tr_world_free(&w);

    setup_unit(&sim, &w, 10, 10, 12345, calls);
    id = tr_tile_id(&w, 1, 1);
    w.liquid[id].amount = 7;
    w.liquid[id].flags = (uint8_t)0xC3;
    check(tr_worldgen_dig_tunnel(&sim, 5.0, 5.0, 0.0, 0.0, 1, 8, true, &out)
              == TR_WG_OK,
          "wet rc");
    check(!tile_active(&w, 1, 1), "wet carves");
    check_i32((int32_t)w.liquid[id].amount, 255, "wet liquid = 255");
    check_i32((int32_t)w.liquid[id].flags, 0xC3, "wet keeps liquid flags");
    tr_world_free(&w);

    setup_unit(&sim, &w, 10, 10, 12345, calls);
    check(tr_worldgen_dig_tunnel(&sim, 5.0, 5.0, 1.0, 0.0, 0, 8, false, &out)
              == TR_WG_OK,
          "steps 0 rc");
    check(out.x == 1.0 && out.y == 1.0, "steps 0 still clamps");
    check_u64(sim.gen_rand.draw_count, 0, "steps 0 draws no RNG");
    check(tile_active(&w, 1, 1), "steps 0 writes no tiles");
    tr_world_free(&w);
}

static void test_next_before_bounds(void)
{
    tr_worldgen_sim_t sim;
    tr_world_t w;
    tr_rng_call_t calls[UNIT_CALL_CAP];
    tr_vec2d_t out;
    const tr_rng_call_t *c;
    uint64_t i;
    int found_neg = 0;

    setup_unit(&sim, &w, 10, 10, 99, calls);
    check(tr_worldgen_dig_tunnel(&sim, 5.0, 5.0, 0.0, 0.0, 1, 8, false, &out)
              == TR_WG_OK,
          "bounds order rc");
    check(sim.gen_rand.call_count >= 17u * 17u, "full inclusive transcript");
    for (i = 0; i < sim.gen_rand.call_count && i < UNIT_CALL_CAP; i++) {
        c = &sim.gen_rand.calls[i];
        if (c->site != (uint32_t)SITE_DT_MANHATTAN)
            continue;
        check_i32(c->arg0, -10, "Next(-10,11) min");
        check_i32(c->arg1, 11, "Next(-10,11) max");
        found_neg = 1;
    }
    check(found_neg, "manhattan Next(-10,11) recorded before writes");
    check_i32((int32_t)count_site(&sim.gen_rand, SITE_DT_MANHATTAN), 289,
              "OOB j,k still consume Next(-10,11)");
    tr_world_free(&w);
}

static void test_caverer_and_determinism(void)
{
    tr_worldgen_sim_t a;
    tr_worldgen_sim_t b;
    tr_world_t wa;
    tr_world_t wb;
    tr_rng_call_t ca[UNIT_CALL_CAP];
    tr_rng_call_t cb[UNIT_CALL_CAP];
    snap_t sa;
    snap_t sb;
    int seed;
    int found0 = 0;
    int found1 = 0;
    int32_t x;
    int32_t y;
    int wet_cell;

    setup_unit(&a, &wa, 40, 40, 12345, ca);
    setup_unit(&b, &wb, 40, 40, 12345, cb);
    check(tr_worldgen_caverer(&a, 20, 20) == TR_WG_OK, "caverer det a");
    check(tr_worldgen_caverer(&b, 20, 20) == TR_WG_OK, "caverer det b");
    take_snap(&a, &sa);
    take_snap(&b, &sb);
    check(snap_eq(&sa, &sb), "caverer repeated determinism");
    check_u64(a.main_rand.draw_count, 0, "caverer main unused");
    tr_world_free(&wa);
    tr_world_free(&wb);

    setup_unit(&a, &wa, 10, 10, 7, ca);
    setup_unit(&b, &wb, 10, 10, 7, cb);
    {
        tr_vec2d_t oa;
        tr_vec2d_t ob;

        check(tr_worldgen_dig_tunnel(&a, 5.0, 5.0, 0.2, -0.4, 1, 8, true, &oa)
                  == TR_WG_OK,
              "dig det a");
        check(tr_worldgen_dig_tunnel(&b, 5.0, 5.0, 0.2, -0.4, 1, 8, true, &ob)
                  == TR_WG_OK,
              "dig det b");
        take_snap(&a, &sa);
        take_snap(&b, &sb);
        check(snap_eq(&sa, &sb), "digTunnel repeated determinism");
        check(oa.x == ob.x && oa.y == ob.y, "digTunnel out pos match");
    }
    tr_world_free(&wa);
    tr_world_free(&wb);

    for (seed = 1; seed <= 200 && (!found0 || !found1); seed++) {
        setup_unit(&a, &wa, 40, 40, seed, ca);
        check(tr_worldgen_caverer(&a, 20, 20) == TR_WG_OK, "caverer hunt");
        if (a.gen_rand.call_count == 0 || a.gen_rand.calls == NULL) {
            tr_world_free(&wa);
            continue;
        }
        if (a.gen_rand.calls[0].site != (uint32_t)SITE_CV_KIND) {
            tr_world_free(&wa);
            continue;
        }
        if (a.gen_rand.calls[0].result_i32 == 0) {
            found0 = 1;
            check(count_site(&a.gen_rand, SITE_CV_TR_STR) >= 1u,
                  "kind 0 calls TileRunner");
            check(count_site(&a.gen_rand, SITE_TR_VEL_X) >= 1u,
                  "kind 0 TileRunner velocity");
        } else if (a.gen_rand.calls[0].result_i32 == 1) {
            found1 = 1;
            wet_cell = 0;
            for (x = 0; x < wa.width; x++) {
                for (y = 0; y < wa.height; y++) {
                    size_t id = tr_tile_id(&wa, x, y);

                    if (wa.liquid[id].amount == 255) {
                        wet_cell = 1;
                        break;
                    }
                }
                if (wet_cell)
                    break;
            }
            check(wet_cell, "kind 1 wet writes liquid 255");
            check_i32((int32_t)count_site(&a.gen_rand, SITE_CV_TR_STR), 0,
                      "kind 1 skips TileRunner");
        }
        tr_world_free(&wa);
    }
    check(found0, "found Caverer case 0");
    check(found1, "found Caverer case 1");
}

int main(void)
{
    test_fail_closed();
    test_inclusive_and_bounds();
    test_next_before_bounds();
    test_caverer_and_determinism();
    if (g_fails != 0) {
        fprintf(stderr, "FAIL cave_tunnels unit checks fails=%d\n", g_fails);
        return 1;
    }
    printf("PASS unit caverer digTunnel\n");
    return 0;
}
