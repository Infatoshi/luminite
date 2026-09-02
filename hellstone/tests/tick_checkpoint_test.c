#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "terraria/tick_checkpoint.h"

#define FIXTURE "/home/infatoshi/dev/luminite/out/cs/tick/selftest-tick_codec/a"
#define ARENA_BYTES ((size_t)3 * 1024 * 1024 * 1024)

static int g_fails;

static void check(int ok, const char *name)
{
    if (!ok) {
        fprintf(stderr, "FAIL %s\n", name);
        g_fails++;
    }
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
    if (g_fails) {
        fprintf(stderr, "FAIL tick_checkpoint_test %d\n", g_fails);
        tr_tick_checkpoint_release(&ck);
        free(mem);
        return 1;
    }
    printf("PASS tick_checkpoint_test fields=%d values=%zu npcs=%d players=%d\n",
           ck.field_count, ck.value_count, ck.npcs.count, ck.players.count);
    tr_tick_checkpoint_release(&ck);
    free(mem);
    return 0;
}
