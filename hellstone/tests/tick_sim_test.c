#define _POSIX_C_SOURCE 200809L

#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "terraria/tick_sim.h"
#include "tick_sim_bind.inc"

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

static const tr_tick_sim_bind_row_t *find_world(const char *name, const char *sub)
{
    int i;
    for (i = 0; i < k_tick_sim_world_bind_count; i++) {
        const tr_tick_sim_bind_row_t *r = &k_tick_sim_world_bind[i];
        if (strcmp(r->name, name) != 0) continue;
        if (!sub && !r->sub) return r;
        if (sub && r->sub && strcmp(r->sub, sub) == 0) return r;
    }
    return NULL;
}

static const tr_tick_sim_bind_row_t *find_player(const char *name)
{
    int i;
    for (i = 0; i < k_tick_sim_player_bind_count; i++) {
        if (strcmp(k_tick_sim_player_bind[i].name, name) == 0 && !k_tick_sim_player_bind[i].sub)
            return &k_tick_sim_player_bind[i];
    }
    return NULL;
}

static const tr_tick_sim_bind_row_t *find_npc(const char *name)
{
    int i;
    for (i = 0; i < k_tick_sim_npc_bind_count; i++) {
        if (strcmp(k_tick_sim_npc_bind[i].name, name) == 0 && !k_tick_sim_npc_bind[i].sub)
            return &k_tick_sim_npc_bind[i];
    }
    return NULL;
}

static int read_all(const char *path, uint8_t **out, size_t *n)
{
    FILE *f = fopen(path, "rb");
    long sz;
    uint8_t *buf;
    if (!f) return -1;
    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        return -1;
    }
    sz = ftell(f);
    if (sz < 0 || fseek(f, 0, SEEK_SET) != 0) {
        fclose(f);
        return -1;
    }
    buf = (uint8_t *)malloc((size_t)sz + 1u);
    if (!buf) {
        fclose(f);
        return -1;
    }
    if ((size_t)sz > 0 && fread(buf, 1, (size_t)sz, f) != (size_t)sz) {
        free(buf);
        fclose(f);
        return -1;
    }
    fclose(f);
    *out = buf;
    *n = (size_t)sz;
    return 0;
}

static int cmp_file(const char *want, const char *got, const char *label)
{
    uint8_t *a = NULL, *b = NULL;
    size_t na = 0, nb = 0;
    int rc;
    if (read_all(want, &a, &na) != 0 || read_all(got, &b, &nb) != 0) {
        fprintf(stderr, "FAIL cannot read %s\n", label);
        free(a);
        free(b);
        return -1;
    }
    rc = (na == nb && memcmp(a, b, na) == 0) ? 0 : -1;
    if (rc != 0)
        fprintf(stderr, "FAIL byte mismatch %s want=%zu got=%zu\n", label, na, nb);
    free(a);
    free(b);
    return rc;
}

int main(void)
{
    void *mem;
    tr_ck_arena_t arena;
    tr_tick_checkpoint_t ck;
    tr_tick_sim_t *sim;
    char err[512];
    int rc;
    const tr_tick_sim_bind_row_t *row;
    struct timespec t0, t1, t2;
    double load_ms = 0, store_ms = 0;
    int i;
    char dest[256];
    char orig[512];
    char got[512];

    check(TR_TICK_SIM_PLAYER_CAP == 256, "player cap");
    check(TR_TICK_SIM_NPC_CAP == 201, "npc cap");
    check(TR_TICK_SIM_PROJECTILE_CAP == 1001, "projectile cap");
    check(TR_TICK_SIM_ITEM_CAP == 401, "item cap");
    check(tr_tick_sim_world_bound() == TR_TICK_SIM_WORLD_BOUND, "world bound");
    check(tr_tick_sim_unbound_count() > 0, "unbound reported");

    row = find_world("Main.bloodMoon", NULL);
    check(row != NULL && row->offset == offsetof(tr_tick_world_t, blood_moon), "off blood_moon");
    row = find_world("Main.time", NULL);
    check(row != NULL && row->offset == offsetof(tr_tick_world_t, time), "off time");
    row = find_world("Main.dayRate", NULL);
    check(row != NULL && row->offset == offsetof(tr_tick_world_t, day_rate), "off day_rate");
    row = find_world("NPC.MoonLordCountdown", NULL);
    check(row != NULL && row->offset == offsetof(tr_tick_world_t, npc_moon_lord_countdown),
          "off moon_lord");
    row = find_world("Main.PylonSystem", "_cooldownForUpdatingPylonsList");
    check(row != NULL
              && row->offset == offsetof(tr_tick_world_t, pylon_system.cooldown_for_updating_pylons_list),
          "off pylon cooldown");
    row = find_world("WorldGen.mysticLogsEvent", "_canSpawnFairies");
    check(row != NULL
              && row->offset == offsetof(tr_tick_world_t, world_gen_mystic_logs_event.can_spawn_fairies),
          "off mystic fairies");
    row = find_player("consumedLifeCrystals");
    check(row != NULL && row->offset == offsetof(tr_tick_player_t, consumed_life_crystals),
          "off consumed_life_crystals");
    row = find_player("active");
    check(row != NULL && row->offset == offsetof(tr_tick_player_t, active), "off player.active");
    row = find_npc("townNPC");
    check(row != NULL && row->offset == offsetof(tr_tick_npc_t, town_npc), "off town_npc");
    row = find_npc("boss");
    check(row != NULL && row->offset == offsetof(tr_tick_npc_t, boss), "off boss");
    row = find_npc("type");
    check(row != NULL && row->offset == offsetof(tr_tick_npc_t, type), "off npc.type");
    row = find_player("position");
    check(row != NULL && row->offset == offsetof(tr_tick_player_t, position), "off player.position");

    mem = malloc(ARENA_BYTES);
    sim = (tr_tick_sim_t *)calloc(1, sizeof(*sim));
    if (!mem || !sim) {
        fprintf(stderr, "FAIL arena malloc sizeof_sim=%zu\n", sim ? (size_t)0 : sizeof(tr_tick_sim_t));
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
    for (i = 0; i < 3; i++) {
        clock_gettime(CLOCK_MONOTONIC, &t0);
        rc = tr_tick_sim_load(sim, &ck);
        clock_gettime(CLOCK_MONOTONIC, &t1);
        if (rc != TR_TICK_OK) {
            fprintf(stderr, "FAIL sim load rc=%d %s\n", rc, sim->err);
            tr_tick_checkpoint_release(&ck);
            free(mem);
            free(sim);
            return 1;
        }
        rc = tr_tick_sim_store(sim, &ck);
        clock_gettime(CLOCK_MONOTONIC, &t2);
        if (rc != TR_TICK_OK) {
            fprintf(stderr, "FAIL sim store rc=%d %s\n", rc, sim->err);
            tr_tick_checkpoint_release(&ck);
            free(mem);
            free(sim);
            return 1;
        }
        load_ms += (double)(t1.tv_sec - t0.tv_sec) * 1e3
            + (double)(t1.tv_nsec - t0.tv_nsec) / 1e6;
        store_ms += (double)(t2.tv_sec - t1.tv_sec) * 1e3
            + (double)(t2.tv_nsec - t1.tv_nsec) / 1e6;
    }
    load_ms /= 3.0;
    store_ms /= 3.0;
    check(sim->player_count == 256, "player_count");
    check(sim->npc_count == 201, "npc_count");
    check(sim->world.net_mode == 0 || sim->world.net_mode == 1 || sim->world.net_mode == 2,
          "net_mode range");

    {
        /* TMPDIR override: /tmp runs under a user quota that a 264 MB
         * collections.bin can exceed (EDQUOT); honor TMPDIR like the
         * checkpoint rewrite's own temp output. */
        const char *tmpdir = getenv("TMPDIR");
        snprintf(dest, sizeof(dest), "%s/tick-sim-typed-rewrite-%d",
                 tmpdir && tmpdir[0] ? tmpdir : "/tmp", (int)getpid());
    }
    {
        char cmd[640];
        snprintf(cmd, sizeof(cmd), "rm -rf %s && mkdir -p %s", dest, dest);
        if (system(cmd) != 0) {
            fprintf(stderr, "FAIL mkdir rewrite dest\n");
            g_fails++;
        }
    }
    err[0] = 0;
    rc = tr_tick_checkpoint_rewrite(&ck, dest, &arena, err, sizeof(err));
    if (rc != TR_CK_OK) {
        fprintf(stderr, "FAIL rewrite rc=%d %s\n", rc, err);
        g_fails++;
    } else {
        const char *secs[] = {
            "world_globals.bin", "generation_globals.bin", "structures.bin",
            "collections.bin", "work.bin", "random.bin"
        };
        int s;
        for (s = 0; s < 6; s++) {
            snprintf(orig, sizeof(orig), "%s/sections/%s", FIXTURE, secs[s]);
            snprintf(got, sizeof(got), "%s/sections/%s", dest, secs[s]);
            if (cmp_file(orig, got, secs[s]) != 0)
                g_fails++;
        }
    }
    {
        char cmd[640];

        snprintf(cmd, sizeof(cmd), "rm -rf %s", dest);
        if (system(cmd) != 0)
            fprintf(stderr, "WARN cleanup rewrite dest\n");
    }

    if (g_fails) {
        fprintf(stderr, "FAIL tick_sim_test %d sizeof_sim=%zu load_ms=%.3f store_ms=%.3f\n",
                g_fails, sizeof(*sim), load_ms, store_ms);
        tr_tick_checkpoint_release(&ck);
        free(mem);
        free(sim);
        return 1;
    }
    printf("PASS tick_sim_test sizeof_sim=%zu world_bound=%d world_unbound=%d "
           "player_bound=%d player_unbound=%d npc_bound=%d npc_unbound=%d "
           "proj_bound=%d proj_unbound=%d item_bound=%d item_unbound=%d "
           "unbound_total=%d load_ms=%.3f store_ms=%.3f\n",
           sizeof(*sim),
           tr_tick_sim_world_bound(), tr_tick_sim_world_unbound(),
           tr_tick_sim_player_bound(), tr_tick_sim_player_unbound(),
           tr_tick_sim_npc_bound(), tr_tick_sim_npc_unbound(),
           tr_tick_sim_projectile_bound(), tr_tick_sim_projectile_unbound(),
           tr_tick_sim_item_bound(), tr_tick_sim_item_unbound(),
           tr_tick_sim_unbound_count(), load_ms, store_ms);
    tr_tick_checkpoint_release(&ck);
    free(mem);
    free(sim);
    return 0;
}
