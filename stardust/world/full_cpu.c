/* full_cpu: the CPU side of full_parity (the hellstone C build).
 *
 *   full_cpu export SCENARIO BLOB
 *       load SCENARIO the way the RL env does (tick_env.c's load and
 *       te_setup, the arena options parity uses) and write the sim and the
 *       world tiles for full_gpu
 *   full_cpu cmp SCENARIO RESULTS [jobs]
 *       for every env in full_gpu's RESULTS: from the same state, seed and
 *       scripted actions, run the ticks the GPU completed and compare the
 *       sim byte for byte (pointers masked) and the world tiles by hash
 */
#define main te_main
#include "../../hellstone/tests/tick_env.c"
#undef main
#include <stddef.h>
#include "fp_action.h"

static tr_ck_arena_t g_fc_arena;
static tr_tick_checkpoint_t g_fc_ck;
static tr_tick_sim_t *g_fc_sim;

static int fc_load(const char *input)
{
    void *mem = malloc(TE_ARENA);
    char err[256];

    g_fc_sim = calloc(1, sizeof(*g_fc_sim));
    if (!mem || !g_fc_sim)
        return 1;
    tr_ck_arena_init(&g_fc_arena, mem, TE_ARENA);
    tr_tick_checkpoint_init(&g_fc_ck);
    tr_tick_sim_init(g_fc_sim);
    if (tr_tick_checkpoint_load(input, &g_fc_arena, &g_fc_ck, err, sizeof(err)) != TR_CK_OK) {
        fprintf(stderr, "load failed %s\n", err);
        return 1;
    }
    if (tr_tick_sim_load(g_fc_sim, &g_fc_ck) != TR_TICK_OK)
        return 1;
    g_tile_updates = 0;
    g_arena = 1;
    g_player_full = 1;
    if (te_setup(g_fc_sim, &g_fc_ck) < 0) {
        fprintf(stderr, "setup failed %s\n", g_fc_sim->err);
        return 1;
    }
    g_fc_sim->main_rand.verify = 0;
    g_fc_sim->main_rand.calls = NULL;
    return 0;
}

/* The tick of tick_env's te_tick without its RL extras (locomotion, fence,
 * god mode): client frame, the action, Main.DoUpdateInWorld. full_gpu's
 * kernel runs the same calls. */
static int fc_tick(tr_tick_sim_t *sim, int32_t env, int32_t tick)
{
    tr_tick_action_t act;
    int rc;

    tr_tick_action_idle(&act);
    FP_SET_ACTION(&act, env, tick);
    rc = tr_client_frame_before_tick(sim, 0);
    if (rc == TR_TICK_OK)
        rc = tr_tick_apply_action(sim, &act);
    if (rc == TR_TICK_OK) {
        tr_client_frame_after_action(sim, act.mouse_left || act.use,
                                     act.mouse_right || act.interact);
        rc = tr_tick_run_in_world(sim);
    }
    return rc;
}

/* Host pointers and host-only scratch: not part of the compared state. */
static void fc_mask(tr_tick_sim_t *s)
{
    s->ck = NULL;
    memset(s->world_bind_fp, 0, sizeof(s->world_bind_fp));
    s->par_for = NULL;
    s->par_ud = NULL;
    memset(s->pool_ptr, 0, sizeof(s->pool_ptr));
    s->main_rand.calls = NULL;
    s->main_rand.blocks = NULL;
    s->gen_rand.calls = NULL;
    s->gen_rand.blocks = NULL;
    memset(s->err, 0, sizeof(s->err));
    /* The scene scan cache: a CPU speed cache the GPU leaves off. */
    s->scene_scan_cache = 0;
    memset(&s->scene_cache, 0, sizeof(s->scene_cache));
}

static const char *fc_region(size_t off, size_t *rel_off, long *index)
{
#define FC_ARR(member) \
    if (off >= offsetof(tr_tick_sim_t, member) \
        && off < offsetof(tr_tick_sim_t, member) + sizeof(((tr_tick_sim_t *)0)->member)) { \
        size_t el = sizeof(((tr_tick_sim_t *)0)->member[0]); \
        *index = (long)((off - offsetof(tr_tick_sim_t, member)) / el); \
        *rel_off = (off - offsetof(tr_tick_sim_t, member)) % el; \
        return #member; \
    }
#define FC_ONE(member) \
    if (off >= offsetof(tr_tick_sim_t, member) \
        && off < offsetof(tr_tick_sim_t, member) + sizeof(((tr_tick_sim_t *)0)->member)) { \
        *index = -1; \
        *rel_off = off - offsetof(tr_tick_sim_t, member); \
        return #member; \
    }
    FC_ONE(world)
    FC_ARR(players)
    FC_ARR(npcs)
    FC_ARR(projectiles)
    FC_ARR(items)
    FC_ONE(main_rand)
    FC_ONE(gen_rand)
    FC_ONE(bestiary)
    *index = -1;
    *rel_off = off;
    return "sim";
#undef FC_ARR
#undef FC_ONE
}

static uint64_t fc_world_hash(const tr_world_t *w)
{
    size_t n = (size_t)w->width * (size_t)w->height;
    uint64_t h = 1469598103934665603ull;
    h = fp_fnv(h, w->tile_type, n * sizeof(*w->tile_type));
    h = fp_fnv(h, w->wall_type, n * sizeof(*w->wall_type));
    h = fp_fnv(h, w->liquid, n * sizeof(*w->liquid));
    h = fp_fnv(h, w->visibility, n * sizeof(*w->visibility));
    h = fp_fnv(h, w->state, n * sizeof(*w->state));
    return h;
}

static int fc_export(const char *out)
{
    tr_tick_sim_t *s = calloc(1, sizeof(*s));
    const tr_world_t *w = &g_fc_ck.world;
    size_t n = (size_t)w->width * (size_t)w->height;
    fp_blob_t b;
    FILE *f;

    memcpy(s, g_fc_sim, sizeof(*s));
    fc_mask(s);
    memset(&b, 0, sizeof(b));
    b.magic = FP_MAGIC;
    b.sim_bytes = (uint32_t)sizeof(*s);
    b.width = w->width;
    b.height = w->height;
    b.tile_bytes[0] = sizeof(*w->tile_type);
    b.tile_bytes[1] = sizeof(*w->wall_type);
    b.tile_bytes[2] = sizeof(*w->liquid);
    b.tile_bytes[3] = sizeof(*w->visibility);
    b.tile_bytes[4] = sizeof(*w->state);
    f = fopen(out, "wb");
    if (!f)
        return 1;
    fwrite(&b, sizeof(b), 1, f);
    fwrite(s, sizeof(*s), 1, f);
    fwrite(w->tile_type, b.tile_bytes[0], n, f);
    fwrite(w->wall_type, b.tile_bytes[1], n, f);
    fwrite(w->liquid, b.tile_bytes[2], n, f);
    fwrite(w->visibility, b.tile_bytes[3], n, f);
    fwrite(w->state, b.tile_bytes[4], n, f);
    {
        /* The side pools (tr_tick_sim_pool) that exist after setup. */
        int32_t id, np = 0;
        for (id = 0; id < TR_TICK_SIM_POOL_IDS; id++)
            np += g_fc_sim->pool_ptr[id] != NULL;
        fwrite(&np, sizeof(np), 1, f);
        for (id = 0; id < TR_TICK_SIM_POOL_IDS; id++)
            if (g_fc_sim->pool_ptr[id]) {
                uint64_t sz = g_fc_sim->pool_size[id];
                fwrite(&id, sizeof(id), 1, f);
                fwrite(&sz, sizeof(sz), 1, f);
                fwrite(g_fc_sim->pool_ptr[id], 1, sz, f);
            }
        printf("export: %d side pools\n", np);
    }
    fclose(f);
    if (getenv("FP_DEBUG"))
        printf("cpu: player_count %d my_player %d npc_count %d off(player_count) %zu\n",
               s->player_count, s->world.my_player, s->npc_count, offsetof(tr_tick_sim_t, player_count));
    printf("export %s: sim %zu bytes, world %dx%d, world hash %016llx\n", out, sizeof(*s),
           w->width, w->height, (unsigned long long)fc_world_hash(w));
    return 0;
}

/* RESULTS: int32 n, ticks, seed0, sim_bytes, then per env fp_result_t and
 * the sim bytes. */
static int fc_cmp(const char *path, int jobs)
{
    FILE *f = fopen(path, "rb");
    int32_t hdr[4];
    int32_t n, i;
    int running = 0;
    size_t rec;
    uint8_t *all;
    int *status;
    char (*lines)[400];
    struct {
        uint64_t size[TR_TICK_SIM_POOL_IDS];
        uint8_t *data[TR_TICK_SIM_POOL_IDS];
    } *pools;

    if (!f || fread(hdr, sizeof(hdr), 1, f) != 1)
        return 1;
    n = hdr[0];
    if ((size_t)hdr[3] != sizeof(tr_tick_sim_t)) {
        fprintf(stderr, "sim size: gpu %d cpu %zu\n", hdr[3], sizeof(tr_tick_sim_t));
        return 1;
    }
    rec = sizeof(fp_result_t) + sizeof(tr_tick_sim_t);
    all = malloc(rec * (size_t)n);
    pools = calloc((size_t)n, sizeof(*pools));
    if (!all || !pools)
        return 1;
    for (i = 0; i < n; i++) {
        int32_t np, q;
        if (fread(all + rec * (size_t)i, rec, 1, f) != 1 || fread(&np, sizeof(np), 1, f) != 1)
            return 1;
        for (q = 0; q < np; q++) {
            int32_t id;
            uint64_t sz;
            if (fread(&id, sizeof(id), 1, f) != 1 || fread(&sz, sizeof(sz), 1, f) != 1
                || id < 0 || id >= TR_TICK_SIM_POOL_IDS)
                return 1;
            pools[i].size[id] = sz;
            pools[i].data[id] = malloc(sz);
            if (fread(pools[i].data[id], 1, sz, f) != sz)
                return 1;
        }
    }
    fclose(f);
    lines = mmap(NULL, sizeof(*lines) * (size_t)n, PROT_READ | PROT_WRITE,
                 MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    status = mmap(NULL, sizeof(int) * (size_t)n, PROT_READ | PROT_WRITE,
                  MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    for (i = 0; i < n; i++) {
        pid_t c;
        if (running >= jobs && waitpid(-1, NULL, 0) > 0)
            running--;
        c = fork();
        if (c == 0) {
            const fp_result_t *r = (const fp_result_t *)(all + rec * (size_t)i);
            tr_tick_sim_t *g = (tr_tick_sim_t *)(all + rec * (size_t)i + sizeof(fp_result_t));
            tr_tick_sim_t *s = g_fc_sim;
            int32_t t;
            int rc = 0;
            size_t k;
            uint64_t wh;

            tr_rng_stream_seed(&s->main_rand, hdr[2] + i);
            s->main_rand.verify = 0;
            s->main_rand.calls = NULL;
            for (t = 0; t < r->ticks && rc == 0; t++)
                rc = fc_tick(s, i, t);
            if (rc != 0) {
                snprintf(lines[i], sizeof(lines[i]), "env %d CPU stopped rc %d at tick %d before the GPU's %d (%s)",
                         i, rc, t - 1, r->ticks, s->err);
                status[i] = 2;
                _exit(0);
            }
            {
                tr_tick_sim_t *m = malloc(sizeof(*m));
                memcpy(m, s, sizeof(*m));
                fc_mask(m);
                fc_mask(g);
                for (k = 0; k < sizeof(*m); k++)
                    if (((uint8_t *)m)[k] != ((uint8_t *)g)[k])
                        break;
                if (k < sizeof(*m)) {
                    size_t ro;
                    long idx;
                    const char *reg = fc_region(k, &ro, &idx);
                    snprintf(lines[i], sizeof(lines[i]),
                             "env %d DIFF after %d ticks at sim+%zu (%s[%ld]+%zu) cpu %02x gpu %02x",
                             i, r->ticks, k, reg, idx, ro, ((uint8_t *)m)[k], ((uint8_t *)g)[k]);
                    status[i] = 3;
                    _exit(0);
                }
            }
            {
                int32_t id;
                for (id = 0; id < TR_TICK_SIM_POOL_IDS; id++) {
                    uint64_t cs = s->pool_ptr[id] ? s->pool_size[id] : 0;
                    if (cs != pools[i].size[id]
                        || (cs && memcmp(s->pool_ptr[id], pools[i].data[id], cs))) {
                        snprintf(lines[i], sizeof(lines[i]),
                                 "env %d POOL %d differs after %d ticks (cpu %llu bytes, gpu %llu)", i, id,
                                 r->ticks, (unsigned long long)cs, (unsigned long long)pools[i].size[id]);
                        status[i] = 6;
                        _exit(0);
                    }
                }
            }
            wh = fc_world_hash(&g_fc_ck.world);
            if (wh != r->world_hash) {
                snprintf(lines[i], sizeof(lines[i]), "env %d WORLD differs after %d ticks", i, r->ticks);
                status[i] = 4;
                _exit(0);
            }
            if (r->stop_rc != 0 && r->cold_site == 0) {
                /* A GPU fail-closed stop: the CPU fails at the same tick. */
                rc = fc_tick(s, i, r->ticks);
                if (rc != r->stop_rc) {
                    snprintf(lines[i], sizeof(lines[i]), "env %d GPU failed rc %d site %d at tick %d, CPU rc %d",
                             i, r->stop_rc, r->fail_site, r->ticks, rc);
                    status[i] = 5;
                    _exit(0);
                }
            }
            snprintf(lines[i], sizeof(lines[i]), "env %d same after %d ticks%s", i, r->ticks,
                     r->cold_site ? " (then cold)" : r->stop_rc ? " (then fail-closed, same rc)" : "");
            status[i] = 1;
            _exit(0);
        }
        running++;
    }
    while (waitpid(-1, NULL, 0) > 0)
        ;
    {
        int same = 0;
        long ticks = 0;
        for (i = 0; i < n; i++) {
            const fp_result_t *r = (const fp_result_t *)(all + rec * (size_t)i);
            printf("%s\n", lines[i]);
            same += status[i] == 1;
            if (status[i] == 1)
                ticks += r->ticks;
        }
        printf("FULL_PARITY same %d/%d envs, %ld ticks compared\n", same, n, ticks);
        return same == n ? 0 : 1;
    }
}

int main(int argc, char **argv)
{
    if (argc < 4) {
        fprintf(stderr, "usage: full_cpu export SCENARIO BLOB | cmp SCENARIO RESULTS [jobs]\n");
        return 2;
    }
    if (fc_load(argv[2]))
        return 1;
    if (!strcmp(argv[1], "export"))
        return fc_export(argv[3]);
    if (!strcmp(argv[1], "cmp"))
        return fc_cmp(argv[3], argc > 4 ? atoi(argv[4]) : 8);
    return 2;
}
