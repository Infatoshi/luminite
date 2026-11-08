#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "terraria/worldgen_sim.h"

#define B005 \
    "/home/infatoshi/dev/luminite/out/cs/b2-hardening/capture-all/b005"
#define B006 \
    "/home/infatoshi/dev/luminite/out/cs/b2-hardening/capture-all/b006"
#define B007 \
    "/home/infatoshi/dev/luminite/out/cs/b2-hardening/capture-all/b007"

static const int32_t k_b006_tunnel_x[] = {705, 677, 3729, 3321, 3363, 3375};
static const int32_t k_b007_tunnel_x[] = {705, 677, 3729, 3321, 3363, 3375};
static const int32_t k_b007_mcave_x[] = {1190, 2764, 1293, 1901};
static const int32_t k_b007_mcave_y[] = {233, 204, 242, 212};

#define CHECK(expr) do { \
    if (!(expr)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #expr); \
        return 1; \
    } \
} while (0)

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

static int expect_i32(const tr_ck_field_t *f, int32_t got, const char *name)
{
    if (f == NULL || f->value.kind != TR_CK_KIND_I32) {
        fprintf(stderr, "FAIL format-2 %s missing or not i32\n", name);
        return 1;
    }
    if (f->value.u.i32 != got) {
        fprintf(stderr, "FAIL format-2 %s expected=%d actual=%d\n",
                name, (int)f->value.u.i32, (int)got);
        return 1;
    }
    return 0;
}

static int expect_i32_arr(const tr_ck_field_t *f, const int32_t *got, int32_t cap,
                          const char *name)
{
    int32_t i;
    int32_t used = 0;
    if (f == NULL || f->value.kind != TR_CK_KIND_ARRAY) {
        fprintf(stderr, "FAIL format-2 %s missing or not array\n", name);
        return 1;
    }
    if (f->value.n != cap) {
        fprintf(stderr, "FAIL format-2 %s length expected=%d actual=%d\n",
                name, (int)cap, (int)f->value.n);
        return 1;
    }
    if (got == NULL) {
        fprintf(stderr, "FAIL native %s storage is null\n", name);
        return 1;
    }
    for (i = 0; i < f->value.n; i++) {
        if (f->value.u.seq.items[i].kind != TR_CK_KIND_I32) {
            fprintf(stderr, "FAIL format-2 %s[%d] kind\n", name, (int)i);
            return 1;
        }
        if (f->value.u.seq.items[i].u.i32 != got[i]) {
            fprintf(stderr, "FAIL format-2 %s[%d] expected=%d actual=%d\n",
                    name, (int)i, (int)f->value.u.seq.items[i].u.i32, (int)got[i]);
            return 1;
        }
        if (got[i] != 0)
            used = i + 1;
    }
    printf("%s kind=array clr=System.Int32[] length=%d cap=%d last_nonzero_index=%d\n",
           name, (int)f->value.n, (int)cap, used > 0 ? used - 1 : -1);
    return 0;
}

static int print_used(const char *name, const int32_t *arr, int32_t n)
{
    int32_t i;
    printf("%s count=%d values=", name, (int)n);
    for (i = 0; i < n; i++) {
        if (i)
            putchar(',');
        printf("%d", (int)arr[i]);
    }
    putchar('\n');
    return 0;
}

static int expect_used(const char *label, const char *name, const int32_t *got,
                       int32_t n, const int32_t *want, int32_t want_n)
{
    int32_t i;
    if (n != want_n) {
        fprintf(stderr, "FAIL %s %s count expected=%d actual=%d\n",
                label, name, (int)want_n, (int)n);
        return 1;
    }
    for (i = 0; i < n; i++) {
        if (got[i] != want[i]) {
            fprintf(stderr, "FAIL %s %s[%d] expected=%d actual=%d\n",
                    label, name, (int)i, (int)want[i], (int)got[i]);
            return 1;
        }
    }
    return 0;
}

static int test_init_and_overflow(void)
{
    tr_worldgen_identity_t id;
    tr_worldgen_sim_t sim;
    int32_t i;

    tr_worldgen_identity_default(&id);
    CHECK(tr_worldgen_sim_init(&sim, &id) == TR_WG_OK);
    CHECK(sim.tunnel_cap == TR_WG_TUNNEL_CAP);
    CHECK(sim.m_cave_cap == TR_WG_MCAVE_CAP);
    CHECK(sim.tunnel_x != NULL && sim.m_cave_x != NULL && sim.m_cave_y != NULL);
    CHECK(sim.m_cave_x == sim.tunnel_x + TR_WG_TUNNEL_CAP);
    CHECK(sim.m_cave_y == sim.m_cave_x + TR_WG_MCAVE_CAP);
    CHECK(sim.num_tunnels == 0);
    CHECK(sim.num_mcaves == 0);
    for (i = 0; i < sim.tunnel_cap; i++)
        CHECK(sim.tunnel_x[i] == 0);
    for (i = 0; i < sim.m_cave_cap; i++) {
        CHECK(sim.m_cave_x[i] == 0);
        CHECK(sim.m_cave_y[i] == 0);
    }

    CHECK(tr_worldgen_append_tunnel(&sim, 123) == TR_WG_OK);
    CHECK(sim.num_tunnels == 1);
    CHECK(sim.tunnel_x[0] == 123);
    CHECK(sim.tunnel_x[1] == 0);

    CHECK(tr_worldgen_append_mcave(&sim, 10, 20) == TR_WG_OK);
    CHECK(sim.num_mcaves == 1);
    CHECK(sim.m_cave_x[0] == 10);
    CHECK(sim.m_cave_y[0] == 20);
    CHECK(tr_worldgen_clear_mcaves(&sim) == TR_WG_OK);
    CHECK(sim.num_mcaves == 0);
    CHECK(sim.m_cave_x[0] == 10);
    CHECK(sim.m_cave_y[0] == 20);

    sim.num_tunnels = 0;
    for (i = 0; i < TR_WG_TUNNEL_CAP; i++)
        CHECK(tr_worldgen_append_tunnel(&sim, i + 1) == TR_WG_OK);
    CHECK(sim.num_tunnels == TR_WG_TUNNEL_CAP);
    CHECK(tr_worldgen_append_tunnel(&sim, 999) == TR_WG_ERR_OVERFLOW);
    CHECK(sim.num_tunnels == TR_WG_TUNNEL_CAP);

    sim.num_mcaves = 0;
    for (i = 0; i < TR_WG_MCAVE_CAP; i++)
        CHECK(tr_worldgen_append_mcave(&sim, i, i + 100) == TR_WG_OK);
    CHECK(sim.num_mcaves == TR_WG_MCAVE_CAP);
    CHECK(tr_worldgen_append_mcave(&sim, 1, 2) == TR_WG_ERR_OVERFLOW);
    CHECK(sim.num_mcaves == TR_WG_MCAVE_CAP);

    tr_worldgen_sim_free(&sim);
    return 0;
}

static int prove_boundary(const char *path, const char *label,
                          int32_t want_tunnels, const int32_t *want_tx,
                          int32_t want_mcaves, const int32_t *want_mx,
                          const int32_t *want_my)
{
    tr_worldgen_identity_t id;
    tr_worldgen_sim_t sim;
    const tr_ck_field_t *f;
    int rc;
    int32_t saved;

    tr_worldgen_identity_default(&id);
    CHECK(tr_worldgen_sim_init(&sim, &id) == TR_WG_OK);
    rc = tr_worldgen_load_boundary(&sim, path);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL load %s rc=%d\n", label, rc);
        tr_worldgen_sim_free(&sim);
        return 1;
    }
    rc = tr_worldgen_match_boundary(&sim, path, stderr);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL self-match %s rc=%d\n", label, rc);
        tr_worldgen_sim_free(&sim);
        return 1;
    }

    if (expect_i32(find_gen(&sim, "GenVars.numTunnels"), sim.num_tunnels,
                   "GenVars.numTunnels") != 0) {
        tr_worldgen_sim_free(&sim);
        return 1;
    }
    if (expect_i32(find_gen(&sim, "GenVars.numMCaves"), sim.num_mcaves,
                   "GenVars.numMCaves") != 0) {
        tr_worldgen_sim_free(&sim);
        return 1;
    }
    f = find_gen(&sim, "GenVars.tunnelX");
    if (expect_i32_arr(f, sim.tunnel_x, sim.tunnel_cap, "GenVars.tunnelX") != 0) {
        tr_worldgen_sim_free(&sim);
        return 1;
    }
    f = find_gen(&sim, "GenVars.mCaveX");
    if (expect_i32_arr(f, sim.m_cave_x, sim.m_cave_cap, "GenVars.mCaveX") != 0) {
        tr_worldgen_sim_free(&sim);
        return 1;
    }
    f = find_gen(&sim, "GenVars.mCaveY");
    if (expect_i32_arr(f, sim.m_cave_y, sim.m_cave_cap, "GenVars.mCaveY") != 0) {
        tr_worldgen_sim_free(&sim);
        return 1;
    }

    print_used("native.tunnelX", sim.tunnel_x, sim.num_tunnels);
    print_used("native.mCaveX", sim.m_cave_x, sim.num_mcaves);
    print_used("native.mCaveY", sim.m_cave_y, sim.num_mcaves);
    printf("%s numTunnels=%d numMCaves=%d tunnel_cap=%d m_cave_cap=%d\n",
           label, (int)sim.num_tunnels, (int)sim.num_mcaves,
           (int)sim.tunnel_cap, (int)sim.m_cave_cap);
    if (expect_used(label, "native.tunnelX", sim.tunnel_x, sim.num_tunnels,
                    want_tx, want_tunnels) != 0
        || expect_used(label, "native.mCaveX", sim.m_cave_x, sim.num_mcaves,
                       want_mx, want_mcaves) != 0
        || expect_used(label, "native.mCaveY", sim.m_cave_y, sim.num_mcaves,
                       want_my, want_mcaves) != 0) {
        tr_worldgen_sim_free(&sim);
        return 1;
    }

    saved = sim.tunnel_x[0];
    sim.tunnel_x[0] = saved + 1;
    rc = tr_worldgen_match_boundary(&sim, path, NULL);
    if (rc != TR_WG_ERR_MISMATCH) {
        fprintf(stderr, "FAIL %s tunnelX mutation did not mismatch rc=%d\n",
                label, rc);
        tr_worldgen_sim_free(&sim);
        return 1;
    }
    sim.tunnel_x[0] = saved;

    saved = sim.m_cave_x[0];
    sim.m_cave_x[0] = saved + 1;
    rc = tr_worldgen_match_boundary(&sim, path, NULL);
    if (rc != TR_WG_ERR_MISMATCH) {
        fprintf(stderr, "FAIL %s mCaveX mutation did not mismatch rc=%d\n",
                label, rc);
        tr_worldgen_sim_free(&sim);
        return 1;
    }
    sim.m_cave_x[0] = saved;

    saved = sim.m_cave_y[0];
    sim.m_cave_y[0] = saved + 1;
    rc = tr_worldgen_match_boundary(&sim, path, NULL);
    if (rc != TR_WG_ERR_MISMATCH) {
        fprintf(stderr, "FAIL %s mCaveY mutation did not mismatch rc=%d\n",
                label, rc);
        tr_worldgen_sim_free(&sim);
        return 1;
    }
    sim.m_cave_y[0] = saved;

    CHECK(tr_worldgen_match_boundary(&sim, path, stderr) == TR_WG_OK);
    tr_worldgen_sim_free(&sim);
    return 0;
}

int main(void)
{
    if (tr_worldgen_matcher_selftest(stderr) != TR_WG_OK)
        return 1;
    if (test_init_and_overflow() != 0)
        return 1;
    if (prove_boundary(B005, "b005", 0, NULL, 0, NULL, NULL) != 0)
        return 1;
    if (prove_boundary(B006, "b006", 6, k_b006_tunnel_x, 0, NULL, NULL) != 0)
        return 1;
    CHECK(k_b007_mcave_x[0] != 0 && k_b007_mcave_x[1] != 0
          && k_b007_mcave_x[2] != 0 && k_b007_mcave_x[3] != 0);
    CHECK(k_b007_mcave_y[0] != 0 && k_b007_mcave_y[1] != 0
          && k_b007_mcave_y[2] != 0 && k_b007_mcave_y[3] != 0);
    if (prove_boundary(B007, "b007", 6, k_b007_tunnel_x, 4, k_b007_mcave_x,
                       k_b007_mcave_y) != 0)
        return 1;
    printf("PASS worldgen_state tunnel_cap=%d m_cave_cap=%d\n",
           TR_WG_TUNNEL_CAP, TR_WG_MCAVE_CAP);
    return 0;
}
