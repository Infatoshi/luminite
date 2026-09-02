#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "terraria/tick_driver.h"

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
    const tr_tick_phase_info_t *info = NULL;
    int32_t slot = TR_TICK_SLOT_NONE;
    int rc;
    size_t n = 0;
    const tr_tick_phase_info_t *table;
    void *mem;
    tr_ck_arena_t arena;
    tr_tick_checkpoint_t ck;
    tr_tick_sim_t *sim;
    char err[512];
    int32_t inext_before;

    table = tr_tick_phase_table(&n);
    check(table != NULL && n >= 11, "phase table");
    rc = tr_tick_phase_resolve("not_a_real_phase", TR_TICK_SLOT_NONE, &info, &slot);
    check(rc == TR_TICK_ERR_UNKNOWN_PHASE, "unknown phase fails closed");
    rc = tr_tick_phase_resolve("npc[0]", TR_TICK_SLOT_NONE, &info, &slot);
    check(rc == TR_TICK_OK && slot == 0 && info && strcmp(info->key, "npc") == 0,
          "parse npc[0]");
    rc = tr_tick_phase_run(NULL, "npc[0]", TR_TICK_SLOT_NONE);
    check(rc == TR_TICK_ERR_ARG, "npc requires sim");
    rc = tr_tick_phase_run(NULL, "player", TR_TICK_SLOT_NONE);
    check(rc == TR_TICK_ERR_UNIMPLEMENTED, "unimplemented player");
    rc = tr_tick_phase_run(NULL, "projectile[0]", TR_TICK_SLOT_NONE);
    check(rc == TR_TICK_ERR_UNIMPLEMENTED, "unimplemented projectile");
    rc = tr_tick_phase_resolve("world", TR_TICK_SLOT_NONE, &info, &slot);
    check(rc == TR_TICK_OK && info && info->impl == TR_TICK_PHASE_BODY, "world implemented");
    rc = tr_tick_phase_resolve("time", 0, &info, &slot);
    check(rc == TR_TICK_ERR_SLOT, "time rejects slot");
    rc = tr_tick_phase_resolve("item[0]", TR_TICK_SLOT_NONE, &info, &slot);
    check(rc == TR_TICK_OK && info && info->impl == TR_TICK_PHASE_BODY, "item registered body");
    rc = tr_tick_phase_resolve("invasion", TR_TICK_SLOT_NONE, &info, &slot);
    check(rc == TR_TICK_OK && info && info->impl == TR_TICK_PHASE_NOOP, "invasion registered noop");
    rc = tr_tick_phase_resolve("time", TR_TICK_SLOT_NONE, &info, &slot);
    check(rc == TR_TICK_OK && info && info->impl == TR_TICK_PHASE_BODY, "time implemented");

    mem = malloc(ARENA_BYTES);
    sim = (tr_tick_sim_t *)calloc(1, sizeof(*sim));
    if (!mem || !sim) {
        fprintf(stderr, "FAIL arena malloc\n");
        free(mem);
        free(sim);
        return 1;
    }
    tr_ck_arena_init(&arena, mem, ARENA_BYTES);
    tr_tick_checkpoint_init(&ck);
    tr_tick_sim_init(sim);
    err[0] = 0;
    rc = tr_tick_checkpoint_load(FIXTURE, &arena, &ck, err, sizeof(err));
    if (rc != TR_CK_OK) {
        fprintf(stderr, "FAIL load rc=%d %s\n", rc, err);
        free(mem);
        free(sim);
        return 1;
    }
    inext_before = ck.main_rand.r.inext;
    rc = tr_tick_sim_load(sim, &ck);
    check(rc == TR_TICK_OK, "sim load");
    rc = tr_tick_sim_store(sim, &ck);
    check(rc == TR_TICK_OK, "sim store");
    check(ck.main_rand.r.inext == inext_before, "store preserves rng");
    rc = tr_tick_phase_run(sim, "nope", TR_TICK_SLOT_NONE);
    check(rc == TR_TICK_ERR_UNKNOWN_PHASE, "run unknown");
    rc = tr_tick_phase_run(sim, "npc[0]", TR_TICK_SLOT_NONE);
    check(rc == TR_TICK_OK || rc == TR_TICK_ERR_UNIMPLEMENTED, "run npc phase");

    if (g_fails) {
        fprintf(stderr, "FAIL tick_driver_test %d\n", g_fails);
        tr_tick_checkpoint_release(&ck);
        free(mem);
        free(sim);
        return 1;
    }
    printf("PASS tick_driver_test phases=%zu\n", n);
    tr_tick_checkpoint_release(&ck);
    free(mem);
    free(sim);
    return 0;
}
