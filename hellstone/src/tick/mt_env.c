/* mt_env: tick_env worlds stepped by a persistent thread pool in one
 * process (include/terraria/mt_env.h). Built as libhellstone_env.so
 * (make mt-env-lib).
 *
 * tests/tick_env.c is included verbatim (TE_NO_MAIN) for the env's exact
 * setup (te_setup), tick (te_tick), episode end tests, damage tracking and
 * observation; the world image, relocation and clone code follows
 * tests/tick_mt_bench.c, whose parity mode checks clone-and-relocate
 * stepping bit for bit against forked stepping.
 *
 * Threads: every group owns tpg - 1 workers; the caller of
 * tr_mt_step_range is the tpg-th. A job is published as (remaining,
 * gen++); workers spin up to spin_us on gen, then sleep on its futex (a wake
 * tree: every woken worker wakes two more). Each thread first steps its own
 * stripe of the group (the same worlds every step, so they stay in that
 * core's cache), then steals any env still unclaimed (a per-env generation
 * CAS), so a slow env (a busy fight) does not hold a whole stripe back. The
 * thread that finishes the last env stores gen in fin and wakes the caller.
 *
 * Resets: an in-place reset (MADV_DONTNEED of the world plus 244k
 * relocation writes, ~3,700 copy-on-write faults) takes ~10 ms, about ten
 * group steps. With prestage = 1 a pool of n_spares clean worlds is shared
 * by all envs: when an episode ends the env swaps its world for a ready
 * spare and queues the old one for a stager thread, so the reset on the
 * step path is a pointer swap plus the first observation. Only when no
 * spare is ready (a burst of more resets than spares) does an env reset its
 * world in place (counted as sync_resets). Every spare costs its ~15 MB of
 * relocated pages, so the pool is a quarter of the envs by default rather
 * than one per env.
 */
#define _GNU_SOURCE /* memfd_create, syscall */
#define TE_NO_MAIN

#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#pragma GCC diagnostic ignored "-Wunused-variable"
#include "tick_env.c"
#pragma GCC diagnostic pop

#include "terraria/mt_env.h"

#include <limits.h>
#include <pthread.h>
#include <stdatomic.h>
#include <sys/resource.h>
#include <time.h>

#define MT_REG ((size_t)2 << 30)
enum { MT_PAGE = 4096, MT_MAX_ENVS = 4096 };
enum { MT_OP_STEP = 0, MT_OP_INIT = 1, MT_OP_RESET = 2 };

typedef struct {
    tr_ck_arena_t arena;
} mt_hdr_t;

typedef struct {
    int fd;
    uint8_t *base;
    size_t end;
    uint64_t *reloc;
    size_t nreloc;
    size_t reloc_pages;
    double load_s;
    char scenario[4096];
    int client;
    int tile_updates;
    int arena;
    int player_full;
    int refs;
} mt_image_t;

typedef struct {
    uint8_t *base;
    tr_tick_sim_t *sim;
} mt_world_t;

typedef struct {
    mt_world_t cur;
    te_track tr;
    int32_t steps;
    int32_t ticks;
    int32_t done;
    int32_t err;
    int32_t fresh; /* no step since the episode started */
    uint32_t episode;
    float obs[TE_OBS];
    float info[TE_INFO];
} mt_env_t;

typedef struct mt_group mt_group_t;

typedef struct {
    mt_group_t *g;
    int slot;
} mt_worker_arg_t;

struct mt_group {
    _Alignas(64) atomic_uint gen;
    _Alignas(64) atomic_int remaining;
    _Alignas(64) atomic_uint fin;
    _Alignas(64) atomic_ullong job_max; /* slowest env of the current job (ns) */
    uint64_t t_kick;
    _Alignas(64) int32_t start;
    int32_t end;
    int op;
    const int32_t *actions;
    const int32_t *seeds;
    float *obs_out;
    float *info_out;
    int32_t *done_out;
    int32_t *err_out;
    int32_t *steps_out;
    struct tr_mt_pool *pool;
    pthread_t *threads;
    mt_worker_arg_t *wargs;
    int n_workers;
};

struct tr_mt_pool {
    tr_mt_cfg_t cfg;
    int32_t n_envs;
    int32_t n_groups;
    int32_t tpg;
    mt_env_t *envs;
    atomic_uint *claim; /* [n_envs] generation that claimed the env (mt_claim) */
    mt_group_t *groups;
    int32_t group_start[TR_MT_MAX_GROUPS + 1];
    atomic_int stop;
    atomic_int failed;
    /* stagers */
    /* Spare worlds (q_mu): `ready` holds clean ones (a stack), `dirty` the
     * finished worlds waiting for a stager (a ring; a NULL base asks for a
     * fresh clone). n_spares worlds circulate between the two. */
    pthread_mutex_t q_mu;
    pthread_cond_t q_cv;
    int32_t n_spares;
    mt_world_t *ready;
    int32_t n_ready;
    mt_world_t *dirty;
    int32_t dirty_head;
    int32_t dirty_len;
    int q_stop;
    pthread_t *stagers;
    int32_t n_stagers;
    /* stats */
    atomic_ullong st_steps;
    atomic_ullong st_resets;
    atomic_ullong st_swap;
    atomic_ullong st_sync;
    atomic_ullong st_reset_ns;
    atomic_ullong st_reset_max;
    atomic_ullong st_stage_ns;
    atomic_ullong st_jobs;
    atomic_ullong st_job_ns;
    atomic_ullong st_env_ns;
    atomic_ullong st_env_max_ns;
    double create_s;
};

static mt_image_t g_img;
static int g_img_valid;
static pthread_mutex_t g_img_mu = PTHREAD_MUTEX_INITIALIZER;
static size_t g_off_sim;
static size_t g_off_ck;
static size_t g_off_arena;
static char g_mt_err[8192];

static void mt_fail(const char *fmt, const char *arg)
{
    snprintf(g_mt_err, sizeof(g_mt_err), fmt, arg ? arg : "");
    fprintf(stderr, "[mt_env] %s\n", g_mt_err);
}

const char *tr_mt_last_error(void)
{
    return g_mt_err;
}

static uint64_t mt_ns(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (uint64_t)t.tv_sec * 1000000000ull + (uint64_t)t.tv_nsec;
}

static size_t mt_rup(size_t x, size_t a)
{
    return (x + a - 1) & ~(a - 1);
}

static void mt_futex_wait(atomic_uint *w, uint32_t v)
{
    syscall(SYS_futex, (void *)w, FUTEX_WAIT_PRIVATE, v, NULL, NULL, 0);
}

static void mt_futex_wake(atomic_uint *w, int n)
{
    syscall(SYS_futex, (void *)w, FUTEX_WAKE_PRIVATE, n, NULL, NULL, 0);
}

static void mt_pause(void)
{
#if defined(__x86_64__) || defined(__i386__)
    __builtin_ia32_pause();
#endif
}

static void mt_stat_max(atomic_ullong *m, uint64_t v)
{
    unsigned long long cur = atomic_load_explicit(m, memory_order_relaxed);
    while (v > cur
           && !atomic_compare_exchange_weak_explicit(m, &cur, v, memory_order_relaxed,
                                                     memory_order_relaxed))
        ;
}

/* ---- world image (tick_mt_bench.c) ---------------------------------- */

static void *mt_arena_alloc(tr_ck_arena_t *a, size_t n, size_t align)
{
    uintptr_t start = (uintptr_t)a->base + a->used;
    size_t pad = (size_t)((align - (start & (align - 1))) & (align - 1));
    void *p;
    if (a->used > a->cap || pad > a->cap - a->used || n > a->cap - a->used - pad)
        return NULL;
    p = a->base + a->used + pad;
    a->used += pad + n;
    if (a->used > a->high)
        a->high = a->used;
    return p;
}

static int mt_move_world(tr_tick_checkpoint_t *ck, tr_ck_arena_t *a)
{
    tr_world_t *w = &ck->world;
    tr_world_t old = *w;
    size_t n = (size_t)w->width * (size_t)w->height;
    void *tt = mt_arena_alloc(a, n * sizeof(*w->tile_type), 64);
    void *wt = mt_arena_alloc(a, n * sizeof(*w->wall_type), 64);
    void *lq = mt_arena_alloc(a, n * sizeof(*w->liquid), 64);
    void *vi = mt_arena_alloc(a, n * sizeof(*w->visibility), 64);
    void *st = mt_arena_alloc(a, n * sizeof(*w->state), 64);
    if (!tt || !wt || !lq || !vi || !st || !w->tile_type || !w->wall_type || !w->liquid
        || !w->visibility || !w->state)
        return -1;
    memcpy(tt, w->tile_type, n * sizeof(*w->tile_type));
    memcpy(wt, w->wall_type, n * sizeof(*w->wall_type));
    memcpy(lq, w->liquid, n * sizeof(*w->liquid));
    memcpy(vi, w->visibility, n * sizeof(*w->visibility));
    memcpy(st, w->state, n * sizeof(*w->state));
    w->tile_type = (uint16_t *)tt;
    w->wall_type = (uint16_t *)wt;
    w->liquid = (tr_liquid_t *)lq;
    w->visibility = (uint8_t *)vi;
    w->state = (tr_tile_state_t *)st;
    tr_world_free(&old);
    return 0;
}

/* Load and set up one world (tick_env's holder state) at BASE. */
static int mt_load_at(const char *input, uint8_t *base, size_t *end, double *secs)
{
    mt_hdr_t *h = (mt_hdr_t *)(void *)base;
    tr_tick_sim_t *sim = (tr_tick_sim_t *)(void *)(base + g_off_sim);
    tr_tick_checkpoint_t *ck = (tr_tick_checkpoint_t *)(void *)(base + g_off_ck);
    char err[512];
    uint64_t t0 = mt_ns();
    int rc;
    tr_ck_arena_init(&h->arena, base + g_off_arena, MT_REG - g_off_arena);
    tr_tick_checkpoint_init(ck);
    tr_tick_sim_init(sim);
    sim->pool_arena = &h->arena;
    err[0] = 0;
    rc = tr_tick_checkpoint_load(input, &h->arena, ck, err, sizeof(err));
    if (rc != TR_CK_OK) {
        mt_fail("checkpoint load failed: %s", err);
        return -1;
    }
    if (tr_tick_sim_load(sim, ck) != TR_TICK_OK) {
        mt_fail("sim load failed: %s", sim->err);
        return -1;
    }
    if (sim->player_count < 1 || !sim->players[0].active) {
        mt_fail("no local player in %s", input);
        return -1;
    }
    if (te_setup(sim, ck) < 0) {
        mt_fail("setup failed: %s", sim->err);
        return -1;
    }
    if (mt_move_world(ck, &h->arena) != 0) {
        mt_fail("tile arrays do not fit the region%s", NULL);
        return -1;
    }
    *end = mt_rup(g_off_arena + h->arena.used, MT_PAGE);
    *secs = (double)(mt_ns() - t0) * 1e-9;
    return 0;
}

static uint8_t *mt_map_shared(int *fd)
{
    void *p;
    *fd = memfd_create("hellstone_mt_world", MFD_CLOEXEC);
    if (*fd < 0 || ftruncate(*fd, (off_t)MT_REG) != 0)
        return NULL;
    p = mmap(NULL, MT_REG, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_NORESERVE, *fd, 0);
    return p == MAP_FAILED ? NULL : (uint8_t *)p;
}

static void mt_image_free(mt_image_t *im)
{
    if (im->base)
        munmap(im->base, MT_REG);
    if (im->fd >= 0)
        close(im->fd);
    free(im->reloc);
    im->base = NULL;
    im->fd = -1;
    im->reloc = NULL;
}

/* Build the image twice and keep the second; the diff gives the
 * relocations (tick_mt_bench.c mb_image_build). */
static int mt_image_build(mt_image_t *im, const char *input)
{
    int fda = -1;
    uint8_t *a;
    uint8_t *b;
    size_t enda;
    size_t endb;
    double la;
    size_t o;
    size_t cap = (size_t)1 << 20;
    size_t last_page = SIZE_MAX;
    im->fd = -1;
    im->base = NULL;
    im->reloc = NULL;
    im->nreloc = 0;
    im->reloc_pages = 0;
    a = mt_map_shared(&fda);
    if (!a || mt_load_at(input, a, &enda, &la) != 0) {
        if (a)
            munmap(a, MT_REG);
        if (fda >= 0)
            close(fda);
        return -1;
    }
    b = mt_map_shared(&im->fd);
    if (!b || mt_load_at(input, b, &endb, &im->load_s) != 0 || enda != endb) {
        if (b && enda != endb)
            mt_fail("image sizes differ between the two builds%s", NULL);
        munmap(a, MT_REG);
        close(fda);
        if (b)
            munmap(b, MT_REG);
        if (im->fd >= 0)
            close(im->fd);
        im->fd = -1;
        return -1;
    }
    im->base = b;
    im->end = endb;
    im->load_s += la;
    im->reloc = (uint64_t *)malloc(cap * sizeof(uint64_t));
    if (!im->reloc) {
        munmap(a, MT_REG);
        close(fda);
        mt_image_free(im);
        return -1;
    }
    for (o = 0; o + 8 <= endb; o += 8) {
        uint64_t x;
        uint64_t y;
        memcpy(&x, a + o, 8);
        memcpy(&y, b + o, 8);
        if (x == y)
            continue;
        if (y >= (uint64_t)(uintptr_t)b && y < (uint64_t)(uintptr_t)b + MT_REG) {
            if (im->nreloc == cap) {
                uint64_t *g = (uint64_t *)realloc(im->reloc, cap * 2 * sizeof(uint64_t));
                if (!g) {
                    munmap(a, MT_REG);
                    close(fda);
                    mt_image_free(im);
                    return -1;
                }
                im->reloc = g;
                cap *= 2;
            }
            im->reloc[im->nreloc++] = o;
            if (o / MT_PAGE != last_page) {
                im->reloc_pages++;
                last_page = o / MT_PAGE;
            }
        }
    }
    munmap(a, MT_REG);
    close(fda);
    return 0;
}

static void mt_relocate(const mt_image_t *im, uint8_t *base)
{
    uint64_t d = (uint64_t)(uintptr_t)base - (uint64_t)(uintptr_t)im->base;
    size_t i;
    if (d == 0)
        return;
    for (i = 0; i < im->nreloc; i++) {
        uint64_t *w = (uint64_t *)(void *)(base + im->reloc[i]);
        *w += d;
    }
}

static void mt_bind(mt_world_t *w, uint8_t *base)
{
    w->base = base;
    w->sim = base ? (tr_tick_sim_t *)(void *)(base + g_off_sim) : NULL;
}

static int mt_clone(mt_world_t *w)
{
    void *p = mmap(NULL, MT_REG, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_NORESERVE, g_img.fd, 0);
    if (p == MAP_FAILED)
        return -1;
    mt_relocate(&g_img, (uint8_t *)p);
    mt_bind(w, (uint8_t *)p);
    return 0;
}

static int mt_reset_world(mt_world_t *w)
{
    if (madvise(w->base, MT_REG, MADV_DONTNEED) != 0)
        return -1;
    mt_relocate(&g_img, w->base);
    return 0;
}

static void mt_drop(mt_world_t *w)
{
    if (w->base)
        munmap(w->base, MT_REG);
    mt_bind(w, NULL);
}

/* ---- episodes (tick_env.c episode() without the IPC) ----------------- */

static int32_t mt_initial_seed(const tr_mt_pool_t *p, int32_t i, uint32_t episode)
{
    uint64_t z;
    if (p->cfg.seed == 0)
        return 0;
    z = p->cfg.seed * 0x2545F4914F6CDD1Dull + (uint64_t)(uint32_t)i * 0x9E3779B97F4A7C15ull
        + (uint64_t)episode * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    z ^= z >> 31;
    return (int32_t)(1 + (z % 2147483646ull));
}

static void mt_episode_start(mt_env_t *e, int32_t seed)
{
    tr_tick_sim_t *sim = e->cur.sim;
    if (seed != 0)
        tr_rng_stream_seed(&sim->main_rand, seed);
    sim->main_rand.verify = 0;
    sim->main_rand.calls = NULL;
    track_init(sim, &e->tr);
    observe(sim, e->obs, e->info, 0, 0, 0);
    e->info[7] = e->info[8] = e->info[9] = e->info[21] = 0.0f;
    e->steps = 0;
    e->ticks = 0;
    e->done = 0;
    e->err = 0;
    e->fresh = 1;
}

static void mt_episode_step(const tr_mt_pool_t *p, mt_env_t *e, const int32_t *act)
{
    tr_tick_sim_t *sim = e->cur.sim;
    float dealt = 0.0f;
    float kills = 0.0f;
    float taken = 0.0f;
    float hits = 0.0f;
    int dead = 0;
    int won = 0;
    int err = 0;
    int32_t k;
    for (k = 0; k < p->cfg.frame_skip; k++) {
        int rc = te_tick(sim, act);
        e->ticks++;
        if (rc != TR_TICK_OK) {
            err = rc == TR_TICK_ERR_UNIMPLEMENTED ? 1 : 2;
            break;
        }
        track_step(sim, &e->tr, &dealt, &kills, &hits, &taken);
        if (te_dead(sim)) {
            dead = 1;
            break;
        }
        if (te_king_gone(sim)) {
            won = 1;
            break;
        }
    }
    e->steps++;
    e->fresh = 0;
    observe(sim, e->obs, e->info, dead, err, e->ticks);
    e->info[7] = dealt;
    e->info[8] = kills;
    e->info[9] = taken;
    e->info[21] = hits;
    e->err = err;
    if (err || dead || won || e->steps >= p->cfg.max_steps)
        e->done = 1;
}

/* Queue world W for a stager (caller holds q_mu). */
static void mt_dirty_push(tr_mt_pool_t *p, mt_world_t w)
{
    p->dirty[(p->dirty_head + p->dirty_len) % p->n_spares] = w;
    p->dirty_len++;
    pthread_cond_signal(&p->q_cv);
}

/* Take a clean spare world in exchange for OLD. 0 when none is ready. */
static int mt_swap_spare(tr_mt_pool_t *p, mt_world_t *cur)
{
    int ok = 0;
    if (p->n_spares <= 0)
        return 0;
    pthread_mutex_lock(&p->q_mu);
    if (p->n_ready > 0) {
        mt_world_t old = *cur;
        *cur = p->ready[--p->n_ready];
        mt_dirty_push(p, old);
        ok = 1;
    }
    pthread_mutex_unlock(&p->q_mu);
    return ok;
}

/* A fresh episode in env i: swap in a staged spare world, or reset the
 * current world in place when no spare is ready. */
static void mt_new_episode(tr_mt_pool_t *p, mt_env_t *e, int32_t i, int32_t seed)
{
    uint64_t t0 = mt_ns();
    uint64_t dt;
    (void)i;
    if (mt_swap_spare(p, &e->cur)) {
        atomic_fetch_add_explicit(&p->st_swap, 1, memory_order_relaxed);
    } else {
        if (mt_reset_world(&e->cur) != 0)
            atomic_store(&p->failed, 1);
        atomic_fetch_add_explicit(&p->st_sync, 1, memory_order_relaxed);
    }
    e->episode++;
    mt_episode_start(e, seed);
    dt = mt_ns() - t0;
    atomic_fetch_add_explicit(&p->st_resets, 1, memory_order_relaxed);
    atomic_fetch_add_explicit(&p->st_reset_ns, dt, memory_order_relaxed);
    mt_stat_max(&p->st_reset_max, dt);
}

static void *mt_stager(void *arg)
{
    tr_mt_pool_t *p = (tr_mt_pool_t *)arg;
    /* Below the step workers: staging is off the critical path. */
    setpriority(PRIO_PROCESS, (id_t)syscall(SYS_gettid), 5);
    for (;;) {
        mt_world_t w;
        uint64_t t0;
        int rc;
        pthread_mutex_lock(&p->q_mu);
        while (p->dirty_len == 0 && !p->q_stop)
            pthread_cond_wait(&p->q_cv, &p->q_mu);
        if (p->q_stop) {
            pthread_mutex_unlock(&p->q_mu);
            return NULL;
        }
        w = p->dirty[p->dirty_head];
        p->dirty_head = (p->dirty_head + 1) % p->n_spares;
        p->dirty_len--;
        pthread_mutex_unlock(&p->q_mu);
        t0 = mt_ns();
        rc = w.base ? mt_reset_world(&w) : mt_clone(&w);
        atomic_fetch_add_explicit(&p->st_stage_ns, mt_ns() - t0, memory_order_relaxed);
        pthread_mutex_lock(&p->q_mu);
        if (rc == 0) {
            p->ready[p->n_ready++] = w;
        } else {
            /* Out of address space or memory: this spare is gone (resets
             * that find no spare reset in place). */
            mt_drop(&w);
            atomic_store(&p->failed, 1);
        }
        pthread_mutex_unlock(&p->q_mu);
    }
}

/* ---- per-env job ----------------------------------------------------- */

static void mt_write_out(const mt_group_t *g, const mt_env_t *e, int32_t i, int obs, int rest)
{
    if (obs && g->obs_out)
        memcpy(g->obs_out + (size_t)i * TE_OBS, e->obs, sizeof(e->obs));
    if (!rest)
        return;
    if (g->info_out)
        memcpy(g->info_out + (size_t)i * TE_INFO, e->info, sizeof(e->info));
    if (g->done_out)
        g->done_out[i] = e->done;
    if (g->err_out)
        g->err_out[i] = e->err;
    if (g->steps_out)
        g->steps_out[i] = e->steps;
}

static void mt_do_env(mt_group_t *g, int32_t i)
{
    tr_mt_pool_t *p = g->pool;
    mt_env_t *e = &p->envs[i];
    int32_t seed = g->seeds ? g->seeds[i] : 0;
    switch (g->op) {
    case MT_OP_INIT:
        if (mt_clone(&e->cur) != 0) {
            atomic_store(&p->failed, 1);
            return;
        }
        /* The first n_spares envs each clone one spare world, in parallel. */
        for (int32_t k = i; k < p->n_spares; k += p->n_envs) {
            mt_world_t w;
            if (mt_clone(&w) != 0) {
                atomic_store(&p->failed, 1);
                return;
            }
            pthread_mutex_lock(&p->q_mu);
            p->ready[p->n_ready++] = w;
            pthread_mutex_unlock(&p->q_mu);
        }
        e->episode = 0;
        mt_episode_start(e, mt_initial_seed(p, i, 0));
        return;
    case MT_OP_RESET:
        if (!e->fresh || e->done)
            mt_new_episode(p, e, i, mt_initial_seed(p, i, e->episode + 1));
        mt_write_out(g, e, i, 1, 1);
        return;
    default:
        break;
    }
    atomic_fetch_add_explicit(&p->st_steps, 1, memory_order_relaxed);
    if (p->cfg.passthrough_reset) {
        /* tick_env: the step after a done starts the next episode and
         * ignores its action. */
        if (e->done)
            mt_new_episode(p, e, i, seed);
        else
            mt_episode_step(p, e, g->actions + (size_t)i * TE_ACT);
        mt_write_out(g, e, i, 1, 1);
    } else {
        mt_episode_step(p, e, g->actions + (size_t)i * TE_ACT);
        mt_write_out(g, e, i, 0, 1);
        if (e->done)
            mt_new_episode(p, e, i, seed);
        mt_write_out(g, e, i, 1, 0);
    }
}

/* ---- group job dispatch ---------------------------------------------- */

/* Env i's claim for job GEN: every job covers the whole group, so before
 * job GEN every claim word holds GEN - 1. A worker still holding an older
 * generation can never win a claim. */
static int mt_claim(mt_group_t *g, int32_t i, uint32_t gen)
{
    unsigned int want = gen - 1u;
    atomic_uint *c = &g->pool->claim[i];
    if (atomic_load_explicit(c, memory_order_relaxed) != want)
        return 0;
    return atomic_compare_exchange_strong_explicit(c, &want, gen, memory_order_acq_rel,
                                                   memory_order_relaxed);
}

static void mt_done_one(mt_group_t *g, uint32_t gen)
{
    if (atomic_fetch_sub_explicit(&g->remaining, 1, memory_order_acq_rel) == 1) {
        atomic_store_explicit(&g->fin, gen, memory_order_release);
        mt_futex_wake(&g->fin, INT_MAX);
    }
}

static void mt_do_env_timed(mt_group_t *g, int32_t i, uint32_t gen)
{
    uint64_t t0 = mt_ns();
    uint64_t dt;
    mt_do_env(g, i);
    dt = mt_ns() - t0;
    atomic_fetch_add_explicit(&g->pool->st_env_ns, dt, memory_order_relaxed);
    mt_stat_max(&g->job_max, dt);
    mt_done_one(g, gen);
}

/* Thread SLOT of the group (the caller is the last slot) first steps its own
 * stripe (the same envs every step, so a world stays in one core's cache),
 * then steals whatever is still unclaimed. */
static void mt_group_work(mt_group_t *g, int slot, uint32_t gen)
{
    int32_t tpg = g->pool->tpg;
    int32_t i;
    for (i = g->start + slot; i < g->end; i += tpg) {
        if (mt_claim(g, i, gen))
            mt_do_env_timed(g, i, gen);
    }
    for (i = g->start; i < g->end; i++) {
        if (atomic_load_explicit(&g->remaining, memory_order_relaxed) <= 0)
            return;
        if (mt_claim(g, i, gen))
            mt_do_env_timed(g, i, gen);
    }
}

/* Spin up to spin_us on *W != V (checking the clock every 256 pauses), then
 * sleep on its futex. Returns the new value. */
static uint32_t mt_await_change(atomic_uint *w, uint32_t v, int32_t spin_us)
{
    uint32_t cur;
    uint64_t until = 0;
    unsigned n = 0;
    while ((cur = atomic_load_explicit(w, memory_order_acquire)) == v) {
        if (spin_us > 0) {
            if ((n++ & 255u) == 0) {
                uint64_t now = mt_ns();
                if (!until)
                    until = now + (uint64_t)spin_us * (uint64_t)1000;
                else if (now > until)
                    spin_us = 0;
            }
            mt_pause();
        } else {
            mt_futex_wait(w, v);
        }
    }
    return cur;
}

static void *mt_worker(void *arg)
{
    mt_worker_arg_t *wa = (mt_worker_arg_t *)arg;
    mt_group_t *g = wa->g;
    int slot = wa->slot;
    tr_mt_pool_t *p = g->pool;
    uint32_t seen = 0;
    for (;;) {
        uint32_t cur = mt_await_change(&g->gen, seen, p->cfg.spin_us);
        mt_futex_wake(&g->gen, 2);
        seen = cur;
        if (atomic_load_explicit(&p->stop, memory_order_acquire))
            return NULL;
        mt_group_work(g, slot, cur);
    }
}

static uint32_t mt_kick(mt_group_t *g, int op, const int32_t *actions, const int32_t *seeds,
                        float *obs_out, float *info_out, int32_t *done_out, int32_t *err_out,
                        int32_t *steps_out)
{
    g->op = op;
    g->actions = actions;
    g->seeds = seeds;
    g->obs_out = obs_out;
    g->info_out = info_out;
    g->done_out = done_out;
    g->err_out = err_out;
    g->steps_out = steps_out;
    atomic_store_explicit(&g->remaining, g->end - g->start, memory_order_relaxed);
    atomic_store_explicit(&g->job_max, 0, memory_order_relaxed);
    g->t_kick = mt_ns();
    uint32_t ng = atomic_fetch_add_explicit(&g->gen, 1, memory_order_acq_rel) + 1u;
    if (g->n_workers > 0)
        mt_futex_wake(&g->gen, 2);
    return ng;
}

static void mt_wait(mt_group_t *g, uint32_t gen, int32_t spin_us)
{
    uint32_t f;
    while ((f = atomic_load_explicit(&g->fin, memory_order_acquire)) != gen)
        mt_await_change(&g->fin, f, spin_us);
}

static void mt_run(tr_mt_pool_t *p, int g0, int g1, int op, const int32_t *actions,
                   const int32_t *seeds, float *obs_out, float *info_out, int32_t *done_out,
                   int32_t *err_out, int32_t *steps_out)
{
    uint32_t gens[TR_MT_MAX_GROUPS];
    int g;
    for (g = g0; g < g1; g++)
        gens[g] = mt_kick(&p->groups[g], op, actions, seeds, obs_out, info_out, done_out,
                          err_out, steps_out);
    for (g = g0; g < g1; g++)
        mt_group_work(&p->groups[g], p->tpg - 1, gens[g]);
    for (g = g0; g < g1; g++) {
        mt_group_t *gr = &p->groups[g];
        mt_wait(gr, gens[g], p->cfg.spin_us);
        if (op == MT_OP_STEP) {
            atomic_fetch_add_explicit(&p->st_jobs, 1, memory_order_relaxed);
            atomic_fetch_add_explicit(&p->st_job_ns, mt_ns() - gr->t_kick, memory_order_relaxed);
            atomic_fetch_add_explicit(&p->st_env_max_ns,
                                      atomic_load_explicit(&gr->job_max, memory_order_relaxed),
                                      memory_order_relaxed);
        }
    }
}

/* ---- public API ------------------------------------------------------ */

void tr_mt_cfg_default(tr_mt_cfg_t *cfg)
{
    memset(cfg, 0, sizeof(*cfg));
    cfg->n_scenarios = 1;
    cfg->n_envs = 32;
    cfg->n_groups = 1;
    cfg->frame_skip = 4;
    cfg->max_steps = 1000;
    cfg->client = 0;
    cfg->tile_updates = 0;
    cfg->arena = 1;
    cfg->player_full = 1;
    cfg->passthrough_reset = 0;
    cfg->prestage = 1;
    cfg->spin_us = 200;
}

int tr_mt_group_of(const tr_mt_pool_t *p, int i)
{
    return (int)((int64_t)i * p->n_groups / p->n_envs);
}

int tr_mt_group_start(const tr_mt_pool_t *p, int g)
{
    return p->group_start[g];
}

static int mt_image_acquire(const tr_mt_cfg_t *c, const char *input)
{
    int rc = 0;
    pthread_mutex_lock(&g_img_mu);
    if (g_img_valid) {
        int same = strcmp(g_img.scenario, input) == 0 && g_img.client == c->client
            && g_img.tile_updates == c->tile_updates && g_img.arena == c->arena
            && g_img.player_full == c->player_full;
        if (same) {
            g_img.refs++;
            pthread_mutex_unlock(&g_img_mu);
            return 0;
        }
        if (g_img.refs > 0) {
            pthread_mutex_unlock(&g_img_mu);
            mt_fail("a live pool in this process uses another scenario or option set (%s); "
                    "destroy it first",
                    g_img.scenario);
            return -1;
        }
        mt_image_free(&g_img);
        g_img_valid = 0;
    }
    g_off_sim = mt_rup(sizeof(mt_hdr_t), MT_PAGE);
    g_off_ck = g_off_sim + mt_rup(sizeof(tr_tick_sim_t), MT_PAGE);
    g_off_arena = g_off_ck + mt_rup(sizeof(tr_tick_checkpoint_t), MT_PAGE);
    /* tick_env.c's options are process globals read by te_setup / te_tick. */
    g_client = c->client;
    g_tile_updates = c->tile_updates;
    g_arena = c->arena;
    g_player_full = c->player_full;
    memset(&g_img, 0, sizeof(g_img));
    if (mt_image_build(&g_img, input) != 0) {
        rc = -1;
    } else {
        snprintf(g_img.scenario, sizeof(g_img.scenario), "%s", input);
        g_img.client = c->client;
        g_img.tile_updates = c->tile_updates;
        g_img.arena = c->arena;
        g_img.player_full = c->player_full;
        g_img.refs = 1;
        g_img_valid = 1;
    }
    pthread_mutex_unlock(&g_img_mu);
    return rc;
}

static void mt_image_release(void)
{
    pthread_mutex_lock(&g_img_mu);
    if (g_img_valid && --g_img.refs == 0) {
        mt_image_free(&g_img);
        g_img_valid = 0;
    }
    pthread_mutex_unlock(&g_img_mu);
}

static void mt_stop_threads(tr_mt_pool_t *p)
{
    int g;
    int k;
    atomic_store(&p->stop, 1);
    for (g = 0; p->groups && g < p->n_groups; g++) {
        mt_group_t *gr = &p->groups[g];
        if (gr->threads) {
            atomic_fetch_add(&gr->gen, 1);
            mt_futex_wake(&gr->gen, INT_MAX);
            for (k = 0; k < gr->n_workers; k++)
                pthread_join(gr->threads[k], NULL);
        }
        free(gr->threads);
        free(gr->wargs);
        gr->threads = NULL;
        gr->wargs = NULL;
        gr->n_workers = 0;
    }
    if (p->stagers) {
        pthread_mutex_lock(&p->q_mu);
        p->q_stop = 1;
        pthread_cond_broadcast(&p->q_cv);
        pthread_mutex_unlock(&p->q_mu);
        for (k = 0; k < p->n_stagers; k++)
            pthread_join(p->stagers[k], NULL);
        free(p->stagers);
        p->stagers = NULL;
    }
}

void tr_mt_destroy(tr_mt_pool_t *p)
{
    int32_t i;
    if (!p)
        return;
    mt_stop_threads(p);
    if (p->envs) {
        for (i = 0; i < p->n_envs; i++)
            mt_drop(&p->envs[i].cur);
    }
    for (i = 0; p->ready && i < p->n_ready; i++)
        mt_drop(&p->ready[i]);
    for (i = 0; p->dirty && i < p->dirty_len; i++)
        mt_drop(&p->dirty[(p->dirty_head + i) % p->n_spares]);
    free(p->envs);
    free(p->groups);
    free(p->ready);
    free(p->dirty);
    free((void *)p->claim);
    pthread_mutex_destroy(&p->q_mu);
    pthread_cond_destroy(&p->q_cv);
    mt_image_release();
    free(p);
}

tr_mt_pool_t *tr_mt_create(const tr_mt_cfg_t *cfg)
{
    tr_mt_pool_t *p;
    tr_mt_cfg_t c = *cfg;
    const char *input = TE_DEFAULT_SCENARIO;
    uint64_t t0 = mt_ns();
    int32_t g;
    int32_t gsize_max = 0;
    int32_t i;
    if (c.frame_skip <= 0)
        c.frame_skip = 4;
    if (c.max_steps <= 0)
        c.max_steps = 1000;
    if (c.n_scenarios > 1) {
        mt_fail("n_scenarios > 1 is not supported: the hellstone loader keeps one "
                "checkpoint's collections mapping per process%s",
                NULL);
        return NULL;
    }
    if (c.n_scenarios == 1 && c.scenarios && c.scenarios[0] && c.scenarios[0][0])
        input = c.scenarios[0];
    if (c.n_envs < 1 || c.n_envs > MT_MAX_ENVS || c.n_groups < 1 || c.n_groups > c.n_envs
        || c.n_groups > TR_MT_MAX_GROUPS) {
        mt_fail("bad n_envs / n_groups%s", NULL);
        return NULL;
    }
    if (mt_image_acquire(&c, input) != 0)
        return NULL;
    p = (tr_mt_pool_t *)calloc(1, sizeof(*p));
    if (!p) {
        mt_image_release();
        return NULL;
    }
    pthread_mutex_init(&p->q_mu, NULL);
    pthread_cond_init(&p->q_cv, NULL);
    p->cfg = c;
    p->cfg.scenarios = NULL;
    p->n_envs = c.n_envs;
    p->n_groups = c.n_groups;
    p->envs = (mt_env_t *)calloc((size_t)c.n_envs, sizeof(mt_env_t));
    p->groups = (mt_group_t *)aligned_alloc(64, mt_rup(sizeof(mt_group_t) * (size_t)c.n_groups, 64));
    if (p->groups)
        memset(p->groups, 0, sizeof(mt_group_t) * (size_t)c.n_groups);
    /* Spare worlds: 0 = auto, a quarter of the envs (at least 8). A burst of
     * more resets than ready spares resets the rest in place. */
    p->n_spares = c.prestage ? (c.n_spares > 0 ? c.n_spares : c.n_envs / 4) : 0;
    if (c.prestage && c.n_spares <= 0 && p->n_spares < 8)
        p->n_spares = 8;
    p->cfg.n_spares = p->n_spares;
    p->ready = (mt_world_t *)calloc((size_t)p->n_spares + 1, sizeof(mt_world_t));
    p->dirty = (mt_world_t *)calloc((size_t)p->n_spares + 1, sizeof(mt_world_t));
    p->claim = (atomic_uint *)calloc((size_t)c.n_envs, sizeof(atomic_uint));
    if (!p->envs || !p->groups || !p->ready || !p->dirty || !p->claim) {
        mt_fail("out of memory%s", NULL);
        tr_mt_destroy(p);
        return NULL;
    }
    {
        int32_t prev = -1;
        for (i = 0; i < c.n_envs; i++) {
            int32_t gi = (int32_t)tr_mt_group_of(p, i);
            if (gi != prev) {
                p->group_start[gi] = i;
                prev = gi;
            }
        }
        p->group_start[c.n_groups] = c.n_envs;
    }
    for (g = 0; g < c.n_groups; g++) {
        int32_t sz = p->group_start[g + 1] - p->group_start[g];
        if (sz > gsize_max)
            gsize_max = sz;
    }
    p->tpg = c.n_threads > 0 ? c.n_threads : (gsize_max < 64 ? gsize_max : 64);
    if (p->tpg > gsize_max)
        p->tpg = gsize_max;
    if (p->tpg < 1)
        p->tpg = 1;
    p->cfg.n_threads = p->tpg;
    for (g = 0; g < c.n_groups; g++) {
        mt_group_t *gr = &p->groups[g];
        int k;
        gr->pool = p;
        gr->start = p->group_start[g];
        gr->end = p->group_start[g + 1];
        atomic_store(&gr->gen, 0);
        atomic_store(&gr->fin, 0);
        gr->n_workers = p->tpg - 1;
        if (gr->n_workers > 0) {
            gr->threads = (pthread_t *)calloc((size_t)gr->n_workers, sizeof(pthread_t));
            gr->wargs = (mt_worker_arg_t *)calloc((size_t)gr->n_workers, sizeof(mt_worker_arg_t));
            if (!gr->threads || !gr->wargs) {
                gr->n_workers = 0;
                tr_mt_destroy(p);
                return NULL;
            }
            for (k = 0; k < gr->n_workers; k++) {
                gr->wargs[k].g = gr;
                gr->wargs[k].slot = k;
                if (pthread_create(&gr->threads[k], NULL, mt_worker, &gr->wargs[k]) != 0) {
                    gr->n_workers = k;
                    mt_fail("pthread_create failed%s", NULL);
                    tr_mt_destroy(p);
                    return NULL;
                }
            }
        }
    }
    if (c.prestage) {
        int32_t ns = c.n_stagers > 0 ? c.n_stagers : c.n_envs / 16;
        if (ns < 2)
            ns = 2;
        if (ns > 16)
            ns = 16;
        p->stagers = (pthread_t *)calloc((size_t)ns, sizeof(pthread_t));
        if (!p->stagers) {
            tr_mt_destroy(p);
            return NULL;
        }
        for (i = 0; i < ns; i++) {
            if (pthread_create(&p->stagers[i], NULL, mt_stager, p) != 0)
                break;
            p->n_stagers = i + 1;
        }
        p->cfg.n_stagers = p->n_stagers;
    }
    /* Clone every world in parallel on the group workers. */
    mt_run(p, 0, c.n_groups, MT_OP_INIT, NULL, NULL, NULL, NULL, NULL, NULL, NULL);
    if (atomic_load(&p->failed)) {
        mt_fail("world clone failed (mmap)%s", NULL);
        tr_mt_destroy(p);
        return NULL;
    }
    p->create_s = (double)(mt_ns() - t0) * 1e-9;
    return p;
}

int tr_mt_reset_all(tr_mt_pool_t *p, float *obs_out, float *info_out)
{
    mt_run(p, 0, p->n_groups, MT_OP_RESET, NULL, NULL, obs_out, info_out, NULL, NULL, NULL);
    return atomic_load(&p->failed) ? -1 : 0;
}

int tr_mt_step_range(tr_mt_pool_t *p, int start, int count, const int32_t *actions,
                     const int32_t *seeds, float *obs_out, float *info_out, int32_t *done_out,
                     int32_t *err_out, int32_t *steps_out)
{
    int g0;
    int g1;
    if (!p || !actions || count <= 0 || start < 0 || start + count > p->n_envs)
        return -1;
    g0 = tr_mt_group_of(p, start);
    g1 = tr_mt_group_of(p, start + count - 1) + 1;
    if (p->group_start[g0] != start || p->group_start[g1] != start + count) {
        snprintf(g_mt_err, sizeof(g_mt_err), "step range [%d,%d) is not whole groups", start,
                 start + count);
        return -1;
    }
    mt_run(p, g0, g1, MT_OP_STEP, actions, seeds, obs_out, info_out, done_out, err_out,
           steps_out);
    return atomic_load(&p->failed) ? -1 : 0;
}

const float *tr_mt_env_obs(const tr_mt_pool_t *p, int i)
{
    return p->envs[i].obs;
}

const float *tr_mt_env_info(const tr_mt_pool_t *p, int i)
{
    return p->envs[i].info;
}

void tr_mt_get_stats(const tr_mt_pool_t *p, tr_mt_stats_t *out)
{
    memset(out, 0, sizeof(*out));
    out->steps = atomic_load(&p->st_steps);
    out->resets = atomic_load(&p->st_resets);
    out->swap_resets = atomic_load(&p->st_swap);
    out->sync_resets = atomic_load(&p->st_sync);
    out->reset_ns = atomic_load(&p->st_reset_ns);
    out->reset_max_ns = atomic_load(&p->st_reset_max);
    out->stage_ns = atomic_load(&p->st_stage_ns);
    out->jobs = atomic_load(&p->st_jobs);
    out->job_ns = atomic_load(&p->st_job_ns);
    out->env_ns = atomic_load(&p->st_env_ns);
    out->env_max_ns = atomic_load(&p->st_env_max_ns);
    out->image_bytes = g_img.end;
    out->relocations = g_img.nreloc;
    out->reloc_pages = g_img.reloc_pages;
    out->load_s = g_img.load_s;
    out->create_s = p->create_s;
    out->threads_per_group = p->tpg;
    out->n_stagers = p->n_stagers;
    out->n_spares = p->n_spares;
}
