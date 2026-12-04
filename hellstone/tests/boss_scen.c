/*
 * boss_scen: build one boss scenario from a generated worldgen_scen world.
 *
 *   boss_scen --in SCENARIO_DIR --out OUT_DIR --boss king_slime|eoc|queen_bee|eow|wof
 *             [--bridge-width N]
 *
 * Loads the world (out/worldbank/{train,holdout}/sN/scenario), builds the
 * arena and the era loadout with tr_boss_prepare_scenario (boss_env.c: a
 * cleared 71-tile platform arena above the surface at spawn, or the
 * Underworld ash bridge for wof), and writes OUT_DIR/scenario plus
 * OUT_DIR/store. Store chunks whose content is unchanged are hard links
 * into the source world's store (content-addressed, same bytes), so a boss
 * bank costs only the edited chunks and the sections.
 */

#define _POSIX_C_SOURCE 200809L

#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "terraria/boss_env.h"
#include "terraria/checkpoint.h"
#include "terraria/tick_checkpoint.h"
#include "terraria/tick_sim.h"

#define BS_ARENA ((size_t)3 * 1024 * 1024 * 1024)
#define BS_PATH 4096

static double now_s(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}

/* worldgen_scen write_chunks plus hard links to the source store. */
static int write_chunks(tr_tick_checkpoint_t *ck, const char *store, const char *src_store,
                        int32_t *linked, int32_t *written)
{
    static uint8_t buf[(size_t)TR_CK_CHUNK_SIZE * (size_t)TR_CK_CHUNK_SIZE
                       * (size_t)TR_CK_TILE_BYTES];
    int32_t i;
    if (mkdir(store, 0755) != 0 && errno != EEXIST)
        return -1;
    for (i = 0; i < ck->chunk_count; i++) {
        tr_ck_chunk_t *ch = &ck->chunks[i];
        char path[BS_PATH + 80], src[BS_PATH + 80];
        struct stat st;
        FILE *fp;
        int32_t x, y;
        size_t o = 0;
        size_t want = (size_t)ch->width * (size_t)ch->height * (size_t)TR_CK_TILE_BYTES;
        if (want > sizeof(buf) || ch->digest_hex[0] == 0)
            return -1;
        snprintf(path, sizeof(path), "%s/%s", store, ch->digest_hex);
        if (stat(path, &st) == 0 && (size_t)st.st_size == want)
            continue;
        snprintf(src, sizeof(src), "%s/%s", src_store, ch->digest_hex);
        if (stat(src, &st) == 0 && (size_t)st.st_size == want && link(src, path) == 0) {
            (*linked)++;
            continue;
        }
        for (x = 0; x < ch->width; x++)
            for (y = 0; y < ch->height; y++) {
                tr_tile_encode(&ck->world, tr_tile_id(&ck->world, ch->x + x, ch->y + y),
                               buf + o);
                o += (size_t)TR_TILE_RECORD_BYTES;
            }
        fp = fopen(path, "wb");
        if (!fp)
            return -1;
        if (fwrite(buf, 1, o, fp) != o) {
            fclose(fp);
            return -1;
        }
        fclose(fp);
        (*written)++;
    }
    return 0;
}

static void usage(void)
{
    fprintf(stderr, "usage: boss_scen --in SCENARIO_DIR --out OUT_DIR "
                    "--boss king_slime|eoc|queen_bee|eow|wof [--bridge-width N]\n");
}

int main(int argc, char **argv)
{
    const char *in = NULL, *out = NULL, *boss = NULL;
    int32_t bridge = 0, boss_type, pi;
    tr_tick_checkpoint_t ck;
    tr_tick_sim_t *sim;
    tr_ck_arena_t arena;
    tr_boss_arena_t info;
    char err[512], src_store[BS_PATH], store[BS_PATH + 16], scen[BS_PATH + 16];
    int32_t linked = 0, written = 0;
    double t0 = now_s();
    void *mem;
    int i, rc;

    for (i = 1; i < argc; i++) {
        if (i + 1 < argc && strcmp(argv[i], "--in") == 0)
            in = argv[++i];
        else if (i + 1 < argc && strcmp(argv[i], "--out") == 0)
            out = argv[++i];
        else if (i + 1 < argc && strcmp(argv[i], "--boss") == 0)
            boss = argv[++i];
        else if (i + 1 < argc && strcmp(argv[i], "--bridge-width") == 0)
            bridge = (int32_t)atoi(argv[++i]);
        else {
            usage();
            return 2;
        }
    }
    boss_type = tr_boss_type_from_name(boss);
    if (!in || !out || boss_type < 0 || strlen(out) >= BS_PATH - 16) {
        usage();
        return 2;
    }

    mem = malloc(BS_ARENA);
    sim = (tr_tick_sim_t *)calloc(1, sizeof(*sim));
    if (!mem || !sim)
        return 1;
    tr_ck_arena_init(&arena, mem, BS_ARENA);
    tr_tick_checkpoint_init(&ck);
    tr_tick_sim_init(sim);
    err[0] = 0;
    rc = tr_tick_checkpoint_load(in, &arena, &ck, err, sizeof(err));
    if (rc != TR_CK_OK) {
        fprintf(stderr, "load %s rc=%d %s\n", in, rc, err);
        return 1;
    }
    snprintf(src_store, sizeof(src_store), "%s", ck.chunk_store);
    rc = tr_tick_sim_load(sim, &ck);
    if (rc != TR_TICK_OK) {
        fprintf(stderr, "sim load failed %s\n", sim->err);
        return 1;
    }
    /* write_mutated repacks every Main.player slot (worldgen_scen). */
    for (pi = 0; pi < ck.players.count; pi++) {
        if (tr_tick_player_pool_decode(&ck, pi) != TR_CK_OK
            || tr_tick_player_pool_materialize(&ck, pi) != TR_CK_OK) {
            fprintf(stderr, "player slot %d decode failed\n", (int)pi);
            return 1;
        }
    }
    rc = tr_boss_prepare_scenario(sim, &ck, boss_type, bridge, &info);
    if (rc != TR_TICK_OK) {
        fprintf(stderr, "prepare rc=%d %s\n", rc, sim->err);
        return 1;
    }
    /* At least one full tier of platforms (wof: over the first 70 bridge
     * tiles), torches lighting it. */
    if (info.platforms < (boss_type == TR_BOSS_WOF ? 70 : info.x1 - info.x0 + 1)
        || info.torches < 3) {
        fprintf(stderr, "arena incomplete: platforms=%d torches=%d\n", (int)info.platforms,
                (int)info.torches);
        return 1;
    }
    rc = tr_tick_sim_store(sim, &ck);
    if (rc != TR_TICK_OK) {
        fprintf(stderr, "sim store failed %s\n", sim->err);
        return 1;
    }
    err[0] = 0;
    rc = tr_tick_checkpoint_recompute_root(&ck, &arena, err, sizeof(err));
    if (rc != TR_CK_OK) {
        fprintf(stderr, "recompute root rc=%d %s\n", rc, err);
        return 1;
    }
    if (mkdir(out, 0755) != 0 && errno != EEXIST) {
        fprintf(stderr, "mkdir %s: %s\n", out, strerror(errno));
        return 1;
    }
    snprintf(store, sizeof(store), "%s/store", out);
    if (write_chunks(&ck, store, src_store, &linked, &written) != 0) {
        fprintf(stderr, "write chunks failed\n");
        return 1;
    }
    memcpy(ck.chunk_store, store, strlen(store) + 1);
    snprintf(scen, sizeof(scen), "%s/scenario", out);
    err[0] = 0;
    rc = tr_tick_checkpoint_write_mutated(&ck, scen, &arena, err, sizeof(err));
    if (rc != TR_CK_OK) {
        fprintf(stderr, "write scenario rc=%d %s\n", rc, err);
        return 1;
    }
    printf("boss_scen boss=%s in=%s center_x=%d ground_y=%d tiers=(%d,%d) x=[%d,%d] "
           "cleared=%d platforms=%d torches=%d campfires=%d blocks=%d guide=%d "
           "npcs_removed=%d chunks_written=%d chunks_linked=%d root=%s wall_s=%.2f\n",
           tr_boss_name(boss_type), in, (int)info.center_x, (int)info.ground_y,
           (int)info.tier1_y, (int)info.tier2_y, (int)info.x0, (int)info.x1,
           (int)info.cleared, (int)info.platforms, (int)info.torches, (int)info.campfires,
           (int)info.blocks, (int)info.guide_slot, (int)info.npcs_removed, (int)written,
           (int)linked, ck.root_hex, now_s() - t0);
    return 0;
}
