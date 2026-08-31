#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "terraria/worldgen_pass_015_support.h"
#include "terraria/worldgen_sim.h"

_Static_assert(TR_WG15_OK == 0, "TR_WG15_OK is 0");
_Static_assert(TR_WG15_CS_EXCEPTION == 1, "TR_WG15_CS_EXCEPTION is positive 1");
_Static_assert(TR_WG_ERR_UNIMPLEMENTED < 0, "UNIMPLEMENTED is fail-closed");
_Static_assert(TR_WG_ERR_INVAL < 0, "INVAL is fail-closed");
_Static_assert(TR_WG_ERR_RANGE < 0, "RANGE is fail-closed");
_Static_assert(TR_WG_ERR_OVERFLOW < 0, "OVERFLOW is fail-closed");
_Static_assert(TR_WG_TILE_COUNTER_CAP == 20, "tileCounterMax is 20");
_Static_assert(TR_WG_MUSHROOM_BIOME_CAP == 50, "maxMushroomBiomes is 50");
_Static_assert(sizeof(((tr_worldgen_sim_t){0}).mushroom_biome_x)
                   == 50u * sizeof(int32_t),
               "mushroom X inline 50");
_Static_assert(sizeof(((tr_worldgen_sim_t){0}).mushroom_biome_y)
                   == 50u * sizeof(int32_t),
               "mushroom Y inline 50");

#define B005 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b005"
#define B006 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b006"
#define B007 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b007"
#define B015 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/constant/capture-c/b015"
#define B016 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/constant/capture-c/b016"
#define B019 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b019"
#define B020 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b020"
#define B022 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b022"

/* Independent Constant-seed b016 primary prefix pin. Not derived from load. */
static const int32_t k_b016_prefix_xy[][2] = {
    {179, 508}, {178, 509}, {179, 509}, {180, 508},
    {180, 509}, {200, 508}, {200, 509}, {201, 509}
};
enum { k_b016_prefix_n = 8 };
static const int32_t k_b016_last_x = 3846;
static const int32_t k_b016_last_y = 629;
static const int32_t k_b016_num_liquid = 5981;

static const int32_t k_b006_tunnel_x[] = {705, 677, 3729, 3321, 3363, 3375};
static const int32_t k_b007_tunnel_x[] = {705, 677, 3729, 3321, 3363, 3375};
static const int32_t k_b007_mcave_x[] = {1190, 2764, 1293, 1901};
static const int32_t k_b007_mcave_y[] = {233, 204, 242, 212};
static const int32_t k_b020_found = 82955;
static const int32_t k_b020_eliminated = 3095;
static const int32_t k_b020_tile_counter_x[] = {
    4189, 4188, 4187, 4186, 4185, 4184, 4183, 4182, 4181, 4180,
    4179, 4179, 4178, 4177, 4176, 4175, 4174, 4173, 4172, 4171
};
static const int32_t k_b020_tile_counter_y[] = {
    1111, 1111, 1111, 1111, 1111, 1111, 1111, 1111, 1111, 1111,
    1111, 1112, 1112, 1112, 1112, 1112, 1112, 1112, 1112, 1112
};
_Static_assert((int)(sizeof(k_b020_tile_counter_x) / sizeof(k_b020_tile_counter_x[0]))
                   == TR_WG_TILE_COUNTER_CAP,
               "b020 tileCounterX pin covers the visit workspace");
_Static_assert((int)(sizeof(k_b020_tile_counter_y) / sizeof(k_b020_tile_counter_y[0]))
                   == TR_WG_TILE_COUNTER_CAP,
               "b020 tileCounterY pin covers the kill workspace");

#define CHECK(expr) do { \
    if (!(expr)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #expr); \
        return 1; \
    } \
} while (0)

static const tr_ck_field_t *find_section(const tr_worldgen_sim_t *sim, int section,
                                         const char *name)
{
    int32_t i;
    const tr_ck_section_t *sec;
    if (sim == NULL || !sim->has_checkpoint || name == NULL
        || section < 0 || section >= TR_CK_BIN_SECTION_COUNT)
        return NULL;
    sec = &sim->checkpoint.bin_section[section];
    for (i = 0; i < sec->field_count; i++) {
        if (strcmp(sec->fields[i].name, name) == 0)
            return &sec->fields[i];
    }
    return NULL;
}

static const tr_ck_field_t *find_world(const tr_worldgen_sim_t *sim, const char *name)
{
    return find_section(sim, 0, name);
}

static const tr_ck_field_t *find_gen(const tr_worldgen_sim_t *sim, const char *name)
{
    return find_section(sim, 1, name);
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

static int expect_point_xy(const tr_ck_field_t *f, const int32_t *got_x,
                           const int32_t *got_y, int32_t cap, const char *name)
{
    int32_t i;
    int32_t used = 0;

    if (f == NULL || f->value.kind != TR_CK_KIND_ARRAY) {
        fprintf(stderr, "FAIL format-2 %s missing or not array\n", name);
        return 1;
    }
    if (f->value.u.seq.type_name
        && strcmp(f->value.u.seq.type_name, "Microsoft.Xna.Framework.Point[]") != 0
        && strncmp(f->value.u.seq.type_name, "Microsoft.Xna.Framework.Point[]", 31) != 0) {
        fprintf(stderr, "FAIL format-2 %s clr_type %s\n", name,
                f->value.u.seq.type_name ? f->value.u.seq.type_name : "null");
        return 1;
    }
    if (f->value.n != cap) {
        fprintf(stderr, "FAIL format-2 %s length expected=%d actual=%d\n",
                name, (int)cap, (int)f->value.n);
        return 1;
    }
    if (got_x == NULL || got_y == NULL) {
        fprintf(stderr, "FAIL native %s storage is null\n", name);
        return 1;
    }
    for (i = 0; i < f->value.n; i++) {
        if (f->value.u.seq.items[i].kind != TR_CK_KIND_POINT) {
            fprintf(stderr, "FAIL format-2 %s[%d] kind\n", name, (int)i);
            return 1;
        }
        if (f->value.u.seq.items[i].u.point.x != got_x[i]
            || f->value.u.seq.items[i].u.point.y != got_y[i]) {
            fprintf(stderr,
                    "FAIL format-2 %s[%d] expected=(%d,%d) actual=(%d,%d)\n",
                    name, (int)i,
                    (int)f->value.u.seq.items[i].u.point.x,
                    (int)f->value.u.seq.items[i].u.point.y,
                    (int)got_x[i], (int)got_y[i]);
            return 1;
        }
        if (got_x[i] != 0 || got_y[i] != 0)
            used = i + 1;
    }
    printf("%s kind=array clr=Microsoft.Xna.Framework.Point[] length=%d cap=%d last_nonzero_index=%d\n",
           name, (int)f->value.n, (int)cap, used > 0 ? used - 1 : -1);
    return 0;
}

static int expect_rect(const tr_ck_field_t *f, const tr_rect_i32_t *got, const char *name)
{
    if (f == NULL || f->value.kind != TR_CK_KIND_RECT) {
        fprintf(stderr, "FAIL format-2 %s missing or not rect\n", name);
        return 1;
    }
    if (got == NULL) {
        fprintf(stderr, "FAIL native %s storage is null\n", name);
        return 1;
    }
    if (got->x != f->value.u.rect.x || got->y != f->value.u.rect.y
        || got->width != f->value.u.rect.w || got->height != f->value.u.rect.h) {
        fprintf(stderr,
                "FAIL format-2 %s expected=(%d,%d,%d,%d) actual=(%d,%d,%d,%d)\n",
                name, (int)f->value.u.rect.x, (int)f->value.u.rect.y,
                (int)f->value.u.rect.w, (int)f->value.u.rect.h,
                (int)got->x, (int)got->y, (int)got->width, (int)got->height);
        return 1;
    }
    printf("%s kind=rect x=%d y=%d w=%d h=%d\n", name, (int)got->x, (int)got->y,
           (int)got->width, (int)got->height);
    return 0;
}

static int mushroom_inline(const tr_worldgen_sim_t *sim)
{
    const uint8_t *base = (const uint8_t *)sim;
    const uint8_t *end = base + sizeof(*sim);

    CHECK((const uint8_t *)sim->mushroom_biome_x >= base
          && (const uint8_t *)(sim->mushroom_biome_x + 50) <= end);
    CHECK((const uint8_t *)sim->mushroom_biome_y >= base
          && (const uint8_t *)(sim->mushroom_biome_y + 50) <= end);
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
    CHECK(sim.snow_min_x != NULL && sim.snow_max_x != NULL);
    CHECK(sim.snow_min_x_len == id.max_tiles_y);
    CHECK(sim.snow_max_x_len == id.max_tiles_y);
    CHECK(sim.tunnel_cap == TR_WG_TUNNEL_CAP);
    CHECK(sim.m_cave_cap == TR_WG_MCAVE_CAP);
    CHECK(sim.tunnel_x != NULL && sim.m_cave_x != NULL && sim.m_cave_y != NULL);
    CHECK(sim.m_cave_x == sim.tunnel_x + TR_WG_TUNNEL_CAP);
    CHECK(sim.m_cave_y == sim.m_cave_x + TR_WG_MCAVE_CAP);
    CHECK(sim.num_tunnels == 0);
    CHECK(sim.num_mcaves == 0);
    CHECK(sim.num_mushroom_biomes == 0);
    CHECK(mushroom_inline(&sim) == 0);
    for (i = 0; i < 50; i++) {
        CHECK(sim.mushroom_biome_x[i] == 0);
        CHECK(sim.mushroom_biome_y[i] == 0);
    }
    CHECK(sim.liquids != NULL && sim.liquid_buffer != NULL);
    CHECK(sim.liquid_cap == TR_WG_LIQUID_CAP);
    CHECK(sim.liquid_buffer_cap == TR_WG_LIQUID_BUFFER_CAP);
    CHECK(sim.liquid.max_liquid == TR_WG_LIQUID_CAP);
    CHECK(sim.liquid.num_liquid == 0);
    CHECK(sim.num_liquid_buffer == 0);
    CHECK(sim.liquids[0].delay == 0 && sim.liquids[0].kill == 0
          && sim.liquids[0].x == 0 && sim.liquids[0].y == 0);
    CHECK(sim.liquids[TR_WG_LIQUID_CAP - 1].x == 0);
    CHECK(sim.liquid_buffer[0].x == 0 && sim.liquid_buffer[0].y == 0);
    CHECK(sim.liquid_buffer[TR_WG_LIQUID_BUFFER_CAP - 1].x == 0);
    CHECK(sim.small_consecutives_found == 0);
    CHECK(sim.small_consecutives_eliminated == 0);
    CHECK(sim.tile_counter_num == 0);
    CHECK(sim.destroy_object == false);
    CHECK(sim.identity.not_the_bees == false);
    CHECK(tr_worldgen_require_not_the_bees_false(&sim) == TR_WG_OK);
    sim.identity.not_the_bees = true;
    CHECK(tr_worldgen_require_not_the_bees_false(&sim) == TR_WG_ERR_UNIMPLEMENTED);
    sim.identity.not_the_bees = false;
    CHECK(tr_worldgen_require_not_the_bees_false(&sim) == TR_WG_OK);
    CHECK(tr_worldgen_require_not_the_bees_false(NULL) == TR_WG_ERR_INVAL);
    for (i = 0; i < TR_WG_TILE_COUNTER_CAP; i++) {
        CHECK(sim.tile_counter_x[i] == 0);
        CHECK(sim.tile_counter_y[i] == 0);
    }
    CHECK(tr_worldgen_tile_counter_visit(&sim, 3, 4) == TR_WG_OK);
    CHECK(sim.tile_counter_num == 1);
    CHECK(sim.tile_counter_x[0] == 3 && sim.tile_counter_y[0] == 4);
    CHECK(sim.tile_counter_x[1] == 0 && sim.tile_counter_y[1] == 0);
    {
        int32_t kx = -1;
        int32_t ky = -1;
        CHECK(tr_worldgen_tile_counter_kill_at(&sim, 0, &kx, &ky) == TR_WG_OK);
        CHECK(kx == 3 && ky == 4);
        CHECK(tr_worldgen_tile_counter_kill_at(&sim, 1, &kx, &ky) == TR_WG_ERR_RANGE);
        CHECK(tr_worldgen_tile_counter_reset(&sim) == TR_WG_OK);
        CHECK(sim.tile_counter_num == 0);
        CHECK(sim.tile_counter_x[0] == 3 && sim.tile_counter_y[0] == 4);
        CHECK(tr_worldgen_tile_counter_kill_at(&sim, 0, &kx, &ky) == TR_WG_ERR_RANGE);
    }
    CHECK(tr_worldgen_tile_counter_reset(&sim) == TR_WG_OK);
    for (i = 0; i < TR_WG_TILE_COUNTER_CAP; i++)
        CHECK(tr_worldgen_tile_counter_visit(&sim, i + 1, i + 100) == TR_WG_OK);
    CHECK(sim.tile_counter_num == TR_WG_TILE_COUNTER_CAP);
    CHECK(tr_worldgen_tile_counter_visit(&sim, 9, 10) == TR_WG_ERR_OVERFLOW);
    CHECK(sim.tile_counter_num == TR_WG_TILE_COUNTER_CAP);
    CHECK(sim.tile_counter_x[TR_WG_TILE_COUNTER_CAP - 1] == TR_WG_TILE_COUNTER_CAP);
    CHECK(sim.tile_counter_y[TR_WG_TILE_COUNTER_CAP - 1] == TR_WG_TILE_COUNTER_CAP + 99);
    sim.tile_counter_num = TR_WG_TILE_COUNTER_CAP + 1;
    {
        int32_t kx = 0;
        int32_t ky = 0;
        CHECK(tr_worldgen_tile_counter_kill_at(&sim, 0, &kx, &ky)
              == TR_WG_ERR_OVERFLOW);
    }
    CHECK(tr_worldgen_tile_counter_reset(&sim) == TR_WG_OK);
    CHECK(sim.tile_counter_num == 0);
    CHECK(tr_worldgen_tile_counter_visit(NULL, 1, 1) == TR_WG_ERR_INVAL);
    CHECK(tr_worldgen_tile_counter_reset(NULL) == TR_WG_ERR_INVAL);
    CHECK(tr_worldgen_tile_counter_kill_at(NULL, 0, NULL, NULL) == TR_WG_ERR_INVAL);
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

    sim.snow_min_x[0] = 11;
    sim.snow_max_x[0] = 22;
    CHECK(tr_worldgen_sim_apply_prepare_defaults(&sim) == TR_WG_OK);
    CHECK(sim.destroy_object == false);
    CHECK(sim.snow_min_x[0] == 0);
    CHECK(sim.snow_max_x[0] == 0);
    CHECK(sim.snow_min_x_len == id.max_tiles_y);
    CHECK(sim.snow_max_x_len == id.max_tiles_y);

    {
        int32_t *old_min = sim.snow_min_x;
        int32_t *old_max = sim.snow_max_x;
        int32_t old_min_len = sim.snow_min_x_len;
        int32_t old_max_len = sim.snow_max_x_len;
        int32_t *tiny_min = (int32_t *)calloc(3u, sizeof(int32_t));
        int32_t *tiny_max = (int32_t *)calloc(2u, sizeof(int32_t));

        CHECK(tiny_min != NULL && tiny_max != NULL);
        tiny_min[0] = 5;
        tiny_min[1] = 6;
        tiny_min[2] = 7;
        tiny_max[0] = 8;
        tiny_max[1] = 9;
        sim.snow_min_x = tiny_min;
        sim.snow_min_x_len = 3;
        sim.snow_max_x = tiny_max;
        sim.snow_max_x_len = 2;
        CHECK(tr_worldgen_sim_apply_prepare_defaults(&sim) == TR_WG_OK);
        CHECK(tiny_min[0] == 0 && tiny_min[1] == 0 && tiny_min[2] == 0);
        CHECK(tiny_max[0] == 0 && tiny_max[1] == 0);
        CHECK(sim.snow_min_x_len == 3);
        CHECK(sim.snow_max_x_len == 2);
        free(tiny_min);
        free(tiny_max);
        sim.snow_min_x = old_min;
        sim.snow_max_x = old_max;
        sim.snow_min_x_len = old_min_len;
        sim.snow_max_x_len = old_max_len;
    }

    tr_worldgen_sim_free(&sim);
    CHECK(sim.snow_min_x == NULL && sim.snow_max_x == NULL);
    CHECK(sim.snow_min_x_len == 0 && sim.snow_max_x_len == 0);
    CHECK(sim.liquids == NULL && sim.liquid_buffer == NULL);
    CHECK(sim.liquid_cap == 0 && sim.liquid_buffer_cap == 0);
    CHECK(sim.liquid.num_liquid == 0 && sim.num_liquid_buffer == 0);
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
    f = find_gen(&sim, "GenVars.snowMinX");
    if (f == NULL || f->value.kind != TR_CK_KIND_ARRAY
        || f->value.n != sim.snow_min_x_len || sim.snow_min_x == NULL) {
        fprintf(stderr, "FAIL %s snow_min_x_len expected=%d actual=%d\n",
                label, f ? (int)f->value.n : -1, (int)sim.snow_min_x_len);
        tr_worldgen_sim_free(&sim);
        return 1;
    }
    f = find_gen(&sim, "GenVars.snowMaxX");
    if (f == NULL || f->value.kind != TR_CK_KIND_ARRAY
        || f->value.n != sim.snow_max_x_len || sim.snow_max_x == NULL) {
        fprintf(stderr, "FAIL %s snow_max_x_len expected=%d actual=%d\n",
                label, f ? (int)f->value.n : -1, (int)sim.snow_max_x_len);
        tr_worldgen_sim_free(&sim);
        return 1;
    }
    printf("%s snow_min_x_len=%d snow_max_x_len=%d max_tiles_y=%d\n",
           label, (int)sim.snow_min_x_len, (int)sim.snow_max_x_len,
           (int)sim.identity.max_tiles_y);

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

    if (expect_i32(find_gen(&sim, "GenVars.numMushroomBiomes"),
                   sim.num_mushroom_biomes, "GenVars.numMushroomBiomes") != 0
        || expect_point_xy(find_gen(&sim, "GenVars.mushroomBiomesPosition"),
                           sim.mushroom_biome_x, sim.mushroom_biome_y, 50,
                           "GenVars.mushroomBiomesPosition") != 0
        || expect_rect(find_gen(&sim, "GenVars.UndergroundDesertLocation"),
                       &sim.underground_desert_location,
                       "GenVars.UndergroundDesertLocation") != 0) {
        tr_worldgen_sim_free(&sim);
        return 1;
    }
    CHECK(sim.num_mushroom_biomes >= 0);
    CHECK(sim.num_mushroom_biomes <= 50);
    CHECK(mushroom_inline(&sim) == 0);

    saved = sim.mushroom_biome_x[49];
    sim.mushroom_biome_x[49] = saved + 1;
    rc = tr_worldgen_match_boundary(&sim, path, NULL);
    if (rc != TR_WG_ERR_MISMATCH) {
        fprintf(stderr, "FAIL %s mushroom X tail mutation did not mismatch rc=%d\n",
                label, rc);
        tr_worldgen_sim_free(&sim);
        return 1;
    }
    sim.mushroom_biome_x[49] = saved;
    saved = sim.mushroom_biome_y[49];
    sim.mushroom_biome_y[49] = saved + 1;
    rc = tr_worldgen_match_boundary(&sim, path, NULL);
    if (rc != TR_WG_ERR_MISMATCH) {
        fprintf(stderr, "FAIL %s mushroom Y tail mutation did not mismatch rc=%d\n",
                label, rc);
        tr_worldgen_sim_free(&sim);
        return 1;
    }
    sim.mushroom_biome_y[49] = saved;

    CHECK(tr_worldgen_match_boundary(&sim, path, stderr) == TR_WG_OK);
    tr_worldgen_sim_free(&sim);
    return 0;
}

static const tr_ck_field_t *find_work(const tr_worldgen_sim_t *sim, const char *name)
{
    int32_t i;
    const tr_ck_section_t *sec;

    if (sim == NULL || !sim->has_checkpoint || name == NULL)
        return NULL;
    sec = &sim->checkpoint.bin_section[4];
    for (i = 0; i < sec->field_count; i++) {
        if (strcmp(sec->fields[i].name, name) == 0)
            return &sec->fields[i];
    }
    return NULL;
}

static int object_i32(const tr_ck_value_t *item, const char *name, int32_t *out)
{
    int32_t i;

    if (item == NULL || item->kind != TR_CK_KIND_OBJECT || name == NULL || out == NULL)
        return 1;
    for (i = 0; i < item->n; i++) {
        if (strcmp(item->u.object.names[i], name) == 0) {
            if (item->u.object.fields[i].kind != TR_CK_KIND_I32)
                return 1;
            *out = item->u.object.fields[i].u.i32;
            return 0;
        }
    }
    return 1;
}

static int expect_liquid_queue(const tr_ck_field_t *f, const tr_worldgen_liquid_t *got,
                               int32_t cap, const char *name)
{
    int32_t i;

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
        int32_t delay = 0, kill = 0, x = 0, y = 0;
        const tr_ck_value_t *item = &f->value.u.seq.items[i];

        if (item->kind != TR_CK_KIND_OBJECT
            || object_i32(item, "delay", &delay) != 0
            || object_i32(item, "kill", &kill) != 0
            || object_i32(item, "x", &x) != 0
            || object_i32(item, "y", &y) != 0) {
            fprintf(stderr, "FAIL format-2 %s[%d] layout\n", name, (int)i);
            return 1;
        }
        if (got[i].delay != delay || got[i].kill != kill
            || got[i].x != x || got[i].y != y) {
            fprintf(stderr,
                    "FAIL format-2 %s[%d] expected=(%d,%d,%d,%d) actual=(%d,%d,%d,%d)\n",
                    name, (int)i, (int)delay, (int)kill, (int)x, (int)y,
                    (int)got[i].delay, (int)got[i].kill, (int)got[i].x,
                    (int)got[i].y);
            return 1;
        }
    }
    printf("%s kind=array clr=Terraria.Liquid[] length=%d cap=%d\n",
           name, (int)f->value.n, (int)cap);
    return 0;
}

static int expect_liquid_buffer(const tr_ck_field_t *f,
                                const tr_worldgen_liquid_buffer_t *got,
                                int32_t cap, const char *name)
{
    int32_t i;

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
        int32_t x = 0, y = 0;
        const tr_ck_value_t *item = &f->value.u.seq.items[i];

        if (item->kind != TR_CK_KIND_OBJECT
            || object_i32(item, "x", &x) != 0
            || object_i32(item, "y", &y) != 0) {
            fprintf(stderr, "FAIL format-2 %s[%d] layout\n", name, (int)i);
            return 1;
        }
        if (got[i].x != x || got[i].y != y) {
            fprintf(stderr, "FAIL format-2 %s[%d] expected=(%d,%d) actual=(%d,%d)\n",
                    name, (int)i, (int)x, (int)y, (int)got[i].x, (int)got[i].y);
            return 1;
        }
    }
    printf("%s kind=array clr=Terraria.LiquidBuffer[] length=%d cap=%d\n",
           name, (int)f->value.n, (int)cap);
    return 0;
}

static int prove_b016_active_prefix(const tr_worldgen_sim_t *sim)
{
    int32_t i;
    int32_t j;
    int32_t unique = 0;

    CHECK(sim->liquid.num_liquid == k_b016_num_liquid);
    CHECK(sim->num_liquid_buffer == 0);
    CHECK(k_b016_prefix_n < k_b016_num_liquid);
    for (i = 0; i < k_b016_prefix_n; i++) {
        CHECK(sim->liquids[i].delay == 0);
        CHECK(sim->liquids[i].kill == 0);
        CHECK(sim->liquids[i].x == k_b016_prefix_xy[i][0]);
        CHECK(sim->liquids[i].y == k_b016_prefix_xy[i][1]);
    }
    CHECK(sim->liquids[k_b016_num_liquid - 1].delay == 0);
    CHECK(sim->liquids[k_b016_num_liquid - 1].kill == 0);
    CHECK(sim->liquids[k_b016_num_liquid - 1].x == k_b016_last_x);
    CHECK(sim->liquids[k_b016_num_liquid - 1].y == k_b016_last_y);
    CHECK(sim->liquids[k_b016_num_liquid].delay == 0);
    CHECK(sim->liquids[k_b016_num_liquid].kill == 0);
    CHECK(sim->liquids[k_b016_num_liquid].x == 0);
    CHECK(sim->liquids[k_b016_num_liquid].y == 0);
    for (i = 0; i < sim->liquid.num_liquid; i++) {
        CHECK(sim->liquids[i].delay == 0);
        CHECK(sim->liquids[i].kill == 0);
        for (j = 0; j < i; j++) {
            if (sim->liquids[j].x == sim->liquids[i].x
                && sim->liquids[j].y == sim->liquids[i].y) {
                fprintf(stderr, "FAIL b016 duplicate primary cell %d,%d at %d and %d\n",
                        (int)sim->liquids[i].x, (int)sim->liquids[i].y, (int)j, (int)i);
                return 1;
            }
        }
        unique++;
    }
    for (i = sim->liquid.num_liquid; i < sim->liquid_cap; i++) {
        CHECK(sim->liquids[i].delay == 0 && sim->liquids[i].kill == 0
              && sim->liquids[i].x == 0 && sim->liquids[i].y == 0);
    }
    for (i = 0; i < sim->liquid_buffer_cap; i++)
        CHECK(sim->liquid_buffer[i].x == 0 && sim->liquid_buffer[i].y == 0);
    /* Census unique count is a clue. Exact slot fields are the gate. */
    CHECK(unique == k_b016_num_liquid);
    printf("b016 active_prefix count=%d unique=%d first=(%d,%d) last=(%d,%d) unused_zero=%d buffer_zero=%d\n",
           (int)sim->liquid.num_liquid, (int)unique,
           (int)sim->liquids[0].x, (int)sim->liquids[0].y,
           (int)k_b016_last_x, (int)k_b016_last_y,
           (int)(sim->liquid_cap - sim->liquid.num_liquid),
           (int)sim->liquid_buffer_cap);
    return 0;
}

static int prove_liquid_boundary(const char *path, const char *label, int32_t want_num)
{
    tr_worldgen_identity_t id;
    tr_worldgen_sim_t sim;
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
    if (expect_i32(find_work(&sim, "Liquid.numLiquid"), sim.liquid.num_liquid,
                   "Liquid.numLiquid") != 0
        || expect_i32(find_work(&sim, "LiquidBuffer.numLiquidBuffer"),
                      sim.num_liquid_buffer, "LiquidBuffer.numLiquidBuffer") != 0) {
        tr_worldgen_sim_free(&sim);
        return 1;
    }
    CHECK(sim.liquid.num_liquid == want_num);
    CHECK(sim.num_liquid_buffer == 0);
    CHECK(sim.liquid_cap == TR_WG_LIQUID_CAP);
    CHECK(sim.liquid_buffer_cap == TR_WG_LIQUID_BUFFER_CAP);
    if (expect_liquid_queue(find_work(&sim, "Main.liquid"), sim.liquids,
                            sim.liquid_cap, "Main.liquid") != 0
        || expect_liquid_buffer(find_work(&sim, "Main.liquidBuffer"),
                                sim.liquid_buffer, sim.liquid_buffer_cap,
                                "Main.liquidBuffer") != 0) {
        tr_worldgen_sim_free(&sim);
        return 1;
    }
    if (want_num == k_b016_num_liquid && prove_b016_active_prefix(&sim) != 0) {
        tr_worldgen_sim_free(&sim);
        return 1;
    }
    if (want_num == 0) {
        CHECK(sim.liquids[0].x == 0 && sim.liquids[0].y == 0);
        CHECK(sim.liquid_buffer[0].x == 0 && sim.liquid_buffer[0].y == 0);
    }

    saved = sim.liquids[0].x;
    sim.liquids[0].x = saved + 1;
    rc = tr_worldgen_match_boundary(&sim, path, NULL);
    if (rc != TR_WG_ERR_MISMATCH) {
        fprintf(stderr, "FAIL %s primary mutation did not mismatch rc=%d\n",
                label, rc);
        tr_worldgen_sim_free(&sim);
        return 1;
    }
    sim.liquids[0].x = saved;
    saved = sim.liquid_buffer[0].x;
    sim.liquid_buffer[0].x = saved + 1;
    rc = tr_worldgen_match_boundary(&sim, path, NULL);
    if (rc != TR_WG_ERR_MISMATCH) {
        fprintf(stderr, "FAIL %s buffer mutation did not mismatch rc=%d\n",
                label, rc);
        tr_worldgen_sim_free(&sim);
        return 1;
    }
    sim.liquid_buffer[0].x = saved;
    CHECK(tr_worldgen_match_boundary(&sim, path, stderr) == TR_WG_OK);
    tr_worldgen_sim_free(&sim);
    return 0;
}

static int test_liquid_reload(void)
{
    tr_worldgen_identity_t id;
    tr_worldgen_sim_t sim;

    tr_worldgen_identity_default(&id);
    CHECK(tr_worldgen_sim_init(&sim, &id) == TR_WG_OK);
    CHECK(tr_worldgen_load_boundary(&sim, B015) == TR_WG_OK);
    CHECK(sim.liquid.num_liquid == 0);
    CHECK(tr_worldgen_match_boundary(&sim, B015, stderr) == TR_WG_OK);
    CHECK(tr_worldgen_load_boundary(&sim, B016) == TR_WG_OK);
    CHECK(sim.liquid.num_liquid == k_b016_num_liquid);
    CHECK(sim.liquids[0].x == k_b016_prefix_xy[0][0]);
    CHECK(sim.liquids[0].y == k_b016_prefix_xy[0][1]);
    CHECK(tr_worldgen_match_boundary(&sim, B016, stderr) == TR_WG_OK);
    CHECK(tr_worldgen_load_boundary(&sim, B015) == TR_WG_OK);
    CHECK(sim.liquid.num_liquid == 0);
    CHECK(sim.num_liquid_buffer == 0);
    CHECK(sim.liquids[0].x == 0 && sim.liquids[0].y == 0);
    CHECK(sim.liquids[k_b016_num_liquid - 1].x == 0);
    CHECK(tr_worldgen_match_boundary(&sim, B015, stderr) == TR_WG_OK);
    tr_worldgen_sim_free(&sim);
    CHECK(sim.liquids == NULL && sim.liquid_buffer == NULL);
    return 0;
}

static int prove_pass19_state(const char *path, const char *label,
                              int32_t want_found, int32_t want_elim,
                              int32_t want_num, const int32_t *want_x,
                              const int32_t *want_y)
{
    tr_worldgen_identity_t id;
    tr_worldgen_sim_t sim;
    int rc;
    int32_t saved;
    int32_t i;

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
    CHECK(sim.identity.not_the_bees == false);
    CHECK(tr_worldgen_require_not_the_bees_false(&sim) == TR_WG_OK);
    if (expect_i32(find_world(&sim, "WorldGen.SmallConsecutivesFound"),
                   sim.small_consecutives_found,
                   "WorldGen.SmallConsecutivesFound") != 0
        || expect_i32(find_world(&sim, "WorldGen.SmallConsecutivesEliminated"),
                      sim.small_consecutives_eliminated,
                      "WorldGen.SmallConsecutivesEliminated") != 0
        || expect_i32(find_world(&sim, "WorldGen.tileCounterNum"),
                      sim.tile_counter_num, "WorldGen.tileCounterNum") != 0) {
        tr_worldgen_sim_free(&sim);
        return 1;
    }
    CHECK(sim.small_consecutives_found == want_found);
    CHECK(sim.small_consecutives_eliminated == want_elim);
    CHECK(sim.tile_counter_num == want_num);
    CHECK(sim.destroy_object == false);
    {
        const tr_ck_field_t *df = find_world(&sim, "WorldGen.destroyObject");
        uint64_t d0;
        uint64_t d1;

        if (df == NULL || df->value.kind != TR_CK_KIND_BOOL || df->value.b) {
            fprintf(stderr, "FAIL %s WorldGen.destroyObject not false bool\n",
                    label);
            tr_worldgen_sim_free(&sim);
            return 1;
        }
        d0 = tr_worldgen_reset_fields_digest(&sim);
        sim.destroy_object = true;
        d1 = tr_worldgen_reset_fields_digest(&sim);
        if (d0 == d1) {
            fprintf(stderr, "FAIL %s destroy_object digest unchanged\n", label);
            tr_worldgen_sim_free(&sim);
            return 1;
        }
        rc = tr_worldgen_match_boundary(&sim, path, NULL);
        if (rc != TR_WG_ERR_MISMATCH) {
            fprintf(stderr, "FAIL %s destroyObject mutation rc=%d\n", label, rc);
            tr_worldgen_sim_free(&sim);
            return 1;
        }
        sim.destroy_object = false;
        if (tr_worldgen_reset_fields_digest(&sim) != d0) {
            fprintf(stderr, "FAIL %s destroy_object digest did not restore\n",
                    label);
            tr_worldgen_sim_free(&sim);
            return 1;
        }
        CHECK(tr_worldgen_match_boundary(&sim, path, stderr) == TR_WG_OK);
    }
    if (expect_i32_arr(find_world(&sim, "WorldGen.tileCounterX"),
                       sim.tile_counter_x, TR_WG_TILE_COUNTER_CAP,
                       "WorldGen.tileCounterX") != 0
        || expect_i32_arr(find_world(&sim, "WorldGen.tileCounterY"),
                          sim.tile_counter_y, TR_WG_TILE_COUNTER_CAP,
                          "WorldGen.tileCounterY") != 0) {
        tr_worldgen_sim_free(&sim);
        return 1;
    }
    for (i = 0; i < TR_WG_TILE_COUNTER_CAP; i++) {
        CHECK(sim.tile_counter_x[i] == want_x[i]);
        CHECK(sim.tile_counter_y[i] == want_y[i]);
    }
    for (i = 0; i < sim.tile_counter_num; i++) {
        int32_t kx = -1;
        int32_t ky = -1;
        CHECK(tr_worldgen_tile_counter_kill_at(&sim, i, &kx, &ky) == TR_WG_OK);
        CHECK(kx == want_x[i] && ky == want_y[i]);
    }
    printf("%s SmallConsecutivesFound=%d SmallConsecutivesEliminated=%d "
           "tileCounterNum=%d tile_counter_cap=%d notTheBees=%d\n",
           label, (int)sim.small_consecutives_found,
           (int)sim.small_consecutives_eliminated, (int)sim.tile_counter_num,
           TR_WG_TILE_COUNTER_CAP, sim.identity.not_the_bees ? 1 : 0);

    saved = sim.small_consecutives_found;
    sim.small_consecutives_found = saved + 1;
    rc = tr_worldgen_match_boundary(&sim, path, NULL);
    if (rc != TR_WG_ERR_MISMATCH) {
        fprintf(stderr, "FAIL %s SmallConsecutivesFound mutation rc=%d\n",
                label, rc);
        tr_worldgen_sim_free(&sim);
        return 1;
    }
    sim.small_consecutives_found = saved;

    saved = sim.small_consecutives_eliminated;
    sim.small_consecutives_eliminated = saved + 1;
    rc = tr_worldgen_match_boundary(&sim, path, NULL);
    if (rc != TR_WG_ERR_MISMATCH) {
        fprintf(stderr, "FAIL %s SmallConsecutivesEliminated mutation rc=%d\n",
                label, rc);
        tr_worldgen_sim_free(&sim);
        return 1;
    }
    sim.small_consecutives_eliminated = saved;

    saved = sim.tile_counter_x[0];
    sim.tile_counter_x[0] = saved + 1;
    rc = tr_worldgen_match_boundary(&sim, path, NULL);
    if (rc != TR_WG_ERR_MISMATCH) {
        fprintf(stderr, "FAIL %s tileCounterX mutation rc=%d\n", label, rc);
        tr_worldgen_sim_free(&sim);
        return 1;
    }
    sim.tile_counter_x[0] = saved;

    saved = sim.tile_counter_y[0];
    sim.tile_counter_y[0] = saved + 1;
    rc = tr_worldgen_match_boundary(&sim, path, NULL);
    if (rc != TR_WG_ERR_MISMATCH) {
        fprintf(stderr, "FAIL %s tileCounterY mutation rc=%d\n", label, rc);
        tr_worldgen_sim_free(&sim);
        return 1;
    }
    sim.tile_counter_y[0] = saved;

    saved = sim.tile_counter_num;
    sim.tile_counter_num = saved + 1;
    rc = tr_worldgen_match_boundary(&sim, path, NULL);
    if (rc != TR_WG_ERR_MISMATCH) {
        fprintf(stderr, "FAIL %s tileCounterNum mutation rc=%d\n", label, rc);
        tr_worldgen_sim_free(&sim);
        return 1;
    }
    sim.tile_counter_num = saved;

    sim.identity.not_the_bees = true;
    CHECK(tr_worldgen_require_not_the_bees_false(&sim) == TR_WG_ERR_UNIMPLEMENTED);
    rc = tr_worldgen_match_boundary(&sim, path, NULL);
    if (rc != TR_WG_ERR_MISMATCH) {
        fprintf(stderr, "FAIL %s notTheBees true mutation rc=%d\n", label, rc);
        tr_worldgen_sim_free(&sim);
        return 1;
    }
    sim.identity.not_the_bees = false;
    CHECK(tr_worldgen_require_not_the_bees_false(&sim) == TR_WG_OK);
    CHECK(tr_worldgen_match_boundary(&sim, path, stderr) == TR_WG_OK);
    tr_worldgen_sim_free(&sim);
    return 0;
}

static int test_pass19_reload(void)
{
    tr_worldgen_identity_t id;
    tr_worldgen_sim_t sim;

    tr_worldgen_identity_default(&id);
    CHECK(tr_worldgen_sim_init(&sim, &id) == TR_WG_OK);
    CHECK(tr_worldgen_load_boundary(&sim, B019) == TR_WG_OK);
    CHECK(sim.small_consecutives_found == 0);
    CHECK(sim.small_consecutives_eliminated == 0);
    CHECK(sim.tile_counter_num == 0);
    CHECK(sim.destroy_object == false);
    CHECK(sim.identity.not_the_bees == false);
    CHECK(tr_worldgen_load_boundary(&sim, B020) == TR_WG_OK);
    CHECK(sim.destroy_object == false);
    CHECK(sim.small_consecutives_found == k_b020_found);
    CHECK(sim.small_consecutives_eliminated == k_b020_eliminated);
    CHECK(sim.tile_counter_num == TR_WG_TILE_COUNTER_CAP);
    CHECK(sim.tile_counter_x[0] == k_b020_tile_counter_x[0]);
    CHECK(sim.tile_counter_y[0] == k_b020_tile_counter_y[0]);
    CHECK(tr_worldgen_match_boundary(&sim, B020, stderr) == TR_WG_OK);
    CHECK(tr_worldgen_load_boundary(&sim, B019) == TR_WG_OK);
    CHECK(sim.small_consecutives_found == 0);
    CHECK(sim.small_consecutives_eliminated == 0);
    CHECK(sim.tile_counter_num == 0);
    CHECK(sim.destroy_object == false);
    CHECK(sim.tile_counter_x[0] == 0 && sim.tile_counter_y[0] == 0);
    CHECK(sim.tile_counter_x[TR_WG_TILE_COUNTER_CAP - 1] == 0);
    CHECK(tr_worldgen_match_boundary(&sim, B019, stderr) == TR_WG_OK);
    tr_worldgen_sim_free(&sim);
    return 0;
}

static int prove_mushroom_boundary(const char *path, const char *label)
{
    tr_worldgen_identity_t id;
    tr_worldgen_sim_t sim;
    int rc;
    int32_t saved;
    int32_t i;
    uintptr_t x_addr;
    uintptr_t y_addr;

    tr_worldgen_identity_default(&id);
    CHECK(tr_worldgen_sim_init(&sim, &id) == TR_WG_OK);
    CHECK(mushroom_inline(&sim) == 0);
    x_addr = (uintptr_t)sim.mushroom_biome_x;
    y_addr = (uintptr_t)sim.mushroom_biome_y;
    for (i = 0; i < 50; i++) {
        CHECK(sim.mushroom_biome_x[i] == 0);
        CHECK(sim.mushroom_biome_y[i] == 0);
    }
    CHECK(sim.num_mushroom_biomes == 0);
    rc = tr_worldgen_load_boundary(&sim, path);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL mushroom load %s rc=%d\n", label, rc);
        tr_worldgen_sim_free(&sim);
        return 1;
    }
    CHECK((uintptr_t)sim.mushroom_biome_x == x_addr);
    CHECK((uintptr_t)sim.mushroom_biome_y == y_addr);
    CHECK(mushroom_inline(&sim) == 0);
    rc = tr_worldgen_match_boundary(&sim, path, stderr);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL mushroom self-match %s rc=%d\n", label, rc);
        tr_worldgen_sim_free(&sim);
        return 1;
    }
    if (expect_i32(find_gen(&sim, "GenVars.numMushroomBiomes"),
                   sim.num_mushroom_biomes, "GenVars.numMushroomBiomes") != 0
        || expect_point_xy(find_gen(&sim, "GenVars.mushroomBiomesPosition"),
                           sim.mushroom_biome_x, sim.mushroom_biome_y, 50,
                           "GenVars.mushroomBiomesPosition") != 0
        || expect_rect(find_gen(&sim, "GenVars.UndergroundDesertLocation"),
                       &sim.underground_desert_location,
                       "GenVars.UndergroundDesertLocation") != 0) {
        tr_worldgen_sim_free(&sim);
        return 1;
    }
    CHECK(sim.num_mushroom_biomes >= 0 && sim.num_mushroom_biomes <= 50);
    saved = sim.mushroom_biome_x[49];
    sim.mushroom_biome_x[49] = saved + 1;
    CHECK(tr_worldgen_match_boundary(&sim, path, NULL) == TR_WG_ERR_MISMATCH);
    sim.mushroom_biome_x[49] = saved;
    saved = sim.mushroom_biome_y[49];
    sim.mushroom_biome_y[49] = saved + 1;
    CHECK(tr_worldgen_match_boundary(&sim, path, NULL) == TR_WG_ERR_MISMATCH);
    sim.mushroom_biome_y[49] = saved;
    CHECK(tr_worldgen_match_boundary(&sim, path, stderr) == TR_WG_OK);
    tr_worldgen_sim_free(&sim);
    CHECK((uintptr_t)sim.mushroom_biome_x == x_addr);
    CHECK((uintptr_t)sim.mushroom_biome_y == y_addr);
    return 0;
}

static int test_mushroom_reset(void)
{
    tr_worldgen_identity_t id;
    tr_worldgen_sim_t sim;
    uintptr_t x_addr;
    uintptr_t y_addr;
    int32_t i;

    tr_worldgen_identity_default(&id);
    CHECK(tr_worldgen_sim_init(&sim, &id) == TR_WG_OK);
    CHECK(mushroom_inline(&sim) == 0);
    x_addr = (uintptr_t)sim.mushroom_biome_x;
    y_addr = (uintptr_t)sim.mushroom_biome_y;
    CHECK(tr_worldgen_load_boundary(&sim, B022) == TR_WG_OK);
    CHECK((uintptr_t)sim.mushroom_biome_x == x_addr);
    CHECK((uintptr_t)sim.mushroom_biome_y == y_addr);
    sim.mushroom_biome_x[0] = 11;
    sim.mushroom_biome_x[49] = 12;
    sim.mushroom_biome_y[49] = 13;
    sim.num_mushroom_biomes = 7;
    tr_worldgen_sim_free(&sim);
    CHECK((uintptr_t)sim.mushroom_biome_x == x_addr);
    CHECK((uintptr_t)sim.mushroom_biome_y == y_addr);
    CHECK(tr_worldgen_sim_init(&sim, &id) == TR_WG_OK);
    CHECK((uintptr_t)sim.mushroom_biome_x == x_addr);
    CHECK((uintptr_t)sim.mushroom_biome_y == y_addr);
    CHECK(sim.num_mushroom_biomes == 0);
    for (i = 0; i < 50; i++) {
        CHECK(sim.mushroom_biome_x[i] == 0);
        CHECK(sim.mushroom_biome_y[i] == 0);
    }
    CHECK(tr_worldgen_load_boundary(&sim, B005) == TR_WG_OK);
    CHECK(sim.num_mushroom_biomes == 0);
    CHECK(sim.mushroom_biome_x[0] == 0 && sim.mushroom_biome_y[0] == 0);
    CHECK(sim.mushroom_biome_x[49] == 0 && sim.mushroom_biome_y[49] == 0);
    CHECK(tr_worldgen_match_boundary(&sim, B005, stderr) == TR_WG_OK);
    tr_worldgen_sim_free(&sim);
    return 0;
}

int main(void)
{
    static const int32_t zeros[TR_WG_TILE_COUNTER_CAP];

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
    if (prove_liquid_boundary(B015, "b015", 0) != 0)
        return 1;
    if (prove_liquid_boundary(B016, "b016", k_b016_num_liquid) != 0)
        return 1;
    if (test_liquid_reload() != 0)
        return 1;
    if (prove_pass19_state(B019, "b019", 0, 0, 0, zeros, zeros) != 0)
        return 1;
    if (prove_pass19_state(B020, "b020", k_b020_found, k_b020_eliminated,
                           TR_WG_TILE_COUNTER_CAP, k_b020_tile_counter_x,
                           k_b020_tile_counter_y) != 0)
        return 1;
    if (test_pass19_reload() != 0)
        return 1;
    if (prove_mushroom_boundary(B005, "b005") != 0)
        return 1;
    if (prove_mushroom_boundary(B022, "b022") != 0)
        return 1;
    if (test_mushroom_reset() != 0)
        return 1;
    printf("PASS worldgen_state tunnel_cap=%d m_cave_cap=%d liquid_cap=%d "
           "liquid_buffer_cap=%d tile_counter_cap=%d mushroom_cap=%d snow_len_fields=1\n",
           TR_WG_TUNNEL_CAP, TR_WG_MCAVE_CAP, TR_WG_LIQUID_CAP,
           TR_WG_LIQUID_BUFFER_CAP, TR_WG_TILE_COUNTER_CAP,
           TR_WG_MUSHROOM_BIOME_CAP);
    return 0;
}
