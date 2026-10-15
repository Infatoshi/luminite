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
#include <time.h>
#include "fp_action.h"
#include "fp_liq.h"
#include "terraria/item/item.h"
#include "terraria/tables/item_defaults.h"
#include "world_update_priv.h"

extern char __executable_start, etext, edata, end;

static int fc_writes(int32_t ticks, int32_t envs);
static int64_t *fc_private_blocks(const uint8_t *changed, size_t *n_out);
static void fc_mark(const void *p, size_t bytes);
static size_t fc_count_changed(void);
static void fc_mark_walk(const tr_ck_value_t *v, int depth);
static uint8_t *g_wr_changed; /* FC_DIFF: arena words whose value changed (1 byte per word) */
static uint8_t *g_wr_lo;
static size_t g_wr_pages;
static uint8_t *g_wr_hit;
static int g_wr_quiet;
static tr_ck_arena_t g_fc_arena;
static tr_tick_checkpoint_t g_fc_ck;
static tr_tick_sim_t *g_fc_sim;

static int fc_load(const char *input)
{
    /* Page aligned: the shared-tree export works in 4 KB pages of the arena. */
    void *mem = aligned_alloc(4096, TE_ARENA);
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
    /* FC_CLIENT=0: headless (dedServ, netMode 0, no client frame), the
     * server-style training mode: no light, no draw-time cosmetics. */
    if (getenv("FC_CLIENT"))
        g_client = atoi(getenv("FC_CLIENT"));
    if (te_setup(g_fc_sim, &g_fc_ck) < 0) {
        fprintf(stderr, "setup failed %s\n", g_fc_sim->err);
        return 1;
    }
    /* FC_LIQUID=0: liquids frozen (sim->arena_liquid_off, tick_env
     * --liquid 0), full_gpu's FP_LIQUID=0 and fg_env's liquid_off. */
    if (getenv("FC_LIQUID") && !atoi(getenv("FC_LIQUID")))
        g_fc_sim->arena_liquid_off = 1;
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

/* The 2 MB granules of the sim (offsets from its start) whose bytes change
 * between ticks in any of ENVS scripted envs over TICKS ticks. full_gpu
 * maps every other granule to one physical copy shared by all envs (a
 * write of the same value is harmless; full_gpu checks the shared copy is
 * unchanged after every run). Returns flags, one per granule. */
static uint8_t *fc_sim_changed_granules(int32_t ticks, int32_t envs, size_t *ng_out)
{
    size_t G = (size_t)2 << 20, bytes = sizeof(*g_fc_sim), ng = (bytes + G - 1) / G, g;
    uint8_t *flags = calloc(ng, 1);
    int32_t e;
    for (e = 0; e < envs; e++) {
        int fd[2];
        pid_t c;
        if (pipe(fd))
            return NULL;
        c = fork();
        if (c == 0) {
            uint8_t *prev = malloc(bytes), *fl = calloc(ng, 1);
            int32_t t;
            close(fd[0]);
            tr_rng_stream_seed(&g_fc_sim->main_rand, 1000 + e);
            g_fc_sim->main_rand.verify = 0;
            g_fc_sim->main_rand.calls = NULL;
            memcpy(prev, g_fc_sim, bytes);
            for (t = 0; t < ticks; t++) {
                int rc = fc_tick(g_fc_sim, e, t);
                for (g = 0; g < ng; g++) {
                    size_t a = g * G, n = a + G > bytes ? bytes - a : G;
                    if (fl[g])
                        continue;
                    if (memcmp((uint8_t *)g_fc_sim + a, prev + a, n) != 0)
                        fl[g] = 1;
                }
                if (rc)
                    break;
            }
            if (write(fd[1], fl, ng) != (ssize_t)ng)
                _exit(1);
            _exit(0);
        }
        close(fd[1]);
        {
            uint8_t *fl = malloc(ng);
            if (read(fd[0], fl, ng) == (ssize_t)ng)
                for (g = 0; g < ng; g++)
                    flags[g] |= fl[g];
            free(fl);
        }
        close(fd[0]);
        waitpid(c, NULL, 0);
    }
    *ng_out = ng;
    return flags;
}

/* full_cpu simdiff SCENARIO ENVS TICKS OUT: the sim bytes that ever differ
 * from their value after load, over ENVS scripted envs x TICKS ticks (one
 * byte per sim byte, OR over envs), written to OUT; the change count per
 * 4 KB page is printed. Which state a world really owns. */
static int fc_simdiff(int32_t envs, int32_t ticks, const char *out)
{
    size_t bytes = sizeof(*g_fc_sim), k;
    uint8_t *all = calloc(bytes, 1);
    int32_t e;
    int rfd[256];
    pid_t pid[256];
    FILE *f;
    if (envs > 256)
        envs = 256;
    /* Every env in its own child at once; the parent ORs their maps. */
    for (e = 0; e < envs; e++) {
        int fd[2];
        if (pipe(fd))
            return 1;
        pid[e] = fork();
        if (pid[e] == 0) {
            uint8_t *start = malloc(bytes), *ch = calloc(bytes, 1);
            int32_t t;
            size_t off;
            close(fd[0]);
            tr_rng_stream_seed(&g_fc_sim->main_rand, 1000 + e);
            g_fc_sim->main_rand.verify = 0;
            g_fc_sim->main_rand.calls = NULL;
            memcpy(start, g_fc_sim, bytes);
            for (t = 0; t < ticks; t++) {
                const uint64_t *now = (const uint64_t *)g_fc_sim, *st = (const uint64_t *)start;
                int rc = fc_tick(g_fc_sim, e, t);
                for (k = 0; k < bytes / 8; k++)
                    if (now[k] != st[k]) {
                        size_t b;
                        for (b = 0; b < 8; b++)
                            ch[k * 8 + b] |= ((const uint8_t *)g_fc_sim)[k * 8 + b] != start[k * 8 + b];
                    }
                if (rc)
                    break;
            }
            for (off = 0; off < bytes;) {
                ssize_t w = write(fd[1], ch + off, bytes - off);
                if (w <= 0)
                    _exit(1);
                off += (size_t)w;
            }
            _exit(0);
        }
        close(fd[1]);
        rfd[e] = fd[0];
    }
    for (e = 0; e < envs; e++) {
        uint8_t *ch = malloc(bytes);
        size_t off = 0;
        while (off < bytes) {
            ssize_t r = read(rfd[e], ch + off, bytes - off);
            if (r <= 0)
                break;
            off += (size_t)r;
        }
        for (k = 0; k < off; k++)
            all[k] |= ch[k];
        free(ch);
        close(rfd[e]);
        waitpid(pid[e], NULL, 0);
    }
    f = fopen(out, "wb");
    if (!f || fwrite(all, 1, bytes, f) != bytes)
        return 1;
    fclose(f);
    {
        size_t nch = 0;
        for (k = 0; k < bytes; k++)
            nch += all[k];
        printf("simdiff: %zu of %zu sim bytes change over %d envs x %d ticks\n", nch, bytes, (int)envs, (int)ticks);
    }
    return 0;
}

/* full_cpu difwin SCENARIO ENVS TICKS: how big a world's change set is over
 * windows of 1, 10, 60 and 600 ticks: sim bytes (light maps apart) and
 * tiles that differ at the window's end from its start, mean and max over
 * windows and envs. The size of a diff log that resets every window. */
enum { FC_NW = 4 };
static const int32_t k_fc_win[FC_NW] = {1, 10, 60, 600};

static size_t fc_count_diff(const uint8_t *a, const uint8_t *b, size_t lo, size_t hi)
{
    size_t k = lo, n = 0;
    while (k < hi) {
        size_t c = hi - k < 4096 ? hi - k : 4096;
        if (memcmp(a + k, b + k, c)) {
            size_t q;
            for (q = 0; q < c; q++)
                n += a[k + q] != b[k + q];
        }
        k += c;
    }
    return n;
}

static int fc_difwin(int32_t envs, int32_t ticks)
{
    size_t bytes = sizeof(*g_fc_sim);
    const tr_world_t *w = &g_fc_ck.world;
    size_t nt = (size_t)w->width * (size_t)w->height;
    size_t llo = offsetof(tr_tick_sim_t, light), lhi = llo + sizeof(g_fc_sim->light);
    int32_t e;
    int rfd[64];
    pid_t pid[64];
    double acc[FC_NW][3] = {{0}}; /* sim (no light), light, tiles: sums */
    double mx[FC_NW][3] = {{0}};
    long cnt[FC_NW] = {0};
    if (envs > 64)
        envs = 64;
    for (e = 0; e < envs; e++) {
        int fd[2];
        if (pipe(fd))
            return 1;
        pid[e] = fork();
        if (pid[e] == 0) {
            double a2[FC_NW][3] = {{0}}, m2[FC_NW][3] = {{0}};
            long c2[FC_NW] = {0};
            uint8_t *snap[FC_NW], *tsnap[FC_NW];
            int32_t t, k;
            close(fd[0]);
            tr_rng_stream_seed(&g_fc_sim->main_rand, 1000 + e);
            g_fc_sim->main_rand.verify = 0;
            g_fc_sim->main_rand.calls = NULL;
            for (k = 0; k < FC_NW; k++) {
                snap[k] = malloc(bytes);
                tsnap[k] = malloc(nt * 15);
            }
#define FC_TSNAP(dst) do { memcpy((dst), w->tile_type, nt * 2); memcpy((dst) + nt * 2, w->wall_type, nt * 2); \
                           memcpy((dst) + nt * 4, w->liquid, nt * 2); memcpy((dst) + nt * 6, w->visibility, nt); \
                           memcpy((dst) + nt * 7, w->state, nt * 8); } while (0)
            for (k = 0; k < FC_NW; k++) {
                memcpy(snap[k], g_fc_sim, bytes);
                FC_TSNAP(tsnap[k]);
            }
            for (t = 0; t < ticks; t++) {
                int rc = fc_tick(g_fc_sim, e, t);
                for (k = 0; k < FC_NW; k++) {
                    if ((t + 1) % k_fc_win[k])
                        continue;
                    {
                        const uint8_t *now = (const uint8_t *)g_fc_sim;
                        double v[3];
                        size_t ch = 0, i;
                        v[0] = (double)(fc_count_diff(now, snap[k], 0, llo) + fc_count_diff(now, snap[k], lhi, bytes));
                        v[1] = (double)fc_count_diff(now, snap[k], llo, lhi);
                        /* tiles with any field changed */
                        for (i = 0; i < nt; i++) {
                            if ((i & 63) == 0 && i + 64 <= nt
                                && !memcmp(&w->state[i], tsnap[k] + nt * 7 + i * 8, 64 * 8)
                                && !memcmp(&w->liquid[i], tsnap[k] + nt * 4 + i * 2, 64 * 2)
                                && !memcmp(&w->tile_type[i], tsnap[k] + i * 2, 64 * 2)
                                && !memcmp(&w->wall_type[i], tsnap[k] + nt * 2 + i * 2, 64 * 2)
                                && !memcmp(&w->visibility[i], tsnap[k] + nt * 6 + i, 64)) {
                                i += 63;
                                continue;
                            }
                            ch += memcmp(&w->state[i], tsnap[k] + nt * 7 + i * 8, 8)
                                  || memcmp(&w->liquid[i], tsnap[k] + nt * 4 + i * 2, 2)
                                  || memcmp(&w->tile_type[i], tsnap[k] + i * 2, 2)
                                  || memcmp(&w->wall_type[i], tsnap[k] + nt * 2 + i * 2, 2)
                                  || w->visibility[i] != tsnap[k][nt * 6 + i];
                        }
                        v[2] = (double)ch;
                        for (i = 0; i < 3; i++) {
                            a2[k][i] += v[i];
                            if (v[i] > m2[k][i])
                                m2[k][i] = v[i];
                        }
                        c2[k]++;
                        memcpy(snap[k], g_fc_sim, bytes);
                        FC_TSNAP(tsnap[k]);
                    }
                }
                if (rc)
                    break;
            }
#undef FC_TSNAP
            if (write(fd[1], a2, sizeof(a2)) < 0 || write(fd[1], m2, sizeof(m2)) < 0 || write(fd[1], c2, sizeof(c2)) < 0)
                _exit(1);
            _exit(0);
        }
        close(fd[1]);
        rfd[e] = fd[0];
    }
    for (e = 0; e < envs; e++) {
        double a2[FC_NW][3], m2[FC_NW][3];
        long c2[FC_NW];
        int k, i;
        if (read(rfd[e], a2, sizeof(a2)) == sizeof(a2) && read(rfd[e], m2, sizeof(m2)) == sizeof(m2)
            && read(rfd[e], c2, sizeof(c2)) == sizeof(c2))
            for (k = 0; k < FC_NW; k++) {
                for (i = 0; i < 3; i++) {
                    acc[k][i] += a2[k][i];
                    if (m2[k][i] > mx[k][i])
                        mx[k][i] = m2[k][i];
                }
                cnt[k] += c2[k];
            }
        close(rfd[e]);
        waitpid(pid[e], NULL, 0);
    }
    {
        int k;
        for (k = 0; k < FC_NW; k++)
            if (cnt[k])
                printf("difwin W=%d ticks (%ld windows): sim bytes mean %.0f max %.0f | light bytes mean %.0f max %.0f | "
                       "tiles mean %.0f max %.0f\n",
                       (int)k_fc_win[k], cnt[k], acc[k][0] / cnt[k], mx[k][0], acc[k][1] / cnt[k], mx[k][1],
                       acc[k][2] / cnt[k], mx[k][2]);
    }
    return 0;
}

/* full_cpu census SCENARIO [TICKS]: slot use at load and the peak over
 * TICKS scripted ticks (one env): highest active projectile, NPC, item and
 * dust index + 1, numLiquid, numLiquidBuffer. What fitted caps must hold. */
static void fc_census_now(const tr_tick_sim_t *s, int32_t *m)
{
    int32_t i;
    for (i = 0; i < TR_TICK_SIM_PROJECTILE_CAP; i++)
        if (s->projectiles[i].active && i + 1 > m[0]) m[0] = i + 1;
    for (i = 0; i < TR_TICK_SIM_NPC_CAP; i++)
        if (s->npcs[i].active && i + 1 > m[1]) m[1] = i + 1;
    for (i = 0; i < TR_TICK_SIM_ITEM_CAP; i++)
        if (s->items[i].active && i + 1 > m[2]) m[2] = i + 1;
    for (i = 0; i < TR_TICK_DUST_N; i++)
        if (s->dust[i].active && i + 1 > m[3]) m[3] = i + 1;
    if (wu_work_i32((tr_tick_sim_t *)s, TR_WU_FLD_NUM_LIQUID) > m[4]) m[4] = wu_work_i32((tr_tick_sim_t *)s, TR_WU_FLD_NUM_LIQUID);
    if (wu_work_i32((tr_tick_sim_t *)s, TR_WU_FLD_NUM_LIQUID_BUFFER) > m[5])
        m[5] = wu_work_i32((tr_tick_sim_t *)s, TR_WU_FLD_NUM_LIQUID_BUFFER);
}

static int fc_census(int32_t ticks)
{
    int32_t a[6] = {0}, p[6] = {0}, t;
    fc_census_now(g_fc_sim, a);
    memcpy(p, a, sizeof(p));
    struct timespec c0, c1;
    tr_rng_stream_seed(&g_fc_sim->main_rand, 1000);
    g_fc_sim->main_rand.verify = 0;
    g_fc_sim->main_rand.calls = NULL;
    clock_gettime(CLOCK_MONOTONIC, &c0);
    for (t = 0; t < ticks; t++) {
        if (fc_tick(g_fc_sim, 0, t))
            break;
        fc_census_now(g_fc_sim, p);
    }
    clock_gettime(CLOCK_MONOTONIC, &c1);
    printf("census load proj %d npc %d item %d dust %d liquid %d buffer %d | peak %d ticks proj %d npc %d item %d dust %d liquid %d buffer %d | "
           "ticks in %.3f s\n", a[0], a[1], a[2], a[3], a[4], a[5], (int)t, p[0], p[1], p[2], p[3], p[4], p[5],
           (double)(c1.tv_sec - c0.tv_sec) + 1e-9 * (double)(c1.tv_nsec - c0.tv_nsec));
    return 0;
}

/* full_cpu lshare SCENARIO ENVS TICKS: do scripted worlds forked from one
 * save keep the same liquid state? Per tick, a hash of the liquid list, the
 * liquid buffer and the liquid work fields; every 60 ticks also the whole
 * liquid and tile-state layers. Prints, per checkpoint, how many envs match
 * the most common hash. Liquid draws no RNG, so a match means its update
 * could be computed once and shared. */
static uint64_t fc_h64(uint64_t h, const void *p, size_t n)
{
    const uint8_t *b = (const uint8_t *)p;
    size_t i;
    for (i = 0; i + 8 <= n; i += 8) {
        uint64_t v;
        memcpy(&v, b + i, 8);
        h = (h ^ v) * 0x100000001b3ull;
        h ^= h >> 29;
    }
    for (; i < n; i++)
        h = (h ^ b[i]) * 0x100000001b3ull;
    return h;
}

static uint64_t fc_lhash(tr_tick_sim_t *s)
{
    uint64_t h = 1469598103934665603ull;
    int32_t m, nl = wu_work_i32(s, TR_WU_FLD_NUM_LIQUID), nb = wu_work_i32(s, TR_WU_FLD_NUM_LIQUID_BUFFER);
    for (m = 0; m <= TR_WU_FLD_MAIN_LIQUID_BUFFER; m++) {
        int32_t v = wu_work_i32(s, m) ^ (wu_work_bool(s, m) << 30);
        h = fc_h64(h, &v, 4);
    }
    for (m = 0; m < nl; m++) {
        tr_worldgen_liquid_t *o = wu_liq_obj(s, m);
        if (o)
            h = fc_h64(h, o, sizeof(*o));
    }
    for (m = 0; m < nb; m++) {
        tr_worldgen_liquid_buffer_t *o = wu_lbuf_obj(s, m);
        if (o)
            h = fc_h64(h, o, sizeof(*o));
    }
    return h;
}

/* Shared liquid reference ("LREF"; FP_LIQ_REF=T at export, headless; the
 * layout is fp_liq.h). One idle world steps T ticks; around each
 * UpdateLiquid (linked with --wrap) the recorder keeps what the step
 * changed. The record stops at the first step whose inputs differ from the
 * previous step's outputs (the reference itself changed tiles, liquid or
 * genRand outside the step). */
_Static_assert(FP_LREF_NW == TR_WU_FLD_MAIN_LIQUID_BUFFER + 1, "liquid work fields");
#define FC_LREF_NW FP_LREF_NW
typedef fp_lref_hdr_t fc_lref_hdr_t;
typedef fp_lref_wr_t fc_lref_wr_t;
typedef fp_lref_run_t fc_lref_run_t;

static int g_lr_on;          /* recording */
static int32_t g_lr_t;       /* steps recorded */
static int g_lr_stop;        /* the reference left its own trajectory */
static uint8_t *g_lr_lay;    /* tile layers after the previous step */
static uint8_t *g_lr_sim;    /* sim before this step */
static uint8_t *g_lr_buf;    /* the records */
static size_t g_lr_len, g_lr_cap, g_lr_prev; /* g_lr_prev: last record's offset */
static long g_lr_writes, g_lr_runs, g_lr_unshare;
static int32_t g_lr_hwl, g_lr_hwb; /* most list / buffer entries held so far */

static void *fc_lr_grow(size_t n)
{
    void *p;
    if (g_lr_len + n > g_lr_cap) {
        g_lr_cap = (g_lr_len + n) * 2;
        g_lr_buf = realloc(g_lr_buf, g_lr_cap);
    }
    p = g_lr_buf + g_lr_len;
    g_lr_len += n;
    return p;
}

static const size_t k_lr_lsz[5] = {2, 2, 2, 1, 8};

static uint8_t *fc_lr_layer(const tr_world_t *w, int k)
{
    switch (k) {
    case 0: return (uint8_t *)w->tile_type;
    case 1: return (uint8_t *)w->wall_type;
    case 2: return (uint8_t *)w->liquid;
    case 3: return (uint8_t *)w->visibility;
    default: return (uint8_t *)w->state;
    }
}

static void fc_lr_work(tr_tick_sim_t *s, int32_t *wi, uint8_t *wb)
{
    int k;
    for (k = 0; k < FC_LREF_NW; k++) {
        wi[k] = wu_work_i32(s, k);
        wb[k] = (uint8_t)wu_work_bool(s, k);
    }
}

int __real_tr_liquid_update_liquid(tr_tick_sim_t *sim);
int __wrap_tr_liquid_update_liquid(tr_tick_sim_t *sim)
{
    const tr_world_t *w = &sim->ck->world;
    size_t nt = (size_t)w->width * (size_t)w->height, k, off;
    size_t lso = offsetof(tr_tick_sim_t, liquid_state), lse = lso + sizeof(sim->liquid_state);
    size_t gro = offsetof(tr_tick_sim_t, gen_rand), gre = gro + sizeof(sim->gen_rand);
    size_t hdr_at;
    fc_lref_hdr_t h;
    uint64_t main_draws;
    int rc, l;
    if (!g_lr_on || g_lr_stop)
        return __real_tr_liquid_update_liquid(sim);
    memset(&h, 0, sizeof(h));
    /* Inputs equal the previous step's outputs? (tile layers here; the list,
     * work fields and genRand were kept from the previous record) */
    if (g_lr_t > 0) {
        for (l = 0, off = 0; l < 5; l++) {
            if (memcmp(g_lr_lay + off, fc_lr_layer(w, l), nt * k_lr_lsz[l])) {
                g_lr_stop = 1;
                return __real_tr_liquid_update_liquid(sim);
            }
            off += nt * k_lr_lsz[l];
        }
    } else {
        for (l = 0, off = 0; l < 5; l++) {
            memcpy(g_lr_lay + off, fc_lr_layer(w, l), nt * k_lr_lsz[l]);
            off += nt * k_lr_lsz[l];
        }
    }
    fc_lr_work(sim, h.wi_pre, h.wb_pre);
    h.gen_pre = sim->gen_rand;
    if (g_lr_t > 0) {
        /* the previous record's outputs: work fields, genRand, the list */
        fc_lref_hdr_t ph;
        const uint8_t *lp;
        memcpy(&ph, g_lr_buf + g_lr_prev, sizeof(ph));
        lp = g_lr_buf + g_lr_prev + ph.bytes - ph.nb * sizeof(tr_worldgen_liquid_buffer_t)
             - ph.nl * sizeof(tr_worldgen_liquid_t);
        if (memcmp(ph.wi_post, h.wi_pre, sizeof(h.wi_pre)) || memcmp(ph.wb_post, h.wb_pre, sizeof(h.wb_pre))
            || memcmp(&ph.gen_post, &h.gen_pre, offsetof(tr_rng_stream_t, calls))
            || memcmp(lp, sim->liquid_state.arr, ph.nl * sizeof(tr_worldgen_liquid_t))
            || memcmp(lp + ph.nl * sizeof(tr_worldgen_liquid_t), sim->liquid_state.buf,
                      ph.nb * sizeof(tr_worldgen_liquid_buffer_t))) {
            g_lr_stop = 1;
            return __real_tr_liquid_update_liquid(sim);
        }
    }
    memcpy(g_lr_sim, sim, sizeof(*sim));
    if (g_lr_t == 0) {
        g_lr_hwl = h.wi_pre[TR_WU_FLD_NUM_LIQUID];
        g_lr_hwb = h.wi_pre[TR_WU_FLD_NUM_LIQUID_BUFFER];
    }
    main_draws = sim->main_rand.draw_count;
    rc = __real_tr_liquid_update_liquid(sim);
    hdr_at = g_lr_len;
    fc_lr_grow(sizeof(h));
    h.flags = rc == TR_TICK_OK && sim->main_rand.draw_count == main_draws;
    fc_lr_work(sim, h.wi_post, h.wb_post);
    h.gen_post = sim->gen_rand;
    /* tile writes, and the snapshot becomes the outputs */
    for (l = 0, off = 0; l < 5; l++) {
        size_t sz = k_lr_lsz[l];
        uint8_t *now = fc_lr_layer(w, l), *was = g_lr_lay + off;
        for (k = 0; k < nt; k += 512) {
            size_t c = nt - k < 512 ? nt - k : 512, q;
            if (!memcmp(now + k * sz, was + k * sz, c * sz))
                continue;
            for (q = k; q < k + c; q++)
                if (memcmp(now + q * sz, was + q * sz, sz)) {
                    fc_lref_wr_t *wr = fc_lr_grow(sizeof(*wr));
                    wr->id = (uint32_t)q;
                    wr->layer = (uint32_t)l;
                    wr->val = 0;
                    memcpy(&wr->val, now + q * sz, sz);
                    memcpy(was + q * sz, now + q * sz, sz);
                    h.nw++;
                }
        }
        off += nt * sz;
    }
    /* other sim bytes the step changed (the list and genRand go whole) */
    {
        const uint8_t *now = (const uint8_t *)sim, *was = g_lr_sim;
        size_t n = sizeof(*sim);
        k = 0;
        while (k < n) {
            size_t e;
            if (k == lso) { k = lse; continue; }
            if (k == gro) { k = gre; continue; }
            if (now[k] == was[k]) { k++; continue; }
            e = k + 1;
            while (e < n && e != lso && e != gro && (now[e] != was[e] || (e + 1 < n && now[e + 1] != was[e + 1])))
                e++;
            {
                fc_lref_run_t *r = fc_lr_grow(sizeof(*r));
                size_t padded = (e - k + 7) & ~(size_t)7;
                r->off = (uint32_t)k;
                r->len = (uint32_t)(e - k);
                memcpy(fc_lr_grow(padded), now + k, e - k);
                h.nd++;
            }
            k = e;
        }
    }
    /* Up to the most entries the list or buffer has held: a deletion moves
     * the last entry into the hole and leaves its old copy behind. */
    {
        /* within a step the list can grow past its final length and
         * shrink back: take the last entry the step changed */
        const tr_tick_sim_t *was = (const tr_tick_sim_t *)g_lr_sim;
        int32_t q;
        for (q = sim->liquid_state.n - 1; q >= g_lr_hwl; q--)
            if (memcmp(&sim->liquid_state.arr[q], &was->liquid_state.arr[q], sizeof(tr_worldgen_liquid_t))) {
                g_lr_hwl = q + 1;
                break;
            }
        for (q = sim->liquid_state.buf_n - 1; q >= g_lr_hwb; q--)
            if (memcmp(&sim->liquid_state.buf[q], &was->liquid_state.buf[q], sizeof(tr_worldgen_liquid_buffer_t))) {
                g_lr_hwb = q + 1;
                break;
            }
    }
    if (wu_work_i32(sim, TR_WU_FLD_NUM_LIQUID) > g_lr_hwl)
        g_lr_hwl = wu_work_i32(sim, TR_WU_FLD_NUM_LIQUID);
    if (wu_work_i32(sim, TR_WU_FLD_NUM_LIQUID_BUFFER) > g_lr_hwb)
        g_lr_hwb = wu_work_i32(sim, TR_WU_FLD_NUM_LIQUID_BUFFER);
    h.nl = (uint32_t)g_lr_hwl;
    h.nb = (uint32_t)g_lr_hwb;
    memcpy(fc_lr_grow(h.nl * sizeof(tr_worldgen_liquid_t)), sim->liquid_state.arr, h.nl * sizeof(tr_worldgen_liquid_t));
    memcpy(fc_lr_grow(h.nb * sizeof(tr_worldgen_liquid_buffer_t)), sim->liquid_state.buf,
           h.nb * sizeof(tr_worldgen_liquid_buffer_t));
    h.bytes = (uint32_t)(g_lr_len - hdr_at);
    memcpy(g_lr_buf + hdr_at, &h, sizeof(h));
    g_lr_prev = hdr_at;
    if (getenv("FC_LREF_TRACE"))
        fprintf(stderr, "lref step %d: numLiquid %d -> %d, hw %d, arr[%d].delay %d\n", (int)g_lr_t, h.wi_pre[TR_WU_FLD_NUM_LIQUID],
                h.wi_post[TR_WU_FLD_NUM_LIQUID], (int)g_lr_hwl, (int)atoi(getenv("FC_LREF_TRACE")),
                sim->liquid_state.arr[atoi(getenv("FC_LREF_TRACE"))].delay);
    g_lr_writes += h.nw;
    g_lr_runs += h.nd;
    g_lr_unshare += !(h.flags & 1);
    g_lr_t++;
    return rc;
}

/* Run the idle reference T ticks (in a child: the parent keeps the loaded
 * state) and return the records; *nt_out the ticks recorded. */
static uint8_t *fc_lref(int32_t ticks, size_t *len_out, int32_t *nt_out)
{
    const tr_world_t *w = &g_fc_ck.world;
    size_t nt = (size_t)w->width * (size_t)w->height;
    int fd[2];
    pid_t pid;
    uint8_t *out = NULL;
    size_t len = 0;
    int32_t got = 0;
    if (pipe(fd))
        return NULL;
    pid = fork();
    if (pid == 0) {
        int32_t t;
        close(fd[0]);
        g_lr_lay = malloc(nt * 15);
        g_lr_sim = malloc(sizeof(*g_fc_sim));
        tr_rng_stream_seed(&g_fc_sim->main_rand, 1000);
        g_fc_sim->main_rand.verify = 0;
        g_fc_sim->main_rand.calls = NULL;
        g_lr_on = 1;
        for (t = 0; t < ticks && !g_lr_stop; t++) {
            tr_tick_action_t act;
            int rc;
            tr_tick_action_idle(&act);
            rc = tr_client_frame_before_tick(g_fc_sim, 0);
            if (rc == TR_TICK_OK)
                rc = tr_tick_apply_action(g_fc_sim, &act);
            if (rc == TR_TICK_OK) {
                tr_client_frame_after_action(g_fc_sim, 0, 0);
                rc = tr_tick_run_in_world(g_fc_sim);
            }
            if (rc != TR_TICK_OK)
                break;
        }
        fprintf(stderr, "lref: %d steps recorded of %d ticks%s; tile writes %.1f per step, sim runs %.1f per step, "
                "unshareable steps %ld, %zu bytes\n", (int)g_lr_t, (int)ticks, g_lr_stop ? " (reference left its trajectory)" : "",
                g_lr_t ? (double)g_lr_writes / g_lr_t : 0.0, g_lr_t ? (double)g_lr_runs / g_lr_t : 0.0, g_lr_unshare, g_lr_len);
        if (write(fd[1], &g_lr_t, 4) != 4 || write(fd[1], &g_lr_len, sizeof(g_lr_len)) != sizeof(g_lr_len))
            _exit(1);
        for (size_t o = 0; o < g_lr_len;) {
            ssize_t r = write(fd[1], g_lr_buf + o, g_lr_len - o);
            if (r <= 0)
                _exit(1);
            o += (size_t)r;
        }
        _exit(0);
    }
    close(fd[1]);
    if (read(fd[0], &got, 4) == 4 && read(fd[0], &len, sizeof(len)) == sizeof(len)) {
        size_t o = 0;
        out = malloc(len ? len : 1);
        while (o < len) {
            ssize_t r = read(fd[0], out + o, len - o);
            if (r <= 0)
                break;
            o += (size_t)r;
        }
        if (o < len) {
            free(out);
            out = NULL;
        }
    }
    close(fd[0]);
    waitpid(pid, NULL, 0);
    *len_out = len;
    *nt_out = got;
    return out;
}

static int fc_lshare(int32_t envs, int32_t ticks)
{
    const tr_world_t *w = &g_fc_ck.world;
    size_t nt = (size_t)w->width * (size_t)w->height;
    int32_t e, t, ncp = ticks / 60;
    uint64_t *hl = calloc((size_t)envs * ticks, 8), *hw = calloc((size_t)envs * (ncp + 1), 16);
    int32_t *alive = calloc((size_t)envs, 4);
    int rfd[64];
    pid_t pid[64];
    if (envs > 64)
        envs = 64;
    for (e = 0; e < envs; e++) {
        int fd[2];
        if (pipe(fd))
            return 1;
        pid[e] = fork();
        if (pid[e] == 0) {
            uint64_t *a = calloc((size_t)ticks, 8), *b = calloc((size_t)(ncp + 1), 16);
            int32_t n = 0;
            close(fd[0]);
            if (getenv("FC_LSHARE_E0"))
                e += atoi(getenv("FC_LSHARE_E0"));
            tr_rng_stream_seed(&g_fc_sim->main_rand, 1000 + e);
            g_fc_sim->main_rand.verify = 0;
            g_fc_sim->main_rand.calls = NULL;
            for (t = 0; t < ticks; t++) {
                if (fc_tick(g_fc_sim, e, t))
                    break;
                a[t] = fc_lhash(g_fc_sim);
                if (getenv("FC_LSHARE_TRACE") && t < atoi(getenv("FC_LSHARE_TRACE")))
                    fprintf(stderr, "trace env %d tick %d: gen_rand %016llx liquid %d buffer %d wet %d hash %016llx\n", (int)e, (int)t + 1,
                            (unsigned long long)fc_h64(1, &g_fc_sim->gen_rand, sizeof(g_fc_sim->gen_rand)),
                            (int)wu_work_i32(g_fc_sim, TR_WU_FLD_NUM_LIQUID),
                            (int)wu_work_i32(g_fc_sim, TR_WU_FLD_NUM_LIQUID_BUFFER),
                            (int)wu_work_i32(g_fc_sim, TR_WU_FLD_WET_COUNTER), (unsigned long long)a[t]);
                if ((t + 1) % 60 == 0) {
                    b[2 * ((t + 1) / 60)] = fc_h64(1, w->liquid, nt * sizeof(*w->liquid));
                    b[2 * ((t + 1) / 60) + 1] = fc_h64(1, w->state, nt * sizeof(*w->state));
                }
                n = t + 1;
            }
            if (write(fd[1], &n, 4) < 0 || write(fd[1], a, (size_t)ticks * 8) < 0
                || write(fd[1], b, (size_t)(ncp + 1) * 16) < 0)
                _exit(1);
            _exit(0);
        }
        close(fd[1]);
        rfd[e] = fd[0];
    }
    for (e = 0; e < envs; e++) {
        FILE *f = fdopen(rfd[e], "rb");
        if (!f || fread(&alive[e], 4, 1, f) != 1 || fread(hl + (size_t)e * ticks, 8, (size_t)ticks, f) != (size_t)ticks
            || fread(hw + (size_t)e * (ncp + 1) * 2, 16, (size_t)(ncp + 1), f) != (size_t)(ncp + 1))
            alive[e] = 0;
        if (f)
            fclose(f);
        waitpid(pid[e], NULL, 0);
    }
    /* first tick each env leaves the majority list hash */
    {
        int32_t *left = malloc((size_t)envs * 4);
        for (e = 0; e < envs; e++)
            left[e] = -1;
        for (t = 0; t < ticks; t++) {
            int32_t best = 0, live = 0, i, j;
            uint64_t bh = 0;
            for (i = 0; i < envs; i++) {
                int32_t c = 0;
                if (alive[i] <= t)
                    continue;
                live++;
                for (j = 0; j < envs; j++)
                    c += alive[j] > t && hl[(size_t)j * ticks + t] == hl[(size_t)i * ticks + t];
                if (c > best) {
                    best = c;
                    bh = hl[(size_t)i * ticks + t];
                }
            }
            for (i = 0; i < envs; i++)
                if (alive[i] > t && left[i] < 0 && hl[(size_t)i * ticks + t] != bh)
                    left[i] = t;
            if ((t + 1) % 60 == 0 || t == 0) {
                int32_t cw = 0, cs = 0, k = (t + 1) / 60;
                if ((t + 1) % 60 == 0) {
                    for (i = 0; i < envs; i++) {
                        int32_t c1 = 0, c2 = 0;
                        if (alive[i] <= t)
                            continue;
                        for (j = 0; j < envs; j++) {
                            if (alive[j] <= t)
                                continue;
                            c1 += hw[((size_t)j * (ncp + 1) + k) * 2] == hw[((size_t)i * (ncp + 1) + k) * 2];
                            c2 += hw[((size_t)j * (ncp + 1) + k) * 2 + 1] == hw[((size_t)i * (ncp + 1) + k) * 2 + 1];
                        }
                        if (c1 > cw) cw = c1;
                        if (c2 > cs) cs = c2;
                    }
                }
                printf("lshare tick %d: live %d | liquid list same %d | liquid layer same %d | tile state same %d\n",
                       (int)t + 1, (int)live, (int)best, (int)cw, (int)cs);
            }
        }
        for (e = 0; e < envs; e++)
            printf("lshare env %d: ran %d ticks, left the majority liquid list at %d\n", (int)e, (int)alive[e], (int)left[e]);
        free(left);
    }
    return 0;
}

static int fc_export(const char *out)
{
    tr_tick_sim_t *s = calloc(1, sizeof(*s));
    const tr_world_t *w = &g_fc_ck.world;
    size_t n = (size_t)w->width * (size_t)w->height;
    fp_blob_t b;
    FILE *f;

    /* The sim keeps its pointers: full_gpu rebases ck and world_bind_fp
     * into the env's relocated checkpoint. */
    memcpy(s, g_fc_sim, sizeof(*s));
    s->par_for = NULL;
    s->par_ud = NULL;
    s->main_rand.calls = NULL;
    s->main_rand.blocks = NULL;
    s->gen_rand.calls = NULL;
    s->gen_rand.blocks = NULL;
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
    {
        /* The relocatable checkpoint (fp_tree_t). The binary's static data
         * is read piece by piece from /proc/self/maps (holes are zeros). */
        fp_tree_t t;
        uintptr_t blo = (uintptr_t)&etext, bhi = (uintptr_t)&end;
        uint8_t *bin = calloc(1, bhi - blo);
        FILE *m = fopen("/proc/self/maps", "r");
        char line[512];
        while (m && fgets(line, sizeof(line), m)) {
            unsigned long a, z;
            if (sscanf(line, "%lx-%lx", &a, &z) != 2 || z <= blo || a >= bhi || !strstr(line, " r"))
                continue;
            if (a < blo)
                a = blo;
            if (z > bhi)
                z = bhi;
            memcpy(bin + (a - blo), (const void *)a, z - a);
        }
        if (m)
            fclose(m);
        memset(&t, 0, sizeof(t));
        t.arena_lo = (uintptr_t)g_fc_arena.base;
        t.arena_used = g_fc_arena.used;
        t.bin_lo = blo;
        t.bin_hi = bhi;
        t.ck_addr = (uintptr_t)&g_fc_ck;
        t.ck_bytes = sizeof(g_fc_ck);
        t.sim_addr = (uintptr_t)g_fc_sim;
        t.world[0] = (uintptr_t)w->tile_type;
        t.world[1] = (uintptr_t)w->wall_type;
        t.world[2] = (uintptr_t)w->liquid;
        t.world[3] = (uintptr_t)w->visibility;
        t.world[4] = (uintptr_t)w->state;
        fwrite(&t, sizeof(t), 1, f);
        fwrite(&g_fc_ck, sizeof(g_fc_ck), 1, f);
        fwrite(bin, 1, bhi - blo, f);
        fwrite(g_fc_arena.base, 1, g_fc_arena.used, f);
        free(bin);
        /* FP_TOUCH_ENVS=E [FP_TOUCH_TICKS=T]: the arena pages the tick reads
         * or writes over E scripted envs (page protection on the CPU), so
         * full_gpu backs only those 2 MB granules. Absent: full_gpu copies
         * the whole arena. */
        if (getenv("FP_TOUCH_ENVS")) {
            uint64_t page_lo, npages;
            int32_t te = atoi(getenv("FP_TOUCH_ENVS"));
            int32_t tt = getenv("FP_TOUCH_TICKS") ? atoi(getenv("FP_TOUCH_TICKS")) : 1000;
            uint32_t magic = 0x48434f54u; /* "TOCH" */
            setenv("FC_TOUCH", "1", 1);
            g_wr_quiet = 1;
            fc_writes(tt, te);
            page_lo = (uint64_t)(uintptr_t)g_wr_lo;
            npages = g_wr_pages;
            fwrite(&magic, sizeof(magic), 1, f);
            fwrite(&page_lo, sizeof(page_lo), 1, f);
            fwrite(&npages, sizeof(npages), 1, f);
            fwrite(g_wr_hit, 1, g_wr_pages, f);
            {
                size_t k, nt = 0;
                for (k = 0; k < g_wr_pages; k++)
                    nt += g_wr_hit[k] != 0;
                printf("export: touch set %zu of %zu arena pages (%d envs x %d ticks)\n", nt, g_wr_pages,
                       te, tt);
            }
            /* FP_TREE_SHARED=1: the words the tick changes over the same
             * envs and ticks, and the tree blocks each env must own
             * (fc_private_blocks): full_gpu keeps one shared tree and only
             * these blocks per env. */
            if (getenv("FP_TREE_SHARED")) {
                uint32_t m2 = 0x4b4c4250u; /* "PBLK" */
                size_t nblk = 0;
                uint64_t n64;
                int64_t *pb;
                unsetenv("FC_TOUCH");
                memset(g_wr_hit, 0, g_wr_pages);
                g_wr_changed = calloc(g_wr_pages * 512, 1);
                fc_writes(tt, te);
                {
                    /* The local player's object and everything under it
                     * (fields, inventory and bank items, buffs) are each
                     * env's own whatever the scripted run touched: a
                     * policy's deaths, pickups and item use write there. */
                    int32_t me = g_fc_sim->world.my_player;
                    size_t before = fc_count_changed(), after;
                    if (me >= 0 && g_fc_ck.players.objects && me < g_fc_ck.players.count) {
                        fc_mark(&g_fc_ck.players.objects[me], sizeof(tr_ck_value_t));
                        fc_mark_walk(&g_fc_ck.players.objects[me], 0);
                    }
                    after = fc_count_changed();
                    printf("export: local player subtree adds %zu words\n", after - before);
                }
                pb = fc_private_blocks(g_wr_changed, &nblk);
                if (!pb) {
                    fprintf(stderr, "export: the shared tree needs every changed word inside a tree block\n");
                    return 1;
                }
                n64 = nblk;
                fwrite(&m2, sizeof(m2), 1, f);
                fwrite(&n64, sizeof(n64), 1, f);
                fwrite(pb, sizeof(int64_t), 2 * nblk, f);
                free(pb);
            }
        }
        /* FP_SIM_SHARED=1: the sim granules whose bytes change ("SIMG"). */
        if (getenv("FP_SIM_SHARED")) {
            uint32_t m3 = 0x474d4953u; /* "SIMG" */
            int32_t te = getenv("FP_TOUCH_ENVS") ? atoi(getenv("FP_TOUCH_ENVS")) : 8;
            int32_t tt = getenv("FP_TOUCH_TICKS") ? atoi(getenv("FP_TOUCH_TICKS")) : 1000;
            size_t ng = 0, g, nch = 0;
            uint64_t n64;
            uint8_t *fl = fc_sim_changed_granules(tt, te, &ng);
            if (!fl)
                return 1;
            for (g = 0; g < ng; g++)
                nch += fl[g];
            printf("export: sim granules changed %zu of %zu (%d envs x %d ticks):", nch, ng, te, tt);
            for (g = 0; g < ng; g++)
                if (fl[g])
                    printf(" %zu", g);
            printf("\n");
            n64 = ng;
            fwrite(&m3, sizeof(m3), 1, f);
            fwrite(&n64, sizeof(n64), 1, f);
            fwrite(fl, 1, ng, f);
            free(fl);
        }
        /* FP_LIQ_REF=T: the shared liquid reference ("LREF", fc_lref). */
        if (getenv("FP_LIQ_REF")) {
            uint32_t m4 = 0x4645524cu; /* "LREF" */
            size_t len = 0;
            int32_t got = 0;
            uint8_t *rec = fc_lref(atoi(getenv("FP_LIQ_REF")), &len, &got);
            uint64_t l64 = len;
            if (!rec)
                return 1;
            fwrite(&m4, sizeof(m4), 1, f);
            fwrite(&got, sizeof(got), 1, f);
            fwrite(&l64, sizeof(l64), 1, f);
            fwrite(rec, 1, len, f);
            free(rec);
        }
        {
            /* full_gpu's k_seed starts every env with none set. */
            int32_t t, nf = 0;
            for (t = 0; t < TR_ITEM_DEFAULTS_COUNT; t++)
                nf += tr_item_ammo_prop_fresh(t) != 0;
            printf("export: item types SetDefaults'd since load with ammo properties %d\n", (int)nf);
        }
        printf("export: interned strings %d of %d, %d of %d bytes\n", (int)g_fc_sim->str_n, (int)TR_TICK_SIM_STR_CAP,
               (int)g_fc_sim->str_used, (int)TR_TICK_SIM_STR_BYTES);
        printf("export: tree arena %zu bytes, static data %zu bytes, checkpoint struct %zu bytes\n",
               g_fc_arena.used, (size_t)(bhi - blo), sizeof(g_fc_ck));
    }
    fclose(f);
    if (getenv("FP_DEBUG"))
        printf("cpu: player_count %d my_player %d npc_count %d off(player_count) %zu\n",
               s->player_count, s->world.my_player, s->npc_count, offsetof(tr_tick_sim_t, player_count));
    printf("export %s: sim %zu bytes, world %dx%d, world hash %016llx\n", out, sizeof(*s),
           w->width, w->height, (unsigned long long)fc_world_hash(w));
    return 0;
}

/* Side pools hold checkpoint-tree values whose pointers differ between
 * processes (address randomization, device copies): a word that is a
 * pointer on both sides counts as equal, every other byte must match. */
static int fc_is_ptr(uint64_t v)
{
    return v >= 0x100000000ull && v < 0x800000000000ull; /* host or device address */
}

static long g_fc_pool_off;

static int fc_pool_differs(const void *cpu, const void *gpu, size_t n)
{
    const uint8_t *a = cpu, *b = gpu;
    size_t q;
    for (q = 0; q + 8 <= n; q += 8) {
        uint64_t x, y;
        memcpy(&x, a + q, 8);
        memcpy(&y, b + q, 8);
        if (x != y && !(fc_is_ptr(x) && fc_is_ptr(y))) {
            g_fc_pool_off = (long)q;
            return 1;
        }
    }
    g_fc_pool_off = (long)q;
    return memcmp(a + q, b + q, n - q) != 0;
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
                    if (cs != pools[i].size[id] || (cs && fc_pool_differs(s->pool_ptr[id], pools[i].data[id], cs))) {
                        size_t q = cs == pools[i].size[id] ? (size_t)g_fc_pool_off : 0;
                        uint64_t a = 0, g8 = 0;
                        if (q < cs) {
                            memcpy(&a, (uint8_t *)s->pool_ptr[id] + (q & ~(size_t)7), 8);
                            memcpy(&g8, pools[i].data[id] + (q & ~(size_t)7), 8);
                        }
                        snprintf(lines[i], sizeof(lines[i]),
                                 "env %d POOL %d differs after %d ticks at +%zu (cpu %016llx gpu %016llx, %llu bytes)",
                                 i, id, r->ticks, q, (unsigned long long)a, (unsigned long long)g8,
                                 (unsigned long long)cs);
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

/* full_cpu writes SCENARIO TICKS ENVS: which pages of the tree arena the
 * tick writes. The arena is made read-only; each first write to a page
 * faults, is recorded and unprotects that page. Prints the written 4 KB
 * pages and 2 MB granules (the CUDA mapping unit) over ENVS seeds. */
#include <signal.h>
#include <sys/mman.h>
static void fc_attrib(const uint8_t *hit, uintptr_t lo, size_t pages);

static void fc_wr_fault(int sig, siginfo_t *si, void *ctx)
{
    uintptr_t a = (uintptr_t)si->si_addr;
    (void)ctx;
    if (a >= (uintptr_t)g_wr_lo && a < (uintptr_t)g_wr_lo + g_wr_pages * 4096) {
        size_t pg = (a - (uintptr_t)g_wr_lo) / 4096;
        g_wr_hit[pg] = 1;
        mprotect(g_wr_lo + pg * 4096, 4096, PROT_READ | PROT_WRITE);
        return;
    }
    if (0) {
    }
    signal(sig, SIG_DFL);
    raise(sig);
}

static int fc_writes(int32_t ticks, int32_t envs)
{
    uintptr_t lo = ((uintptr_t)g_fc_arena.base + 4095) & ~(uintptr_t)4095;
    uintptr_t hi = ((uintptr_t)g_fc_arena.base + g_fc_arena.used) & ~(uintptr_t)4095;
    struct sigaction sa;
    int32_t e;
    size_t k, pages = 0, gran = 0, gtot = 0;
    uint8_t *gh;
    g_wr_lo = (uint8_t *)lo;
    g_wr_pages = (hi - lo) / 4096;
    g_wr_hit = calloc(g_wr_pages, 1);
    memset(&sa, 0, sizeof(sa));
    sa.sa_sigaction = fc_wr_fault;
    sa.sa_flags = SA_SIGINFO;
    sigaction(SIGSEGV, &sa, NULL);
    for (e = 0; e < envs; e++) {
        pid_t c = fork();
        if (c == 0) {
            int32_t t;
            /* FC_TOUCH=1: no access at all, so reads are recorded too. */
            uint8_t *orig = NULL;
            if (g_wr_changed) {
                orig = malloc(g_wr_pages * 4096);
                memcpy(orig, g_wr_lo, g_wr_pages * 4096);
            }
            mprotect(g_wr_lo, g_wr_pages * 4096, getenv("FC_TOUCH") ? PROT_NONE : PROT_READ);
            tr_rng_stream_seed(&g_fc_sim->main_rand, 1000 + e);
            g_fc_sim->main_rand.verify = 0;
            g_fc_sim->main_rand.calls = NULL;
            for (t = 0; t < ticks; t++)
                if (fc_tick(g_fc_sim, e, t))
                    break;
            {
                char path[64];
                FILE *f;
                snprintf(path, sizeof(path), "/dev/shm/fc_wr_%d", (int)getpid());
                f = fopen(path, "wb");
                fwrite(g_wr_hit, 1, g_wr_pages, f);
                if (orig) {
                    /* the words of the written pages whose value changed */
                    size_t pg, w;
                    mprotect(g_wr_lo, g_wr_pages * 4096, PROT_READ | PROT_WRITE);
                    for (pg = 0; pg < g_wr_pages; pg++)
                        if (g_wr_hit[pg])
                            for (w = pg * 512; w < pg * 512 + 512; w++)
                                if (memcmp(orig + w * 8, g_wr_lo + w * 8, 8) != 0)
                                    g_wr_changed[w] = 1;
                    fwrite(g_wr_changed, 1, g_wr_pages * 512, f);
                }
                fclose(f);
            }
            _exit(0);
        }
        waitpid(c, NULL, 0);
        {
            char path[64];
            FILE *f;
            uint8_t *h = malloc(g_wr_pages);
            snprintf(path, sizeof(path), "/dev/shm/fc_wr_%d", (int)c);
            f = fopen(path, "rb");
            if (f && fread(h, 1, g_wr_pages, f) == g_wr_pages)
                for (k = 0; k < g_wr_pages; k++)
                    g_wr_hit[k] |= h[k];
            if (f && g_wr_changed) {
                uint8_t *c2 = malloc(g_wr_pages * 512);
                if (fread(c2, 1, g_wr_pages * 512, f) == g_wr_pages * 512)
                    for (k = 0; k < g_wr_pages * 512; k++)
                        g_wr_changed[k] |= c2[k];
                free(c2);
            }
            if (f)
                fclose(f);
            unlink(path);
            free(h);
        }
    }
    gtot = (g_wr_pages * 4096 + (2u << 20) - 1) / (2u << 20);
    gh = calloc(gtot, 1);
    for (k = 0; k < g_wr_pages; k++)
        if (g_wr_hit[k]) {
            pages++;
            gh[(k * 4096) / (2u << 20)] = 1;
        }
    for (k = 0; k < gtot; k++)
        gran += gh[k];
    if (g_wr_quiet)
        return 0;
    printf("arena %zu pages (%zu MB): written %zu pages (%.1f MB), %zu of %zu 2 MB granules (%zu MB)\n",
           g_wr_pages, g_wr_pages * 4096 >> 20, pages, pages * 4096.0 / (1 << 20), gran, gtot, gran * 2);
    if (getenv("FC_ATTRIB"))
        fc_attrib(g_wr_hit, (uintptr_t)g_wr_lo, g_wr_pages);
    printf("written granules:");
    for (k = 0; k < gtot; k++)
        if (gh[k])
            printf(" %zu", k);
    printf("\n");
    return 0;
}

/* Attribution of touched arena pages to checkpoint-tree paths: every block
 * the tree points to (object field and name arrays, sequence items, dict
 * keys and values, strings) labelled with its top-level field. */
typedef struct {
    uintptr_t lo, hi;
    int label;
} fc_block_t;
static fc_block_t *g_blk;
static size_t g_nblk, g_capblk;
static char g_labels[4096][96];
static int g_nlabels;

static void fc_blk(const void *p, size_t bytes, int label)
{
    if (!p || !bytes)
        return;
    if (g_nblk == g_capblk) {
        g_capblk = g_capblk ? g_capblk * 2 : 1 << 16;
        g_blk = realloc(g_blk, g_capblk * sizeof(*g_blk));
    }
    g_blk[g_nblk].lo = (uintptr_t)p;
    g_blk[g_nblk].hi = (uintptr_t)p + bytes;
    g_blk[g_nblk].label = label;
    g_nblk++;
}

static void fc_walk(const tr_ck_value_t *v, int label, int depth)
{
    int32_t k, n;
    if (!v || depth > 64)
        return;
    n = v->n;
    switch (v->kind) {
    case TR_CK_KIND_STRING:
        fc_blk(v->u.str.ptr, (size_t)(v->u.str.len > 0 ? v->u.str.len : 0), label);
        break;
    case TR_CK_KIND_ARRAY:
    case TR_CK_KIND_LIST:
    case TR_CK_KIND_QUEUE:
    case TR_CK_KIND_HASHSET:
        if (n > 0 && v->u.seq.items) {
            fc_blk(v->u.seq.items, (size_t)n * sizeof(tr_ck_value_t), label);
            for (k = 0; k < n; k++)
                fc_walk(&v->u.seq.items[k], label, depth + 1);
        }
        if (v->u.seq.lengths && v->u.seq.rank > 0)
            fc_blk(v->u.seq.lengths, (size_t)v->u.seq.rank * sizeof(int32_t), label);
        break;
    case TR_CK_KIND_DICT:
        if (n > 0) {
            fc_blk(v->u.dict.keys, (size_t)n * sizeof(tr_ck_value_t), label);
            fc_blk(v->u.dict.vals, (size_t)n * sizeof(tr_ck_value_t), label);
            for (k = 0; k < n; k++) {
                fc_walk(&v->u.dict.keys[k], label, depth + 1);
                fc_walk(&v->u.dict.vals[k], label, depth + 1);
            }
        }
        break;
    case TR_CK_KIND_OBJECT:
        if (n > 0) {
            fc_blk(v->u.object.fields, (size_t)n * sizeof(tr_ck_value_t), label);
            fc_blk(v->u.object.names, (size_t)n * sizeof(char *), label);
            for (k = 0; k < n; k++)
                fc_walk(&v->u.object.fields[k], label, depth + 1);
        }
        break;
    case TR_CK_KIND_NULLABLE:
        if (v->u.inner) {
            fc_blk(v->u.inner, sizeof(tr_ck_value_t), label);
            fc_walk(v->u.inner, label, depth + 1);
        }
        break;
    default:
        break;
    }
}

/* Mark the arena words of [p, p + bytes) as changed (g_wr_changed). */
static void fc_mark(const void *p, size_t bytes)
{
    uintptr_t a = (uintptr_t)p & ~(uintptr_t)7, b = ((uintptr_t)p + bytes + 7) & ~(uintptr_t)7, w;
    uintptr_t wlo = (uintptr_t)g_wr_lo, whi = wlo + g_wr_pages * 4096;
    if (!p || !bytes)
        return;
    for (w = a; w < b; w += 8)
        if (w >= wlo && w < whi)
            g_wr_changed[(w - wlo) / 8] = 1;
}

static size_t fc_count_changed(void)
{
    size_t k, n = 0;
    for (k = 0; k < g_wr_pages * 512; k++)
        n += g_wr_changed[k] != 0;
    return n;
}

/* fc_walk's traversal, marking every allocation under v (fc_mark). */
static void fc_mark_walk(const tr_ck_value_t *v, int depth)
{
    int32_t k, n;
    if (!v || depth > 64)
        return;
    n = v->n;
    switch (v->kind) {
    case TR_CK_KIND_STRING:
        /* String bytes are never written in place (a new string is a new
         * pointer, in the value already marked). */
        break;
    case TR_CK_KIND_ARRAY:
    case TR_CK_KIND_LIST:
    case TR_CK_KIND_QUEUE:
    case TR_CK_KIND_HASHSET:
        if (n > 0 && v->u.seq.items) {
            fc_mark(v->u.seq.items, (size_t)n * sizeof(tr_ck_value_t));
            for (k = 0; k < n; k++)
                fc_mark_walk(&v->u.seq.items[k], depth + 1);
        }
        if (v->u.seq.lengths && v->u.seq.rank > 0)
            fc_mark(v->u.seq.lengths, (size_t)v->u.seq.rank * sizeof(int32_t));
        break;
    case TR_CK_KIND_DICT:
        if (n > 0) {
            fc_mark(v->u.dict.keys, (size_t)n * sizeof(tr_ck_value_t));
            fc_mark(v->u.dict.vals, (size_t)n * sizeof(tr_ck_value_t));
            for (k = 0; k < n; k++) {
                fc_mark_walk(&v->u.dict.keys[k], depth + 1);
                fc_mark_walk(&v->u.dict.vals[k], depth + 1);
            }
        }
        break;
    case TR_CK_KIND_OBJECT:
        if (n > 0) {
            fc_mark(v->u.object.fields, (size_t)n * sizeof(tr_ck_value_t));
            for (k = 0; k < n; k++)
                fc_mark_walk(&v->u.object.fields[k], depth + 1);
        }
        break;
    case TR_CK_KIND_NULLABLE:
        if (v->u.inner) {
            fc_mark(v->u.inner, sizeof(tr_ck_value_t));
            fc_mark_walk(v->u.inner, depth + 1);
        }
        break;
    default:
        break;
    }
}

static int fc_label(const char *fmt, const char *a)
{
    snprintf(g_labels[g_nlabels], sizeof(g_labels[0]), fmt, a);
    return g_nlabels < 4095 ? g_nlabels++ : g_nlabels;
}

static int fc_blk_cmp(const void *a, const void *b)
{
    const fc_block_t *x = a, *y = b;
    return x->lo < y->lo ? -1 : x->lo > y->lo;
}

static void fc_build_blocks(void)
{
    int s, i, l;
    const tr_tick_checkpoint_t *ck = &g_fc_ck;
    if (g_nblk)
        return;
    for (s = 0; s < TR_TICK_BIN_SECTION_COUNT; s++) {
        const tr_ck_section_t *sec = &ck->bin_section[s];
        char tag[16];
        snprintf(tag, sizeof(tag), "s%d fields", s);
        fc_blk(sec->fields, (size_t)sec->field_count * sizeof(tr_ck_field_t), fc_label("%s", tag));
        for (i = 0; i < sec->field_count; i++) {
            char nm[80];
            snprintf(nm, sizeof(nm), "s%d %.60s", s, sec->fields[i].name ? sec->fields[i].name : "?");
            l = fc_label("%s", nm);
            fc_walk(&sec->fields[i].value, l, 0);
            fc_blk(sec->fields[i].bytes, sec->fields[i].size, fc_label("%s (packed bytes)", nm));
        }
        fc_blk(sec->bytes, sec->size, fc_label("%s packed bytes", tag));
    }
#define FC_POOL(m, name) do { \
        l = fc_label("%s", name); \
        if (ck->m.objects) { \
            fc_blk(ck->m.objects, (size_t)ck->m.count * sizeof(tr_ck_value_t), l); \
            for (i = 0; i < ck->m.count; i++) \
                fc_walk(&ck->m.objects[i], l, 0); \
        } \
    } while (0)
    FC_POOL(players, "pool players");
    FC_POOL(npcs, "pool npcs");
    FC_POOL(projectiles, "pool projectiles");
    FC_POOL(items, "pool items");
#undef FC_POOL
    qsort(g_blk, g_nblk, sizeof(*g_blk), fc_blk_cmp);
}

/* The tree blocks each env keeps its own copy of when the tree is shared
 * (full_gpu): the blocks holding a word the tick changes, closed upward:
 * a block holding a pointer into a private block (or to the env's own
 * checkpoint struct or sim) is private, so every shared block points only
 * into shared blocks and one relocated shared copy serves every env.
 * Blocks are the tree's allocations (fc_build_blocks), overlapping ones
 * merged. changed: one byte per arena word from g_wr_lo. Returns sorted
 * [lo, hi) arena offset pairs. */
static int fc_i64_cmp(const void *a, const void *b)
{
    int64_t x = *(const int64_t *)a, y = *(const int64_t *)b;
    return x < y ? -1 : x > y;
}

static int64_t *fc_private_blocks(const uint8_t *changed, size_t *n_out)
{
    uintptr_t lo = (uintptr_t)g_fc_arena.base, wlo = (uintptr_t)g_wr_lo;
    size_t used = g_fc_arena.used, k, nb = 0, nw = used / 8;
    int64_t *iv;
    uint8_t *P;
    int32_t *blk_of_word = NULL;
    int rounds = 0, changed_any = 1;
    long orphan = 0, orphan_ptr = 0;
    fc_build_blocks();
    iv = malloc(sizeof(int64_t) * 2 * (g_nblk + 1));
    for (k = 0; k < g_nblk; k++) {
        int64_t a = (int64_t)g_blk[k].lo - (int64_t)lo, b = (int64_t)g_blk[k].hi - (int64_t)lo;
        if (b <= 0 || a >= (int64_t)used)
            continue;
        a = a < 0 ? 0 : a & ~(int64_t)7;
        b = b > (int64_t)used ? (int64_t)used : (b + 7) & ~(int64_t)7;
        if (nb && a < iv[2 * nb - 1]) {
            if (b > iv[2 * nb - 1])
                iv[2 * nb - 1] = b;
            continue;
        }
        iv[2 * nb] = a;
        iv[2 * nb + 1] = b;
        nb++;
    }
    {
        /* Changed words outside every tree block (the checkpoint's pool
         * arrays, reached from the checkpoint struct): the segment between
         * the nearest boundaries around the word, a boundary being any
         * address something points to (the arena, the checkpoint struct,
         * the sim) or a tree block edge. */
        size_t nbd = 0, cap = 1 << 20, q, w0 = (wlo - lo) / 8;
        int64_t *bd = malloc(sizeof(int64_t) * cap);
        int64_t *add = NULL;
        size_t nadd = 0, capadd = 0;
#define FC_BD(x) do { if (nbd == cap) { cap *= 2; bd = realloc(bd, sizeof(int64_t) * cap); } bd[nbd++] = (x); } while (0)
#define FC_SCAN(base_, bytes_) do { size_t z_; for (z_ = 0; z_ + 8 <= (bytes_); z_ += 8) { uint64_t v_; \
            memcpy(&v_, (const uint8_t *)(base_) + z_, 8); \
            if (v_ >= lo && v_ < lo + used) FC_BD((int64_t)((v_ - lo) & ~(uint64_t)7)); } } while (0)
        FC_SCAN(lo, used);
        FC_SCAN(&g_fc_ck, sizeof(g_fc_ck));
        FC_SCAN(g_fc_sim, sizeof(*g_fc_sim));
        for (q = 0; q < nb; q++) {
            FC_BD(iv[2 * q]);
            FC_BD(iv[2 * q + 1]);
        }
        FC_BD(0);
        FC_BD((int64_t)used);
#undef FC_SCAN
#undef FC_BD
        qsort(bd, nbd, sizeof(int64_t), fc_i64_cmp);
        for (q = 0; q < g_wr_pages * 512; q++) {
            int64_t off = (int64_t)(w0 + q) * 8, a, b;
            size_t lo_i = 0, hi_i = nbd;
            int inside = 0;
            if (!changed[q] || off >= (int64_t)used)
                continue;
            /* inside a tree block already? */
            {
                size_t x = 0, y = nb;
                while (x < y) {
                    size_t m = (x + y) / 2;
                    if (iv[2 * m + 1] <= off)
                        x = m + 1;
                    else
                        y = m;
                }
                inside = x < nb && iv[2 * x] <= off;
            }
            if (inside || (nadd && add[2 * nadd - 2] <= off && off < add[2 * nadd - 1]))
                continue;
            while (lo_i < hi_i) { /* first boundary > off */
                size_t m = (lo_i + hi_i) / 2;
                if (bd[m] <= off)
                    lo_i = m + 1;
                else
                    hi_i = m;
            }
            a = bd[lo_i - 1];
            b = bd[lo_i];
            if (nadd == capadd) {
                capadd = capadd ? capadd * 2 : 256;
                add = realloc(add, sizeof(int64_t) * 2 * capadd);
            }
            add[2 * nadd] = a;
            add[2 * nadd + 1] = b;
            nadd++;
        }
        free(bd);
        if (nadd) {
            /* merge the segments into the block list (sorted, disjoint) */
            int64_t *m2 = malloc(sizeof(int64_t) * 2 * (nb + nadd));
            size_t i1 = 0, i2 = 0, n2 = 0;
            size_t segbytes = 0;
            for (q = 0; q < nadd; q++)
                segbytes += (size_t)(add[2 * q + 1] - add[2 * q]);
            while (i1 < nb || i2 < nadd) {
                const int64_t *src = (i2 >= nadd || (i1 < nb && iv[2 * i1] < add[2 * i2])) ? &iv[2 * i1++] : &add[2 * i2++];
                if (n2 && src[0] < m2[2 * n2 - 1]) {
                    if (src[1] > m2[2 * n2 - 1])
                        m2[2 * n2 - 1] = src[1];
                    continue;
                }
                m2[2 * n2] = src[0];
                m2[2 * n2 + 1] = src[1];
                n2++;
            }
            printf("export: %zu segments outside tree blocks hold changed words (%zu KB)\n", nadd, segbytes >> 10);
            free(iv);
            iv = m2;
            nb = n2;
        }
        free(add);
    }
    P = calloc(nb, 1);
    blk_of_word = malloc(sizeof(int32_t) * nw);
    for (k = 0; k < nw; k++)
        blk_of_word[k] = -1;
    for (k = 0; k < nb; k++) {
        size_t w;
        for (w = (size_t)iv[2 * k] / 8; w < (size_t)iv[2 * k + 1] / 8; w++)
            blk_of_word[w] = (int32_t)k;
    }
    for (k = 0; k < g_wr_pages * 512; k++)
        if (changed[k]) {
            size_t w = (wlo - lo) / 8 + k;
            if (w < nw && blk_of_word[w] >= 0)
                P[blk_of_word[w]] = 1;
            else {
                if (getenv("FC_ORPHANS") && orphan < 40) {
                    /* the nearest known block below, by label */
                    uintptr_t addr = lo + w * 8;
                    size_t q, best = (size_t)-1;
                    for (q = 0; q < g_nblk; q++)
                        if (g_blk[q].hi <= addr && (best == (size_t)-1 || g_blk[q].hi > g_blk[best].hi))
                            best = q;
                    printf("orphan word at arena+%zu: %zu bytes past the end of a '%s' block\n", w * 8,
                           best == (size_t)-1 ? 0 : (size_t)(addr - g_blk[best].hi),
                           best == (size_t)-1 ? "?" : g_labels[g_blk[best].label]);
                }
                orphan++;
            }
        }
    while (changed_any) {
        changed_any = 0;
        rounds++;
        for (k = 0; k < nw; k++) {
            uint64_t v;
            int32_t b = blk_of_word[k];
            if (b >= 0 && P[b])
                continue;
            memcpy(&v, (const uint8_t *)lo + k * 8, 8);
            if ((v >= lo && v < lo + used && blk_of_word[(v - lo) / 8] >= 0 && P[blk_of_word[(v - lo) / 8]])
                || (v >= (uintptr_t)&g_fc_ck && v < (uintptr_t)&g_fc_ck + sizeof(g_fc_ck))
                || (v >= (uintptr_t)g_fc_sim && v < (uintptr_t)g_fc_sim + sizeof(*g_fc_sim))) {
                if (b < 0) {
                    orphan_ptr++;
                    continue;
                }
                P[b] = 1;
                changed_any = 1;
            }
        }
        if (orphan_ptr)
            break;
    }
    {
        size_t n = 0, bytes = 0, q = 0;
        int64_t *out = malloc(sizeof(int64_t) * 2 * (nb + 1));
        for (k = 0; k < nb; k++)
            if (P[k]) {
                out[2 * q] = iv[2 * k];
                out[2 * q + 1] = iv[2 * k + 1];
                q++;
                n++;
                bytes += (size_t)(iv[2 * k + 1] - iv[2 * k]);
            }
        printf("export: private tree blocks %zu of %zu (%zu KB), closure %d rounds; changed words outside blocks %ld, "
               "pointers to private from outside blocks %ld\n", n, nb, bytes >> 10, rounds, orphan, orphan_ptr);
        free(P);
        free(iv);
        free(blk_of_word);
        *n_out = q;
        return orphan || orphan_ptr ? (free(out), (int64_t *)NULL) : out;
    }
}

static void fc_attrib(const uint8_t *hit, uintptr_t lo, size_t pages)
{
    int l;
    size_t k, j;
    long pages_of[4096];
    fc_build_blocks();
    memset(pages_of, 0, sizeof(pages_of));
    {
        long unattributed = 0;
        size_t b0 = 0;
        for (k = 0; k < pages; k++) {
            uintptr_t plo = lo + k * 4096, phi = plo + 4096;
            int found = 0;
            if (!hit[k])
                continue;
            while (b0 < g_nblk && g_blk[b0].hi <= plo && b0 + 1 < g_nblk && g_blk[b0 + 1].lo <= plo)
                b0++;
            {
                static int seen_at[4096];
                static long stamp;
                stamp++;
                for (j = b0 > 64 ? b0 - 64 : 0; j < g_nblk && g_blk[j].lo < phi; j++)
                    if (g_blk[j].hi > plo) {
                        if (seen_at[g_blk[j].label] != stamp) {
                            seen_at[g_blk[j].label] = (int)stamp;
                            pages_of[g_blk[j].label]++;
                        }
                        found = 1;
                    }
            }
            unattributed += !found;
        }
        printf("touched pages by tree path (a page may count for several):\n");
        for (;;) {
            int best = -1;
            for (l = 0; l < g_nlabels; l++)
                if (pages_of[l] > 0 && (best < 0 || pages_of[l] > pages_of[best]))
                    best = l;
            if (best < 0)
                break;
            printf("  %7ld pages %7.2f MB  %s\n", pages_of[best], pages_of[best] * 4096.0 / (1 << 20), g_labels[best]);
            pages_of[best] = 0;
        }
        printf("  %7ld pages not under any tree block\n", unattributed);
    }
}

/* full_cpu hot SCENARIO TICKS ENVS: the working set of the tick. The sim
 * struct, the five tile arrays, the side pools and the tree arena start
 * with no access; the first touch of a 4 KB page faults and is recorded as
 * a read (then the page is read-only), a write fault upgrades it to
 * written. After every tick all pages go back to no access, so the counts
 * are per tick as well as over the run. */
#define FH_MAXR 80
typedef struct {
    const char *name;
    const uint8_t *base; /* the array itself (lo is its first whole page) */
    uint8_t *lo;
    size_t pages;
    uint8_t *now;    /* this tick: 0, 1 read, 2 written */
    uint8_t *ever;   /* over the run, max of now */
    double sum_r, sum_w;
    size_t max_r, max_w;
} fh_region_t;
static fh_region_t g_fh[FH_MAXR];
static int g_nfh;
/* First touches per (code address, region group 0 sim, 1 tiles, 2 other). */
#define FH_NPC 8192
static struct { uintptr_t pc; int grp; long n; } g_fh_pc[FH_NPC];
#include <execinfo.h>
#include <ucontext.h>
#ifdef REG_RIP
#define FH_RIP(u) ((u)->uc_mcontext.gregs[REG_RIP])
#else
#define FH_RIP(u) ((u)->uc_mcontext.__gregs[16]) /* REG_RIP without _GNU_SOURCE */
#endif
#define FH_EFL(u) ((u)->uc_mcontext.__gregs[17]) /* REG_EFL */

static void fh_tally(uintptr_t pc, int grp)
{
    size_t h = (pc * 0x9e3779b97f4a7c15ull + (size_t)grp) >> 51, k;
    for (k = 0; k < FH_NPC; k++) {
        size_t j = (h + k) % FH_NPC;
        if (g_fh_pc[j].n == 0) {
            g_fh_pc[j].pc = pc;
            g_fh_pc[j].grp = grp;
        }
        if (g_fh_pc[j].pc == pc && g_fh_pc[j].grp == grp) {
            g_fh_pc[j].n++;
            return;
        }
    }
}

/* FC_HOT_EXACT=1: every access to a tile array is recorded at tile grain
 * (fault, unprotect, single-step, protect again). */
static int g_fh_exact;
static uint8_t *g_fh_tile_now, *g_fh_tile_ever; /* bit 1 read, bit 2 written */
static size_t g_fh_ntiles;
static uint32_t *g_fh_list;
static double g_fh_tsum[3];
static size_t g_fh_tmax[3];
static size_t g_fh_nlist, g_fh_caplist;
static uint8_t *g_fh_pend[4];
static int g_fh_npend;
static const size_t g_fh_el[6] = {0, 2, 2, 2, 1, 8};

static void fh_add(const char *name, const void *p, size_t bytes)
{
    uintptr_t lo = ((uintptr_t)p + 4095) & ~(uintptr_t)4095;
    uintptr_t hi = ((uintptr_t)p + bytes) & ~(uintptr_t)4095;
    fh_region_t *r;
    if (hi <= lo || g_nfh == FH_MAXR)
        return;
    r = &g_fh[g_nfh++];
    memset(r, 0, sizeof(*r));
    r->name = name;
    r->base = p;
    r->lo = (uint8_t *)lo;
    r->pages = (hi - lo) / 4096;
    r->now = calloc(r->pages, 1);
    r->ever = calloc(r->pages, 1);
}

static void fh_fault(int sig, siginfo_t *si, void *ctx)
{
    uintptr_t a = (uintptr_t)si->si_addr;
    int i;
    for (i = 0; i < g_nfh; i++) {
        fh_region_t *r = &g_fh[i];
        if (a >= (uintptr_t)r->lo && a < (uintptr_t)r->lo + r->pages * 4096) {
            size_t pg = (a - (uintptr_t)r->lo) / 4096;
            uintptr_t pc = (uintptr_t)((ucontext_t *)ctx)->uc_mcontext.__gregs[16];
            if (pc < (uintptr_t)&__executable_start || pc >= (uintptr_t)&etext) {
                /* In libc (memcpy, memset): the first caller in the binary. */
                void *bt[8];
                int nb = backtrace(bt, 8), q;
                for (q = 1; q < nb; q++)
                    if ((uintptr_t)bt[q] >= (uintptr_t)&__executable_start && (uintptr_t)bt[q] < (uintptr_t)&etext) {
                        pc = (uintptr_t)bt[q] - 1;
                        break;
                    }
            }
            fh_tally(pc, i == 0 ? 0 : i <= 5 ? 1 : 2);
            if (g_fh_exact && i >= 1 && i <= 5) {
                /* The array start is the region start rounded down: the
                 * arrays are page aligned (mmap). */
                size_t tile = (a - (uintptr_t)r->base) / g_fh_el[i];
                int wr = (((ucontext_t *)ctx)->uc_mcontext.__gregs[19] & 2) != 0; /* REG_ERR bit 1: write */
                if (tile < g_fh_ntiles) {
                    if (!g_fh_tile_now[tile] && g_fh_nlist < g_fh_caplist)
                        g_fh_list[g_fh_nlist++] = (uint32_t)tile;
                    g_fh_tile_now[tile] |= wr ? 3 : 1;
                }
                r->now[pg] = r->now[pg] == 2 || wr ? 2 : 1;
                mprotect(r->lo + pg * 4096, 4096, PROT_READ | PROT_WRITE);
                if (g_fh_npend < 4)
                    g_fh_pend[g_fh_npend++] = r->lo + pg * 4096;
                FH_EFL((ucontext_t *)ctx) |= 0x100; /* trap flag: step one instruction */
                return;
            }
            if (r->now[pg] == 0) {
                r->now[pg] = 1;
                mprotect(r->lo + pg * 4096, 4096, PROT_READ);
            } else {
                r->now[pg] = 2;
                mprotect(r->lo + pg * 4096, 4096, PROT_READ | PROT_WRITE);
            }
            return;
        }
    }
    signal(sig, SIG_DFL);
    raise(sig);
}

static void fh_trap(int sig, siginfo_t *si, void *ctx)
{
    int k;
    (void)sig;
    (void)si;
    for (k = 0; k < g_fh_npend; k++)
        mprotect(g_fh_pend[k], 4096, PROT_NONE);
    g_fh_npend = 0;
    FH_EFL((ucontext_t *)ctx) &= ~0x100;
}

static void fh_protect(void)
{
    int i;
    for (i = 0; i < g_nfh; i++)
        mprotect(g_fh[i].lo, g_fh[i].pages * 4096, PROT_NONE);
}

static void fh_unprotect(void)
{
    int i;
    for (i = 0; i < g_nfh; i++)
        mprotect(g_fh[i].lo, g_fh[i].pages * 4096, PROT_READ | PROT_WRITE);
}

/* Sim members for attribution of sim pages. */
#define FH_M(m) {#m, offsetof(tr_tick_sim_t, m), sizeof(((tr_tick_sim_t *)0)->m)}
static const struct { const char *name; size_t off, size; } g_fh_members[] = {
    FH_M(world), FH_M(players), FH_M(npcs), FH_M(projectiles), FH_M(items), FH_M(gores),
    FH_M(main_draws), FH_M(gen_draws), FH_M(str_buf), FH_M(bestiary), FH_M(chest), FH_M(sign),
    FH_M(light), FH_M(dust_custom), FH_M(dust), FH_M(liquid_state), FH_M(client), FH_M(scene_cache),
    FH_M(skies), FH_M(waterfall), FH_M(pack_fp_player), FH_M(pack_fp_npc), FH_M(pack_fp_proj),
    FH_M(pack_fp_item), FH_M(mount_drill), FH_M(player_damage), FH_M(player_knockback),
};
#undef FH_M

static int fc_hot(int32_t ticks, int32_t envs)
{
    const tr_world_t *w = &g_fc_ck.world;
    size_t n = (size_t)w->width * (size_t)w->height;
    struct sigaction sa;
    int32_t e, i;
    size_t k;
    long total_ticks = 0;
    int px_min = 1 << 30, px_max = -1, py_min = 1 << 30, py_max = -1;

    fh_add("sim", g_fc_sim, sizeof(*g_fc_sim));
    fh_add("tile_type", w->tile_type, n * sizeof(*w->tile_type));
    fh_add("wall_type", w->wall_type, n * sizeof(*w->wall_type));
    fh_add("liquid", w->liquid, n * sizeof(*w->liquid));
    fh_add("visibility", w->visibility, n * sizeof(*w->visibility));
    fh_add("state", w->state, n * sizeof(*w->state));
    for (i = 0; i < TR_TICK_SIM_POOL_IDS; i++)
        if (g_fc_sim->pool_ptr[i] && g_fc_sim->pool_size[i] >= 4096) {
            static char nm[64][16];
            snprintf(nm[i], sizeof(nm[i]), "pool %d", i);
            fh_add(nm[i], g_fc_sim->pool_ptr[i], g_fc_sim->pool_size[i]);
        }
    fh_add("tree arena", g_fc_arena.base, g_fc_arena.used);
    memset(&sa, 0, sizeof(sa));
    sa.sa_sigaction = fh_fault;
    sa.sa_flags = SA_SIGINFO;
    sigaction(SIGSEGV, &sa, NULL);
    g_fh_exact = getenv("FC_HOT_EXACT") != NULL;
    if (g_fh_exact) {
        sa.sa_sigaction = fh_trap;
        sigaction(SIGTRAP, &sa, NULL);
        g_fh_ntiles = n;
        g_fh_tile_now = calloc(n, 1);
        g_fh_tile_ever = calloc(n, 1);
        g_fh_caplist = 1u << 24;
        g_fh_list = malloc(g_fh_caplist * sizeof(uint32_t));
    }
    for (e = 0; e < envs; e++) {
        pid_t c = fork();
        if (c == 0) {
            int32_t t;
            memset(g_fh_pc, 0, sizeof(g_fh_pc));
            memset(g_fh_tsum, 0, sizeof(g_fh_tsum));
            memset(g_fh_tmax, 0, sizeof(g_fh_tmax));
            for (i = 0; i < g_nfh; i++) {
                g_fh[i].sum_r = g_fh[i].sum_w = 0;
                g_fh[i].max_r = g_fh[i].max_w = 0;
            }
            tr_rng_stream_seed(&g_fc_sim->main_rand, 1000 + e);
            g_fc_sim->main_rand.verify = 0;
            g_fc_sim->main_rand.calls = NULL;
            for (t = 0; t < ticks; t++) {
                int rc;
                fh_protect();
                rc = fc_tick(g_fc_sim, e, t);
                fh_unprotect();
                if (g_fh_exact) {
                    /* Tiles and 16x16 chunks this tick. */
                    static uint8_t *ch;
                    size_t q, nt = 0, nw = 0, nc = 0;
                    int H = w->height, cw = (w->width + 15) / 16, chh = (H + 15) / 16;
                    if (!ch)
                        ch = calloc((size_t)cw * chh, 1);
                    for (q = 0; q < g_fh_nlist; q++) {
                        uint32_t id = g_fh_list[q];
                        size_t c = (size_t)(id / H / 16) * chh + (id % H) / 16;
                        nt++;
                        nw += (g_fh_tile_now[id] & 2) != 0;
                        if (!ch[c]) {
                            ch[c] = 1;
                            nc++;
                        }
                        g_fh_tile_ever[id] |= g_fh_tile_now[id];
                    }
                    for (q = 0; q < g_fh_nlist; q++) {
                        uint32_t id = g_fh_list[q];
                        g_fh_tile_now[id] = 0;
                        ch[(size_t)(id / H / 16) * chh + (id % H) / 16] = 0;
                    }
                    g_fh_nlist = 0;
                    g_fh_tsum[0] += nt;
                    g_fh_tsum[1] += nw;
                    g_fh_tsum[2] += nc;
                    if (nt > g_fh_tmax[0]) g_fh_tmax[0] = nt;
                    if (nw > g_fh_tmax[1]) g_fh_tmax[1] = nw;
                    if (nc > g_fh_tmax[2]) g_fh_tmax[2] = nc;
                }
                for (i = 0; i < g_nfh; i++) {
                    fh_region_t *r = &g_fh[i];
                    size_t nr = 0, nw = 0;
                    for (k = 0; k < r->pages; k++) {
                        nr += r->now[k] != 0;
                        nw += r->now[k] == 2;
                        if (r->now[k] > r->ever[k])
                            r->ever[k] = r->now[k];
                        r->now[k] = 0;
                    }
                    r->sum_r += (double)nr;
                    r->sum_w += (double)nw;
                    if (nr > r->max_r)
                        r->max_r = nr;
                    if (nw > r->max_w)
                        r->max_w = nw;
                }
                {
                    /* Player tile position, for where the hot tiles sit. */
                    int px = (int)(g_fc_sim->players[0].position.x / 16.0f);
                    int py = (int)(g_fc_sim->players[0].position.y / 16.0f);
                    if (px < px_min) px_min = px;
                    if (px > px_max) px_max = px;
                    if (py < py_min) py_min = py;
                    if (py > py_max) py_max = py;
                }
                if (rc)
                    break;
            }
            {
                char path[64];
                FILE *f;
                snprintf(path, sizeof(path), "/dev/shm/fc_hot_%d", (int)getpid());
                f = fopen(path, "wb");
                fwrite(&t, sizeof(t), 1, f);
                fwrite(&px_min, sizeof(int), 1, f);
                fwrite(&px_max, sizeof(int), 1, f);
                fwrite(&py_min, sizeof(int), 1, f);
                fwrite(&py_max, sizeof(int), 1, f);
                for (i = 0; i < g_nfh; i++) {
                    fwrite(&g_fh[i].sum_r, sizeof(double), 2, f);
                    fwrite(&g_fh[i].max_r, sizeof(size_t), 2, f);
                    fwrite(g_fh[i].ever, 1, g_fh[i].pages, f);
                }
                fwrite(g_fh_pc, sizeof(g_fh_pc), 1, f);
                if (g_fh_exact) {
                    fwrite(g_fh_tsum, sizeof(g_fh_tsum), 1, f);
                    fwrite(g_fh_tmax, sizeof(g_fh_tmax), 1, f);
                    fwrite(g_fh_tile_ever, 1, n, f);
                }
                fclose(f);
            }
            _exit(0);
        }
        waitpid(c, NULL, 0);
        {
            char path[64];
            FILE *f;
            int32_t t;
            int b[4];
            snprintf(path, sizeof(path), "/dev/shm/fc_hot_%d", (int)c);
            f = fopen(path, "rb");
            if (!f || fread(&t, sizeof(t), 1, f) != 1 || fread(b, sizeof(int), 4, f) != 4) {
                fprintf(stderr, "env %d: no result\n", e);
                return 1;
            }
            total_ticks += t;
            if (b[0] < px_min) px_min = b[0];
            if (b[1] > px_max) px_max = b[1];
            if (b[2] < py_min) py_min = b[2];
            if (b[3] > py_max) py_max = b[3];
            for (i = 0; i < g_nfh; i++) {
                fh_region_t *r = &g_fh[i];
                double s2[2];
                size_t m2[2];
                uint8_t *ev = malloc(r->pages);
                if (fread(s2, sizeof(double), 2, f) != 2 || fread(m2, sizeof(size_t), 2, f) != 2
                    || fread(ev, 1, r->pages, f) != r->pages)
                    return 1;
                r->sum_r += s2[0];
                r->sum_w += s2[1];
                if (m2[0] > r->max_r) r->max_r = m2[0];
                if (m2[1] > r->max_w) r->max_w = m2[1];
                for (k = 0; k < r->pages; k++)
                    if (ev[k] > r->ever[k])
                        r->ever[k] = ev[k];
                free(ev);
            }
            {
                static __typeof__(g_fh_pc) tmp;
                size_t j;
                if (fread(tmp, sizeof(tmp), 1, f) == 1)
                    for (j = 0; j < FH_NPC; j++)
                        if (tmp[j].n) {
                            long m = tmp[j].n;
                            while (m--)
                                fh_tally(tmp[j].pc, tmp[j].grp);
                        }
            }
            if (g_fh_exact) {
                double ts[3];
                size_t tm[3], q;
                uint8_t *ev = malloc(n);
                if (fread(ts, sizeof(ts), 1, f) == 1 && fread(tm, sizeof(tm), 1, f) == 1 && fread(ev, 1, n, f) == n) {
                    for (q = 0; q < 3; q++) {
                        g_fh_tsum[q] += ts[q];
                        if (tm[q] > g_fh_tmax[q]) g_fh_tmax[q] = tm[q];
                    }
                    for (q = 0; q < n; q++)
                        g_fh_tile_ever[q] |= ev[q];
                }
                free(ev);
            }
            fclose(f);
            unlink(path);
        }
    }
    printf("%d envs, %ld ticks; player tiles x %d..%d, y %d..%d; world %dx%d\n", envs, total_ticks,
           px_min, px_max, py_min, py_max, w->width, w->height);
    printf("%-12s %9s | %10s %10s %8s %8s | %10s %10s\n", "region", "MB", "rd/tick KB", "wr/tick KB",
           "max rd", "max wr", "run rd MB", "run wr MB");
    {
        double tot = 0, tr = 0, tw = 0, trun = 0, twrun = 0;
        for (i = 0; i < g_nfh; i++) {
            fh_region_t *r = &g_fh[i];
            size_t er = 0, ew = 0;
            for (k = 0; k < r->pages; k++) {
                er += r->ever[k] != 0;
                ew += r->ever[k] == 2;
            }
            printf("%-12s %9.1f | %10.1f %10.1f %8zu %8zu | %10.2f %10.2f\n", r->name,
                   r->pages * 4096.0 / (1 << 20), r->sum_r * 4.0 / total_ticks, r->sum_w * 4.0 / total_ticks,
                   r->max_r, r->max_w, er * 4096.0 / (1 << 20), ew * 4096.0 / (1 << 20));
            tot += r->pages * 4096.0 / (1 << 20);
            tr += r->sum_r * 4.0 / total_ticks;
            tw += r->sum_w * 4.0 / total_ticks;
            trun += er * 4096.0 / (1 << 20);
            twrun += ew * 4096.0 / (1 << 20);
        }
        printf("%-12s %9.1f | %10.1f %10.1f %8s %8s | %10.2f %10.2f\n", "total", tot, tr, tw, "", "", trun, twrun);
        printf("(pages are 4 KB; rd counts any touch, wr the written subset; max in pages per tick)\n");
    }
    if (g_fh_exact) {
        size_t q, er = 0, ew = 0, cr = 0, cwn = 0, near = 0;
        int H = w->height, cw = (w->width + 15) / 16, chh = (H + 15) / 16;
        uint8_t *ch = calloc((size_t)cw * chh, 1);
        int pcx = (px_min + px_max) / 2, pcy = (py_min + py_max) / 2;
        for (q = 0; q < n; q++)
            if (g_fh_tile_ever[q]) {
                size_t c = (size_t)(q / H / 16) * chh + (q % H) / 16;
                int x = (int)(q / H), y = (int)(q % H);
                er++;
                ew += (g_fh_tile_ever[q] & 2) != 0;
                ch[c] |= g_fh_tile_ever[q];
                near += abs(x - pcx) <= 100 && abs(y - pcy) <= 60;
            }
        for (q = 0; q < (size_t)cw * chh; q++) {
            cr += ch[q] != 0;
            cwn += (ch[q] & 2) != 0;
        }
        printf("tiles (exact): per tick %.0f touched, %.0f written, %.0f 16x16 chunks (max %zu, %zu, %zu)\n",
               g_fh_tsum[0] / total_ticks, g_fh_tsum[1] / total_ticks, g_fh_tsum[2] / total_ticks,
               g_fh_tmax[0], g_fh_tmax[1], g_fh_tmax[2]);
        printf("tiles (exact): over the run %zu touched (%.3f%% of %zu), %zu written; %zu of %zu chunks touched, %zu written; "
               "%zu touched tiles within 100x60 of the player\n",
               er, 100.0 * er / n, n, ew, cr, (size_t)cw * chh, cwn, near);
        free(ch);
    }
    {
        /* Page first-touches per code address, for addr2line (FC_HOT_PC). */
        FILE *pf = getenv("FC_HOT_PC") ? fopen(getenv("FC_HOT_PC"), "w") : NULL;
        size_t j;
        for (j = 0; pf && j < FH_NPC; j++)
            if (g_fh_pc[j].n)
                fprintf(pf, "%d %ld %#lx\n", g_fh_pc[j].grp, g_fh_pc[j].n,
                        (unsigned long)(g_fh_pc[j].pc - (uintptr_t)&__executable_start));
        if (pf)
            fclose(pf);
    }
    {
        /* Tile columns any array touched over the run. */
        uint8_t *col = calloc((size_t)w->width, 1);
        int ncol = 0, xlo = 1 << 30, xhi = -1, r;
        size_t blk_tiles = 0;
        for (r = 1; r <= 5; r++) {
            fh_region_t *g = &g_fh[r];
            size_t el = r == 1 || r == 2 ? 2 : r == 3 ? 2 : r == 4 ? 1 : 8;
            for (k = 0; k < g->pages; k++)
                if (g->ever[k]) {
                    size_t t0 = ((uintptr_t)g->lo + k * 4096 - (uintptr_t)(r == 1 ? (void *)w->tile_type
                                 : r == 2 ? (void *)w->wall_type : r == 3 ? (void *)w->liquid
                                 : r == 4 ? (void *)w->visibility : (void *)w->state)) / el;
                    size_t t1 = t0 + 4096 / el, t;
                    for (t = t0; t < t1 && t < n; t += (size_t)w->height)
                        col[t / (size_t)w->height] = 1;
                    if (t1 - 1 < n)
                        col[(t1 - 1) / (size_t)w->height] = 1;
                }
        }
        for (k = 0; k < (size_t)w->width; k++)
            if (col[k]) {
                ncol++;
                if ((int)k < xlo) xlo = (int)k;
                if ((int)k > xhi) xhi = (int)k;
            }
        (void)blk_tiles;
        printf("tile columns touched over the run: %d of %d (x %d..%d)\n", ncol, w->width, xlo, xhi);
        {
            /* State array (8 B per tile, 512 tiles per page): touched tile
             * runs per column, the finest view of hot tiles. */
            fh_region_t *g = &g_fh[5];
            size_t tiles = 0;
            for (k = 0; k < g->pages; k++)
                tiles += g->ever[k] ? 512 : 0;
            printf("state pages touched over the run: %zu tiles (%.2f%% of the world)\n", tiles,
                   100.0 * tiles / n);
        }
        free(col);
    }
    {
        /* Sim pages written, by 2 MB granule of the sim (offsets from its
         * start): the granules a device copy must keep per env. */
        fh_region_t *g = &g_fh[0];
        size_t ng = (sizeof(*g_fc_sim) + (2u << 20) - 1) / (2u << 20), q;
        size_t *wr = calloc(ng, sizeof(size_t)), *rd = calloc(ng, sizeof(size_t));
        for (k = 0; k < g->pages; k++) {
            size_t off = (size_t)((uintptr_t)g->lo + k * 4096 - (uintptr_t)g_fc_sim);
            if (g->ever[k] == 2)
                wr[off >> 21]++;
            if (g->ever[k])
                rd[off >> 21]++;
        }
        printf("sim 2 MB granules (touched/written pages):");
        for (q = 0; q < ng; q++)
            printf(" %zu:%zu/%zu", q, rd[q], wr[q]);
        printf("\n");
        free(wr);
        free(rd);
    }
    {
        /* Sim pages by member. */
        fh_region_t *g = &g_fh[0];
        size_t m;
        printf("sim pages touched over the run by member (pages, of member pages):\n");
        for (m = 0; m < sizeof(g_fh_members) / sizeof(g_fh_members[0]); m++) {
            uintptr_t mlo = (uintptr_t)g_fc_sim + g_fh_members[m].off;
            uintptr_t mhi = mlo + g_fh_members[m].size;
            size_t hit = 0, all = 0;
            for (k = 0; k < g->pages; k++) {
                uintptr_t plo = (uintptr_t)g->lo + k * 4096;
                if (plo + 4096 <= mlo || plo >= mhi)
                    continue;
                all++;
                hit += g->ever[k] != 0;
            }
            if (all) {
                size_t wr = 0;
                for (k = 0; k < g->pages; k++) {
                    uintptr_t plo = (uintptr_t)g->lo + k * 4096;
                    if (plo + 4096 > mlo && plo < mhi && g->ever[k] == 2)
                        wr++;
                }
                printf("  %-18s %6zu / %6zu touched, %6zu written  (%.2f MB at %.2f MB)\n", g_fh_members[m].name, hit,
                       all, wr, g_fh_members[m].size / 1048576.0, g_fh_members[m].off / 1048576.0);
            }
        }
    }
    return 0;
}

/* full_cpu pdiff SCENARIO TICKS: the byte offsets inside player slots
 * other than 0 that the tick changes (single env, seed 1000). */
static int fc_pdiff(int32_t ticks)
{
    size_t ps = sizeof(g_fc_sim->players[0]), k, i;
    int32_t t;
    uint8_t *before = malloc(sizeof(g_fc_sim->players));
    uint8_t *hit = calloc(ps, 1);
    memcpy(before, g_fc_sim->players, sizeof(g_fc_sim->players));
    tr_rng_stream_seed(&g_fc_sim->main_rand, 1000);
    g_fc_sim->main_rand.verify = 0;
    g_fc_sim->main_rand.calls = NULL;
    for (t = 0; t < ticks; t++) {
        if (fc_tick(g_fc_sim, 0, t))
            break;
        for (i = 1; i < TR_TICK_SIM_PLAYER_CAP; i++)
            for (k = 0; k < ps; k++)
                if (((uint8_t *)g_fc_sim->players)[i * ps + k] != before[i * ps + k])
                    hit[k]++;
        memcpy(before, g_fc_sim->players, sizeof(g_fc_sim->players));
    }
    printf("player slot %zu bytes; changed offsets in slots 1..%d over %d ticks:\n", ps, TR_TICK_SIM_PLAYER_CAP - 1, t);
    for (k = 0; k < ps; k++)
        if (hit[k]) {
            size_t e = k;
            while (e + 1 < ps && hit[e + 1])
                e++;
            printf("  %zu..%zu\n", k, e);
            k = e;
        }
    return 0;
}

/* full_cpu scan SCENARIO: how the checkpoint arena's 8-byte words point
 * (into the arena, the binary's data, the heap, nowhere). */
static int fc_scan(void)
{
    const uint8_t *b = g_fc_arena.base;
    size_t used = g_fc_arena.used, k;
    size_t in_arena = 0, in_bin = 0, in_heap = 0, in_world = 0, words = used / 8;
    uintptr_t lo = (uintptr_t)b, hi = lo + used;
    uintptr_t blo = (uintptr_t)&__executable_start, bhi = (uintptr_t)&end;
    const tr_world_t *w = &g_fc_ck.world;
    uintptr_t wlo[5] = {(uintptr_t)w->tile_type, (uintptr_t)w->wall_type, (uintptr_t)w->liquid,
                        (uintptr_t)w->visibility, (uintptr_t)w->state};
    for (k = 0; k + 8 <= used; k += 8) {
        uintptr_t v;
        int q;
        memcpy(&v, b + k, 8);
        if (v >= lo && v < hi) {
            in_arena++;
            continue;
        }
        if (v >= blo && v < bhi) {
            in_bin++;
            continue;
        }
        for (q = 0; q < 5; q++)
            if (v == wlo[q])
                break;
        if (q < 5) {
            in_world++;
            continue;
        }
        if (v > 0x500000000000ull && v < 0x800000000000ull) {
            static uintptr_t seen[64];
            static int ns;
            int z;
            in_heap++;
            for (z = 0; z < ns && (v < seen[z] || v > seen[z] + 4096); z++)
                ;
            if (z == ns && ns < 12) {
                seen[ns++] = v;
                printf("heap ptr %#lx at arena+%zu (sim %p..+%zu, ck %p)\n", (unsigned long)v, k,
                       (void *)g_fc_sim, sizeof(*g_fc_sim), (void *)&g_fc_ck);
            }
        }
    }
    {
        int b2 = 0;
        for (k = 0; k + 8 <= used; k += 8) {
            uintptr_t v;
            memcpy(&v, b + k, 8);
            if (v >= blo && v < (uintptr_t)&etext)
                b2++;
        }
        printf("binary pointers into .text: %d (etext %p, edata %p, end %p)\n", b2, (void *)&etext,
               (void *)&edata, (void *)&end);
    }
    printf("arena used %zu bytes (%zu words): -> arena %zu, -> binary %zu, -> world arrays %zu, -> other heap %zu\n",
           used, words, in_arena, in_bin, in_world, in_heap);
    printf("world arrays inside arena: %d\n", wlo[0] >= lo && wlo[0] < hi);
    return 0;
}

/* full_cpu label SCENARIO OFFSET...: the tree block (top-level field label)
 * holding each arena offset, as full_gpu reports them. */
static int fc_label_offsets(int argc, char **argv)
{
    int a;
    fc_build_blocks();
    for (a = 3; a < argc; a++) {
        uintptr_t addr = (uintptr_t)g_fc_arena.base + (uintptr_t)strtoull(argv[a], NULL, 0);
        size_t k, best = (size_t)-1;
        for (k = 0; k < g_nblk; k++)
            if (g_blk[k].lo <= addr && addr < g_blk[k].hi)
                best = k;
        if (best == (size_t)-1)
            printf("%s: outside every tree block\n", argv[a]);
        else
            printf("%s: %s (block %zu bytes, +%zu)\n", argv[a], g_labels[g_blk[best].label],
                   (size_t)(g_blk[best].hi - g_blk[best].lo), (size_t)(addr - g_blk[best].lo));
    }
    return 0;
}

int main(int argc, char **argv)
{
    if (argc < 3 || (argc < 4 && strcmp(argv[1], "scan") && strcmp(argv[1], "writes") && strcmp(argv[1], "census")
                       && strcmp(argv[1], "hot") && strcmp(argv[1], "pdiff"))) {
        fprintf(stderr, "usage: full_cpu export SCENARIO BLOB | cmp SCENARIO RESULTS [jobs]\n");
        return 2;
    }
    if (fc_load(argv[2]))
        return 1;
    if (!strcmp(argv[1], "scan"))
        return fc_scan();
    if (!strcmp(argv[1], "writes"))
        return fc_writes(argc > 3 ? atoi(argv[3]) : 200, argc > 4 ? atoi(argv[4]) : 4);
    if (!strcmp(argv[1], "pdiff"))
        return fc_pdiff(argc > 3 ? atoi(argv[3]) : 60);
    if (!strcmp(argv[1], "hot"))
        return fc_hot(argc > 3 ? atoi(argv[3]) : 200, argc > 4 ? atoi(argv[4]) : 4);
    if (!strcmp(argv[1], "export"))
        return fc_export(argv[3]);
    if (!strcmp(argv[1], "cmp"))
        return fc_cmp(argv[3], argc > 4 ? atoi(argv[4]) : 8);
    if (!strcmp(argv[1], "label"))
        return fc_label_offsets(argc, argv);
    if (!strcmp(argv[1], "census"))
        return fc_census(argc > 3 ? atoi(argv[3]) : 0);
    if (!strcmp(argv[1], "lref") && argc > 3) {
        size_t len = 0;
        int32_t got = 0;
        uint8_t *rec = fc_lref(atoi(argv[3]), &len, &got);
        free(rec);
        return rec ? 0 : 1;
    }
    if (!strcmp(argv[1], "lshare") && argc > 4)
        return fc_lshare(atoi(argv[3]), atoi(argv[4]));
    if (!strcmp(argv[1], "difwin") && argc > 4)
        return fc_difwin(atoi(argv[3]), atoi(argv[4]));
    if (!strcmp(argv[1], "simdiff") && argc > 5)
        return fc_simdiff(atoi(argv[3]), atoi(argv[4]), argv[5]);
    return 2;
}
