#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "terraria/worldgen_sim.h"

#define B000 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b000"
#define B021 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b021"
#define B022 \
    "/home/infatoshi/dev/luminite/out/cs/schema-v2-20260827/standard/capture-a/b022"

#define CHECK(expr) do { \
    if (!(expr)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #expr); \
        return 1; \
    } \
} while (0)

_Static_assert(sizeof(((tr_worldgen_sim_t){0}).floating_island_house_x)
                   == 30u * sizeof(int32_t),
               "houseX inline 30");
_Static_assert(sizeof(((tr_worldgen_sim_t){0}).floating_island_house_y)
                   == 30u * sizeof(int32_t),
               "houseY inline 30");
_Static_assert(sizeof(((tr_worldgen_sim_t){0}).floating_island_style)
                   == 30u * sizeof(int32_t),
               "style inline 30");
_Static_assert(sizeof(((tr_worldgen_sim_t){0}).sky_lake) == 30u * sizeof(bool),
               "skyLake inline 30");

static int scan_no_heap_island_arrays(void)
{
    FILE *f;
    char *text;
    long len;
    static const char *header = "hellstone/include/terraria/worldgen_sim.h";
    static const char *sim_c = "hellstone/src/worldgen/worldgen_sim.c";

    f = fopen(header, "rb");
    CHECK(f != NULL);
    CHECK(fseek(f, 0, SEEK_END) == 0);
    len = ftell(f);
    CHECK(len > 0);
    CHECK(fseek(f, 0, SEEK_SET) == 0);
    text = (char *)malloc((size_t)len + 1u);
    CHECK(text != NULL);
    CHECK(fread(text, 1, (size_t)len, f) == (size_t)len);
    text[len] = 0;
    fclose(f);
    CHECK(strstr(text, "int32_t floating_island_house_x[30];") != NULL);
    CHECK(strstr(text, "int32_t floating_island_house_y[30];") != NULL);
    CHECK(strstr(text, "int32_t floating_island_style[30];") != NULL);
    CHECK(strstr(text, "bool sky_lake[30];") != NULL);
    CHECK(strstr(text, "uint8_t *tile_solid_top;") != NULL);
    CHECK(strstr(text, "int32_t tile_solid_top_len;") != NULL);
    CHECK(strstr(text, "*floating_island_house_x") == NULL);
    CHECK(strstr(text, "*floating_island_house_y") == NULL);
    CHECK(strstr(text, "*floating_island_style") == NULL);
    CHECK(strstr(text, "*sky_lake") == NULL);
    free(text);

    f = fopen(sim_c, "rb");
    CHECK(f != NULL);
    CHECK(fseek(f, 0, SEEK_END) == 0);
    len = ftell(f);
    CHECK(len > 0);
    CHECK(fseek(f, 0, SEEK_SET) == 0);
    text = (char *)malloc((size_t)len + 1u);
    CHECK(text != NULL);
    CHECK(fread(text, 1, (size_t)len, f) == (size_t)len);
    text[len] = 0;
    fclose(f);
    CHECK(strstr(text, "floating_island_house_x") == NULL);
    CHECK(strstr(text, "floating_island_house_y") == NULL);
    CHECK(strstr(text, "floating_island_style") == NULL);
    CHECK(strstr(text, "free(sim->sky_lake)") == NULL);
    CHECK(strstr(text, "free(sim->tile_solid_top)") != NULL);
    CHECK(strstr(text, "tile_solid_top = (uint8_t *)calloc") != NULL);
    free(text);
    return 0;
}

static const tr_ck_field_t *find_section(const tr_worldgen_sim_t *sim, int section,
                                         const char *name)
{
    int32_t i;
    const tr_ck_section_t *sec;
    const tr_ck_field_t *found = NULL;
    int hits = 0;

    if (sim == NULL || !sim->has_checkpoint || name == NULL
        || section < 0 || section >= TR_CK_BIN_SECTION_COUNT)
        return NULL;
    sec = &sim->checkpoint.bin_section[section];
    for (i = 0; i < sec->field_count; i++) {
        if (strcmp(sec->fields[i].name, name) == 0) {
            hits++;
            found = &sec->fields[i];
        }
    }
    if (hits != 1)
        return NULL;
    return found;
}

static int expect_i32_arr(const tr_ck_field_t *f, const int32_t *got, int32_t cap,
                          const char *name)
{
    int32_t i;

    if (f == NULL || f->value.kind != TR_CK_KIND_ARRAY) {
        fprintf(stderr, "FAIL format-2 %s missing or not array\n", name);
        return 1;
    }
    if (f->value.u.seq.type_name
        && strcmp(f->value.u.seq.type_name, "System.Int32[]") != 0
        && strncmp(f->value.u.seq.type_name, "System.Int32[]", 14) != 0) {
        fprintf(stderr, "FAIL format-2 %s clr_type %s\n", name,
                f->value.u.seq.type_name ? f->value.u.seq.type_name : "null");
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
    }
    printf("%s kind=array clr=System.Int32[] length=%d cap=%d last=%d\n",
           name, (int)f->value.n, (int)cap, (int)got[cap - 1]);
    return 0;
}

static int expect_bool_arr(const tr_ck_field_t *f, const bool *got, int32_t cap,
                           const char *name)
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
        int want;
        int have;

        if (f->value.u.seq.items[i].kind != TR_CK_KIND_BOOL) {
            fprintf(stderr, "FAIL format-2 %s[%d] kind\n", name, (int)i);
            return 1;
        }
        want = f->value.u.seq.items[i].b ? 1 : 0;
        have = got[i] ? 1 : 0;
        if (want != have) {
            fprintf(stderr, "FAIL format-2 %s[%d] expected=%d actual=%d\n",
                    name, (int)i, want, have);
            return 1;
        }
    }
    printf("%s kind=array clr=System.Boolean[] length=%d cap=%d last=%d\n",
           name, (int)f->value.n, (int)cap, got[cap - 1] ? 1 : 0);
    return 0;
}

static int expect_u8_bool_arr(const tr_ck_field_t *f, const uint8_t *got,
                              int32_t got_len, const char *name)
{
    int32_t i;

    if (f == NULL || f->value.kind != TR_CK_KIND_ARRAY) {
        fprintf(stderr, "FAIL format-2 %s missing or not array\n", name);
        return 1;
    }
    if (got == NULL) {
        fprintf(stderr, "FAIL native %s storage is null\n", name);
        return 1;
    }
    if (f->value.n != got_len) {
        fprintf(stderr, "FAIL format-2 %s length expected=%d actual=%d\n",
                name, (int)f->value.n, (int)got_len);
        return 1;
    }
    for (i = 0; i < f->value.n; i++) {
        int want;
        int have;

        if (f->value.u.seq.items[i].kind != TR_CK_KIND_BOOL) {
            fprintf(stderr, "FAIL format-2 %s[%d] kind\n", name, (int)i);
            return 1;
        }
        want = f->value.u.seq.items[i].b ? 1 : 0;
        have = got[i] ? 1 : 0;
        if (want != have) {
            fprintf(stderr, "FAIL format-2 %s[%d] expected=%d actual=%d\n",
                    name, (int)i, want, have);
            return 1;
        }
    }
    printf("%s kind=array clr=System.Boolean[] length=%d last=%d\n",
           name, (int)f->value.n, got_len > 0 ? (got[got_len - 1] ? 1 : 0) : -1);
    return 0;
}

static int inline_storage(const tr_worldgen_sim_t *sim)
{
    const uint8_t *base = (const uint8_t *)sim;
    const uint8_t *end = base + sizeof(*sim);

    CHECK((const uint8_t *)sim->floating_island_house_x >= base
          && (const uint8_t *)sim->floating_island_house_x < end);
    CHECK((const uint8_t *)sim->floating_island_house_y >= base
          && (const uint8_t *)sim->floating_island_house_y < end);
    CHECK((const uint8_t *)sim->floating_island_style >= base
          && (const uint8_t *)sim->floating_island_style < end);
    CHECK((const uint8_t *)sim->sky_lake >= base
          && (const uint8_t *)sim->sky_lake < end);
    CHECK(sim->tile_solid_top != NULL);
    CHECK((const uint8_t *)sim->tile_solid_top < base
          || (const uint8_t *)sim->tile_solid_top >= end);
    return 0;
}

static int prove_boundary(const char *path, const char *label)
{
    tr_worldgen_identity_t id;
    tr_worldgen_sim_t sim;
    const tr_ck_field_t *f;
    int rc;
    int32_t saved_i32;
    bool saved_bool;
    uint8_t saved_u8;
    int32_t i;

    tr_worldgen_identity_default(&id);
    CHECK(tr_worldgen_sim_init(&sim, &id) == TR_WG_OK);
    CHECK(inline_storage(&sim) == 0);
    for (i = 0; i < 30; i++) {
        CHECK(sim.floating_island_house_x[i] == 0);
        CHECK(sim.floating_island_house_y[i] == 0);
        CHECK(sim.floating_island_style[i] == 0);
        CHECK(sim.sky_lake[i] == false);
    }
    rc = tr_worldgen_load_boundary(&sim, path);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL load %s rc=%d\n", label, rc);
        tr_worldgen_sim_free(&sim);
        return 1;
    }
    CHECK(inline_storage(&sim) == 0);
    rc = tr_worldgen_match_boundary(&sim, path, stderr);
    if (rc != TR_WG_OK) {
        fprintf(stderr, "FAIL self-match %s rc=%d\n", label, rc);
        tr_worldgen_sim_free(&sim);
        return 1;
    }
    if (expect_i32_arr(find_section(&sim, 1, "GenVars.floatingIslandHouseX"),
                       sim.floating_island_house_x, 30,
                       "GenVars.floatingIslandHouseX") != 0
        || expect_i32_arr(find_section(&sim, 1, "GenVars.floatingIslandHouseY"),
                          sim.floating_island_house_y, 30,
                          "GenVars.floatingIslandHouseY") != 0
        || expect_i32_arr(find_section(&sim, 1, "GenVars.floatingIslandStyle"),
                          sim.floating_island_style, 30,
                          "GenVars.floatingIslandStyle") != 0
        || expect_bool_arr(find_section(&sim, 1, "GenVars.skyLake"),
                           sim.sky_lake, 30, "GenVars.skyLake") != 0
        || expect_u8_bool_arr(find_section(&sim, 0, "Main.tileSolidTop"),
                              sim.tile_solid_top, sim.tile_solid_top_len,
                              "Main.tileSolidTop") != 0) {
        tr_worldgen_sim_free(&sim);
        return 1;
    }

    saved_i32 = sim.floating_island_house_x[29];
    sim.floating_island_house_x[29] = saved_i32 + 1;
    CHECK(tr_worldgen_match_boundary(&sim, path, NULL) == TR_WG_ERR_MISMATCH);
    sim.floating_island_house_x[29] = saved_i32;

    saved_i32 = sim.floating_island_house_y[29];
    sim.floating_island_house_y[29] = saved_i32 + 1;
    CHECK(tr_worldgen_match_boundary(&sim, path, NULL) == TR_WG_ERR_MISMATCH);
    sim.floating_island_house_y[29] = saved_i32;

    saved_i32 = sim.floating_island_style[29];
    sim.floating_island_style[29] = saved_i32 + 1;
    CHECK(tr_worldgen_match_boundary(&sim, path, NULL) == TR_WG_ERR_MISMATCH);
    sim.floating_island_style[29] = saved_i32;

    saved_bool = sim.sky_lake[29];
    sim.sky_lake[29] = !saved_bool;
    CHECK(tr_worldgen_match_boundary(&sim, path, NULL) == TR_WG_ERR_MISMATCH);
    sim.sky_lake[29] = saved_bool;

    CHECK(sim.tile_solid_top_len > 0);
    saved_u8 = sim.tile_solid_top[sim.tile_solid_top_len - 1];
    sim.tile_solid_top[sim.tile_solid_top_len - 1] = (uint8_t)(saved_u8 ? 0 : 1);
    CHECK(tr_worldgen_match_boundary(&sim, path, NULL) == TR_WG_ERR_MISMATCH);
    sim.tile_solid_top[sim.tile_solid_top_len - 1] = saved_u8;

    CHECK(tr_worldgen_match_boundary(&sim, path, stderr) == TR_WG_OK);

    f = find_section(&sim, 0, "Main.tileSolidTop");
    CHECK(f != NULL);
    CHECK(find_section(&sim, 1, "GenVars.floatingIslandHouseX") != NULL);
    CHECK(find_section(&sim, 1, "GenVars.skyLake") != NULL);

    tr_worldgen_sim_free(&sim);
    CHECK(sim.tile_solid_top == NULL);
    CHECK(sim.tile_solid_top_len == 0);
    return 0;
}

static int test_init_reset(void)
{
    tr_worldgen_identity_t id;
    tr_worldgen_sim_t sim;
    int32_t i;
    uintptr_t house_x;
    uintptr_t house_y;
    uintptr_t style;
    uintptr_t lake;

    tr_worldgen_identity_default(&id);
    CHECK(tr_worldgen_sim_init(&sim, &id) == TR_WG_OK);
    CHECK(inline_storage(&sim) == 0);
    house_x = (uintptr_t)sim.floating_island_house_x;
    house_y = (uintptr_t)sim.floating_island_house_y;
    style = (uintptr_t)sim.floating_island_style;
    lake = (uintptr_t)sim.sky_lake;
    sim.floating_island_house_x[0] = 11;
    sim.floating_island_house_x[29] = 12;
    sim.floating_island_house_y[29] = 13;
    sim.floating_island_style[29] = 14;
    sim.sky_lake[29] = true;
    tr_worldgen_sim_free(&sim);
    CHECK((uintptr_t)sim.floating_island_house_x == house_x);
    CHECK((uintptr_t)sim.floating_island_house_y == house_y);
    CHECK((uintptr_t)sim.floating_island_style == style);
    CHECK((uintptr_t)sim.sky_lake == lake);
    CHECK(sim.tile_solid_top == NULL);
    CHECK(tr_worldgen_sim_init(&sim, &id) == TR_WG_OK);
    CHECK((uintptr_t)sim.floating_island_house_x == house_x);
    CHECK((uintptr_t)sim.floating_island_house_y == house_y);
    CHECK((uintptr_t)sim.floating_island_style == style);
    CHECK((uintptr_t)sim.sky_lake == lake);
    for (i = 0; i < 30; i++) {
        CHECK(sim.floating_island_house_x[i] == 0);
        CHECK(sim.floating_island_house_y[i] == 0);
        CHECK(sim.floating_island_style[i] == 0);
        CHECK(sim.sky_lake[i] == false);
    }
    CHECK(sim.tile_solid_top != NULL);
    CHECK(sim.tile_solid_top_len == 699);
    tr_worldgen_sim_free(&sim);
    return 0;
}

int main(void)
{
    if (scan_no_heap_island_arrays() != 0)
        return 1;
    if (tr_worldgen_matcher_selftest(stderr) != TR_WG_OK)
        return 1;
    if (test_init_reset() != 0)
        return 1;
    if (prove_boundary(B000, "b000") != 0)
        return 1;
    if (prove_boundary(B021, "b021") != 0)
        return 1;
    if (prove_boundary(B022, "b022") != 0)
        return 1;
    printf("PASS island state bindings load match tail reset overflow\n");
    return 0;
}
