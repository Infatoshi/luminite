#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#include "terraria/tick_checkpoint.h"

#define FIXTURE "/home/infatoshi/dev/luminite/out/cs/tick/selftest-tick_codec/a"
#define MUT_DIR "../out/hellstone/tick-mutated-test"
#define ARENA_BYTES ((size_t)3 * 1024 * 1024 * 1024)

static int g_fails;

static void check(int ok, const char *name)
{
    if (!ok) {
        fprintf(stderr, "FAIL %s\n", name);
        g_fails++;
    }
}

static int mkdir_p(const char *path)
{
    char tmp[4096];
    size_t i;
    size_t n = strlen(path);
    if (n >= sizeof(tmp)) return -1;
    memcpy(tmp, path, n + 1);
    for (i = 1; i < n; i++) {
        if (tmp[i] == '/') {
            tmp[i] = 0;
            if (mkdir(tmp, 0755) != 0 && errno != EEXIST) return -1;
            tmp[i] = '/';
        }
    }
    if (mkdir(tmp, 0755) != 0 && errno != EEXIST) return -1;
    return 0;
}

static tr_ck_field_t *first_i32(tr_tick_checkpoint_t *ck)
{
    int32_t i;
    tr_ck_section_t *sec = &ck->bin_section[0];
    for (i = 0; i < sec->field_count; i++) {
        if (sec->fields[i].value.kind == TR_CK_KIND_I32)
            return &sec->fields[i];
    }
    return NULL;
}

int main(void)
{
    void *mem;
    tr_ck_arena_t arena;
    tr_tick_checkpoint_t ck;
    char err[512];
    int rc;
    uint8_t kind = 0;
    const char *clr = NULL;
    uint8_t skip[TR_CK_SECTION_COUNT][TR_CK_DIGEST_LEN];
    char orig_wg[65];
    char orig_col[65];
    char orig_root[65];
    char orig_tiles[65];
    int32_t orig_i32 = 0;
    const char *mut_name = NULL;
    tr_ck_field_t *fld;

    check(strcmp(tr_tick_schema_sha256_hex(),
                 "c95613712fdc0c2e94b178ce67f5c46c8175274072629062d052483a68a243e0") == 0,
          "schema sha256");
    check(tr_tick_schema_field_count() == 3863, "field_count");
    check(tr_tick_schema_include_count() == 3216, "include_count");
    check(tr_tick_schema_layout_count() == 96, "layout_count");
    check(tr_tick_packed_count(0) == 1297, "world_globals packed");
    check(tr_tick_packed_count(1) == 141, "generation_globals packed");
    check(tr_tick_packed_count(2) == 1, "structures packed");
    check(tr_tick_packed_count(3) == 11, "collections packed");
    check(tr_tick_packed_count(4) == 19, "work packed");
    check(tr_tick_packed_count(5) == 5, "random packed");
    check(tr_tick_packed_lookup(3, "Main.npc", &kind, &clr) == 0, "lookup Main.npc");
    check(kind == 14, "Main.npc kind array");
    check(tr_tick_packed_lookup(3, "DoesNot.Exist", &kind, &clr) != 0, "unknown packed field");
    check(tr_tick_layout_index("Terraria.NPC") >= 0, "NPC layout");
    check(tr_tick_layout_index("Terraria.Player") >= 0, "Player layout");
    check(tr_tick_layout_index("Not.A.Type") < 0, "unknown layout");
    check(tr_tick_layout_n(tr_tick_layout_index("Terraria.NPC")) == 165, "NPC field count");
    check(tr_tick_layout_n(tr_tick_layout_index("Terraria.Player")) == 989, "Player field count");

    mem = malloc(ARENA_BYTES);
    if (!mem) {
        fprintf(stderr, "FAIL arena malloc\n");
        return 1;
    }
    tr_ck_arena_init(&arena, mem, ARENA_BYTES);
    tr_tick_checkpoint_init(&ck);
    err[0] = 0;
    rc = tr_tick_checkpoint_load(FIXTURE, &arena, &ck, err, sizeof(err));
    if (rc != TR_CK_OK) {
        fprintf(stderr, "FAIL load rc=%d %s\n", rc, err);
        free(mem);
        return 1;
    }
    check(ck.format_version == 3, "format_version");
    check(ck.width == 4200 && ck.height == 1200, "world size");
    check(ck.field_count == 1297 + 141 + 1 + 11 + 19 + 5, "decoded packed fields");
    check(ck.value_count > 0, "value_count");
    check(ck.npcs.count == 201, "npc slots");
    check(ck.players.count == 256, "player slots");
    check(ck.projectiles.count == 1001, "projectile slots");
    check(ck.items.count == 401, "item slots");
    check(ck.has_rng == 1, "rng extracted");
    check(ck.world_owned == 1, "tiles loaded");
    check(ck.npcs.objects != NULL && ck.players.objects != NULL, "entity objects");
    check(ck.npcs.position_x != NULL && ck.players.stat_life != NULL, "slot-major pools");
    check((ck.loaded_mask & TR_TICK_MASK_ALL) == TR_TICK_MASK_ALL, "full loaded_mask");
    memcpy(orig_wg, ck.section_hex[TR_TICK_SEC_WORLD_GLOBALS], 65);
    memcpy(orig_col, ck.section_hex[TR_TICK_SEC_COLLECTIONS], 65);
    memcpy(orig_root, ck.root_hex, 65);
    memcpy(orig_tiles, ck.section_hex[TR_TICK_SEC_TILES], 65);
    memcpy(skip, ck.section_digest, sizeof(skip));

    tr_tick_checkpoint_release(&ck);
    tr_ck_arena_reset(&arena);
    tr_tick_checkpoint_init(&ck);
    rc = tr_tick_checkpoint_load_sections(FIXTURE, &arena, &ck, TR_TICK_MASK_NO_TILES,
                                          NULL, err, sizeof(err));
    if (rc != TR_CK_OK) {
        fprintf(stderr, "FAIL load_sections no-tiles rc=%d %s\n", rc, err);
        free(mem);
        return 1;
    }
    check(ck.world_owned == 0, "no-tiles skips world");
    check((ck.loaded_mask & TR_TICK_MASK_BIT(TR_TICK_SEC_TILES)) == 0, "no-tiles mask");
    check(ck.npcs.count == 201, "no-tiles still has npcs");
    check(ck.has_rng == 1, "no-tiles still has rng");
    check(strcmp(ck.section_hex[TR_TICK_SEC_TILES], orig_tiles) == 0, "no-tiles keeps tile digest");

    tr_tick_checkpoint_release(&ck);
    tr_ck_arena_reset(&arena);
    tr_tick_checkpoint_init(&ck);
    rc = tr_tick_checkpoint_load_sections(FIXTURE, &arena, &ck, TR_TICK_MASK_ALL,
                                          &skip[0][0], err, sizeof(err));
    if (rc != TR_CK_OK) {
        fprintf(stderr, "FAIL load_sections skip-all-match rc=%d %s\n", rc, err);
        free(mem);
        return 1;
    }
    check(ck.world_owned == 0, "matching skip skips tiles");
    check(ck.npcs.objects == NULL && ck.npcs.count == 0, "matching skip skips collections");
    check(ck.has_rng == 0, "matching skip skips random");
    check(ck.bin_section[0].field_count == 0, "matching skip skips world_globals decode");
    check(strcmp(ck.section_hex[TR_TICK_SEC_COLLECTIONS], orig_col) == 0,
          "skip keeps collections digest");

    tr_tick_checkpoint_release(&ck);
    tr_ck_arena_reset(&arena);
    tr_tick_checkpoint_init(&ck);
    memset(skip[TR_TICK_SEC_RANDOM], 0, TR_CK_DIGEST_LEN);
    memset(skip[TR_TICK_SEC_WORLD_GLOBALS], 0, TR_CK_DIGEST_LEN);
    memset(skip[TR_TICK_SEC_IDENTITY], 0, TR_CK_DIGEST_LEN);
    rc = tr_tick_checkpoint_load_sections(FIXTURE, &arena, &ck, TR_TICK_MASK_NO_TILES,
                                          &skip[0][0], err, sizeof(err));
    if (rc != TR_CK_OK) {
        fprintf(stderr, "FAIL load_sections mutate-prep rc=%d %s\n", rc, err);
        free(mem);
        return 1;
    }
    check(ck.world_owned == 0, "mutate-prep no tiles");
    check(ck.npcs.objects == NULL, "mutate-prep skipped collections");
    check(ck.has_rng == 1, "mutate-prep has rng");
    check(ck.bin_section[0].field_count > 0, "mutate-prep decoded world_globals");
    fld = first_i32(&ck);
    if (!fld) {
        fprintf(stderr, "FAIL no i32 field in world_globals\n");
        tr_tick_checkpoint_release(&ck);
        free(mem);
        return 1;
    }
    mut_name = fld->name;
    orig_i32 = fld->value.u.i32;
    fld->value.u.i32 = orig_i32 + 1;
    if (mkdir_p(MUT_DIR) != 0) {
        fprintf(stderr, "FAIL mkdir %s errno=%d\n", MUT_DIR, errno);
        tr_tick_checkpoint_release(&ck);
        free(mem);
        return 1;
    }
    rc = tr_tick_checkpoint_write_mutated(&ck, MUT_DIR, &arena, err, sizeof(err));
    if (rc != TR_CK_OK) {
        fprintf(stderr, "FAIL write_mutated rc=%d %s\n", rc, err);
        tr_tick_checkpoint_release(&ck);
        free(mem);
        return 1;
    }
    check(strcmp(ck.section_hex[TR_TICK_SEC_WORLD_GLOBALS], orig_wg) != 0,
          "mutated world_globals digest changed");
    check(strcmp(ck.section_hex[TR_TICK_SEC_COLLECTIONS], orig_col) == 0,
          "mutated collections digest unchanged");
    check(strcmp(ck.root_hex, orig_root) != 0, "mutated root digest changed");
    check(strcmp(ck.section_hex[TR_TICK_SEC_TILES], orig_tiles) == 0,
          "mutated tiles digest unchanged");

    tr_tick_checkpoint_release(&ck);
    tr_ck_arena_reset(&arena);
    tr_tick_checkpoint_init(&ck);
    rc = tr_tick_checkpoint_load_sections(MUT_DIR, &arena, &ck, TR_TICK_MASK_NO_TILES,
                                          &skip[0][0], err, sizeof(err));
    if (rc != TR_CK_OK) {
        fprintf(stderr, "FAIL reload mutated rc=%d %s\n", rc, err);
        free(mem);
        return 1;
    }
    fld = first_i32(&ck);
    check(fld != NULL && mut_name && fld->name && strcmp(fld->name, mut_name) == 0,
          "reloaded mutated field name");
    check(fld && fld->value.u.i32 == orig_i32 + 1, "reloaded mutated i32");
    check(strcmp(ck.section_hex[TR_TICK_SEC_WORLD_GLOBALS], orig_wg) != 0,
          "reload mutated world_globals digest");
    check(strcmp(ck.section_hex[TR_TICK_SEC_COLLECTIONS], orig_col) == 0,
          "reload collections digest consistent");
    check(ck.world_owned == 0, "reload mutated skipped tiles");
    check(ck.has_rng == 1, "reload mutated has rng");

    if (g_fails) {
        fprintf(stderr, "FAIL tick_checkpoint_test %d\n", g_fails);
        tr_tick_checkpoint_release(&ck);
        free(mem);
        return 1;
    }
    printf("PASS tick_checkpoint_test fields=%d values=%zu npcs=%d mutated=%s\n",
           ck.field_count, ck.value_count, ck.npcs.count, mut_name ? mut_name : "?");
    tr_tick_checkpoint_release(&ck);
    free(mem);
    return 0;
}
