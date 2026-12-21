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
#include "terraria/prog_env.h"
#include "terraria/boss_env.h"
#include "terraria/tables/proj_sets.h"

_Static_assert(TR_MT_PROG_OBS == TR_PROG_OBS, "TR_MT_PROG_OBS mismatch");
_Static_assert(TR_BOSS_OBS == TR_MT_BOSS_OBS, "TR_BOSS_OBS mismatch");
_Static_assert((int)TR_BOSS_OBS <= (int)TR_PROG_OBS, "env obs buffers hold TR_PROG_OBS floats");
_Static_assert(TR_BOSS_CRITIC_OBS == TR_MT_PROG_CRITIC_OBS, "TR_BOSS_CRITIC_OBS mismatch");
_Static_assert(TR_BOSS_ACT == TR_MT_ACT, "TR_BOSS_ACT mismatch");
_Static_assert(TR_MT_PROG_CRITIC_OBS == TR_PROG_CRITIC_OBS, "TR_MT_PROG_CRITIC_OBS mismatch");
_Static_assert(TR_MT_ACT == TR_PROG_ACT, "TR_MT_ACT mismatch");

#include <ctype.h>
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
    int env_mode;
    int refs;
} mt_image_t;

typedef struct {
    uint8_t *base;
    tr_tick_sim_t *sim;
    int32_t img_slot;
} mt_world_t;

typedef struct {
    mt_world_t cur;
    te_track tr;
    int32_t img_slot;
    int32_t steps;
    int32_t horizon_base; /* steps at the episode's start (> 0 after an armed restore) */
    int32_t ticks;
    int32_t done;
    int32_t err;
    int32_t fresh; /* no step since the episode started */
    uint32_t episode;
    float obs[TR_PROG_OBS];
    float critic_obs[TR_PROG_CRITIC_OBS];
    float info[TE_INFO];
    float term_info[TE_INFO];
    tr_prog_state_t prog;
    tr_boss_state_t boss;
    int32_t term_done;
    int32_t term_err;
    int32_t term_steps;
    tr_mt_snap_t *armed_snap;
} mt_env_t;

typedef struct {
    uint64_t off;
    uint64_t val;
} mt_raw_reloc_t;

struct tr_mt_snap {
    atomic_int refcnt;
    int32_t img_slot;
    int32_t bank_idx;
    int32_t env_mode;
    size_t img_end;
    size_t scan_end;
    uint32_t n_pages;
    uint32_t *page_idx;
    uint8_t *page_data;
    uint32_t n_extra_reloc;
    uint64_t *extra_reloc;
    uint32_t n_raw_reloc;
    mt_raw_reloc_t *raw_reloc;
    te_track tr;
    tr_prog_state_t prog;
    tr_boss_state_t boss;
    int32_t steps;
    int32_t horizon_base;
    int32_t ticks;
    int32_t done;
    int32_t err;
    int32_t fresh;
    float obs[TR_PROG_OBS];
    float critic_obs[TR_PROG_CRITIC_OBS];
    float info[TE_INFO];
};

typedef struct mt_group mt_group_t;

typedef struct {
    struct tr_mt_pool *pool;
    int slot;
} mt_worker_arg_t;

struct mt_group {
    _Alignas(64) atomic_uint active_gen; /* current job generation (0 = none yet) */
    _Alignas(64) atomic_int remaining;
    _Alignas(64) atomic_uint fin;
    _Alignas(64) atomic_ullong job_max; /* slowest env of the current job (ns) */
    uint32_t host_gen;
    uint64_t t_kick;
    _Alignas(64) int32_t start;
    int32_t end;
    int32_t count;
    int op;
    const int32_t *actions;
    const int32_t *seeds;
    struct tr_mt_pool *pool;
};

struct tr_mt_pool {
    tr_mt_cfg_t cfg;
    int32_t n_envs;
    int32_t n_groups;
    int32_t tpg;
    int32_t n_images;
    int32_t bank_idx[TR_MT_MAX_SCENARIOS];
    mt_env_t *envs;
    atomic_uint *claim; /* [n_envs] generation that claimed the env */
    int32_t *env_group; /* [n_envs] group index of env i */
    mt_group_t *groups;
    int32_t group_start[TR_MT_MAX_GROUPS + 1];
    _Alignas(64) atomic_uint work_seq;
    _Alignas(64) atomic_int total_queued;
    atomic_int stop;
    atomic_int failed;
    pthread_t *workers;
    mt_worker_arg_t *wargs;
    int32_t n_workers;
    /* stagers */
    /* Spare worlds (q_mu): `ready[k]` holds clean ones for image k (a stack),
     * `dirty` the finished worlds waiting for a stager (a ring).
     * n_spares worlds circulate between the two. */
    pthread_mutex_t q_mu;
    pthread_cond_t q_cv;
    int32_t n_spares;
    mt_world_t *ready[TR_MT_MAX_SCENARIOS];
    int32_t n_ready[TR_MT_MAX_SCENARIOS];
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

typedef struct {
    mt_image_t img;
    int valid;
} mt_bank_slot_t;

static mt_bank_slot_t g_bank[TR_MT_MAX_SCENARIOS];
static pthread_mutex_t g_img_mu = PTHREAD_MUTEX_INITIALIZER;
static size_t g_off_sim;
static size_t g_off_ck;
static size_t g_off_arena;
static int g_env_mode;
static int32_t g_prog_max_ticks;
static int32_t g_skip_light; /* the creating pool's cfg.skip_light, set at image load */
static int32_t g_boss_type;  /* the creating pool's cfg.boss_type (env_mode 2) */
static char g_mt_err[8192];

static const mt_image_t *mt_bank_img(const tr_mt_pool_t *p, int32_t slot)
{
    return &g_bank[p->bank_idx[slot]].img;
}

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
    sim->rl_skip_light = g_skip_light ? 1 : 0;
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
    if (g_env_mode == TR_MT_MODE_PROGRESSION) {
        tr_prog_state_t st_tmp;
        if (tr_prog_setup(sim, ck, &st_tmp, g_prog_max_ticks) != TR_TICK_OK) {
            mt_fail("prog setup failed: %s", sim->err);
            return -1;
        }
    } else if (g_env_mode == TR_MT_MODE_BOSS) {
        /* The image carries the boss-mode sim setup (client frame, frozen
         * tile updates, no natural spawns); every episode start spawns the
         * boss in its own clone. */
        tr_boss_state_t st_tmp;
        uint32_t fl = TR_BOSS_F_NO_SPAWN | (g_client ? 0u : TR_BOSS_F_NO_CLIENT);
        if (tr_boss_setup_ex(sim, ck, &st_tmp, g_boss_type, 100, g_prog_max_ticks, fl)
            != TR_TICK_OK) {
            mt_fail("boss setup failed: %s", sim->err);
            return -1;
        }
    } else {
        if (te_setup(sim, ck) < 0) {
            mt_fail("setup failed: %s", sim->err);
            return -1;
        }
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

static void mt_bind(mt_world_t *w, uint8_t *base, int32_t img_slot)
{
    w->base = base;
    w->sim = base ? (tr_tick_sim_t *)(void *)(base + g_off_sim) : NULL;
    w->img_slot = img_slot;
}

static int mt_clone(const mt_image_t *im, int32_t img_slot, mt_world_t *w)
{
    void *p = mmap(NULL, MT_REG, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_NORESERVE, im->fd, 0);
    if (p == MAP_FAILED)
        return -1;
    mt_relocate(im, (uint8_t *)p);
    mt_bind(w, (uint8_t *)p, img_slot);
    return 0;
}

static int mt_reset_world(const mt_image_t *im, mt_world_t *w)
{
    if (madvise(w->base, MT_REG, MADV_DONTNEED) != 0)
        return -1;
    mt_relocate(im, w->base);
    return 0;
}

static void mt_drop(mt_world_t *w)
{
    if (w->base)
        munmap(w->base, MT_REG);
    mt_bind(w, NULL, -1);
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

static int32_t mt_count_item(const tr_tick_player_t *pl, int32_t type)
{
    int i;
    int32_t n = 0;
    for (i = 0; i < 58; i++) {
        if (pl->inventory[i].type == type && pl->inventory[i].stack > 0)
            n += pl->inventory[i].stack;
    }
    return n;
}

static void mt_prog_fill_info(const tr_tick_sim_t *sim, const tr_prog_state_t *st,
                              float info[TE_INFO], float step_rew, int dead, int err,
                              int32_t ticks)
{
    const tr_tick_player_t *pl = &sim->players[0];
    info[0] = step_rew;
    info[1] = (float)st->milestones;
    info[2] = (pl->position.x + (float)pl->width * 0.5f) / 16.0f;
    info[3] = (pl->position.y + (float)pl->height * 0.5f) / 16.0f;
    info[4] = (float)pl->stat_life;
    info[5] = (float)pl->stat_life_max2;
    info[6] = dead ? 1.0f : 0.0f;
    info[7] = (float)st->prev_wood;
    info[8] = (float)st->prev_stone;
    info[9] = (float)st->prev_ore;
    info[10] = (float)mt_count_item(pl, 36); /* Work Bench */
    info[11] = (float)mt_count_item(pl, 33); /* Furnace */
    info[12] = (float)st->kills;
    info[13] = err ? 1.0f : 0.0f;
    info[14] = (float)ticks;
    info[15] = (float)sim->world.time;
    info[16] = sim->world.day_time ? 1.0f : 0.0f;
    info[17] = (float)pl->selected_item;
    info[18] = (float)st->last_craft_item;
    info[19] = (float)mt_count_item(pl, 8);  /* Torch */
    info[20] = (float)mt_count_item(pl, 23); /* Gel */
    info[21] = (float)mt_count_item(pl, 2);  /* Dirt */
    info[22] = (float)(mt_count_item(pl, 22) + mt_count_item(pl, 704)); /* Iron/Lead Bar */
    info[23] = (float)__builtin_popcount(st->milestones);
}

/* TR_MT_MODE_BOSS info layout (mt_env.h; TR_BOSS_I_*). */
static void mt_boss_fill_info(const tr_tick_sim_t *sim, const tr_boss_state_t *st,
                              float info[TE_INFO], float step_rew, int dead, int err,
                              int32_t ticks)
{
    const tr_tick_player_t *pl = &sim->players[0];
    int32_t lmax = 0;
    int32_t parts = 0;
    int32_t life = tr_boss_life(sim, st->boss_type, &lmax, &parts);
    int32_t main = tr_boss_main_slot(sim, st->boss_type);
    int32_t denom = st->boss_life_max > 0 ? st->boss_life_max : lmax;
    info[0] = step_rew;
    info[1] = 0.0f;
    info[2] = (pl->position.x + (float)pl->width * 0.5f) / 16.0f;
    info[3] = (pl->position.y + (float)pl->height * 0.5f) / 16.0f;
    info[4] = (float)pl->stat_life;
    info[5] = (float)pl->stat_life_max2;
    info[6] = dead ? 1.0f : 0.0f;
    if (main >= 0) {
        const tr_tick_npc_t *q = &sim->npcs[main];
        info[7] = (q->position.x + (float)q->width * 0.5f) / 16.0f;
        info[8] = (q->position.y + (float)q->height * 0.5f) / 16.0f;
    } else {
        info[7] = 0.0f;
        info[8] = 0.0f;
    }
    info[9] = (float)st->dmg_taken;
    info[10] = st->outcome == TR_BOSS_OUT_KILL ? 1.0f : 0.0f;
    info[11] = (parts > 0 && denom > 0) ? (float)life / (float)denom : 0.0f;
    info[12] = (float)st->dmg_dealt;
    info[13] = err ? 1.0f : 0.0f;
    info[14] = (float)ticks;
    info[15] = (float)sim->world.time;
    info[16] = sim->world.day_time ? 1.0f : 0.0f;
    info[17] = (float)pl->selected_item;
    info[18] = (float)st->minion_kills;
    info[19] = (float)st->grapples;
    info[20] = (float)st->heals;
    info[21] = (float)parts;
    info[22] = (float)st->outcome;
    info[23] = (float)st->hp_pct;
}

static void mt_episode_start(tr_mt_pool_t *p, mt_env_t *e, int32_t seed)
{
    tr_tick_sim_t *sim = e->cur.sim;
    sim->rl_liquid_radius = p->cfg.liquid_radius;
    sim->rl_skip_dust = p->cfg.skip_dust ? 1 : 0;
    sim->rl_skip_dirty = p->cfg.skip_dirty ? 1 : 0;
    sim->rl_skip_light = p->cfg.skip_light ? 1 : 0;
    if (sim->ck)
        sim->ck->skip_dirty = sim->rl_skip_dirty ? 1 : 0;
    if (p->cfg.env_mode == TR_MT_MODE_PROGRESSION) {
        if (tr_prog_setup(sim, sim->ck, &e->prog,
                          p->cfg.max_steps * p->cfg.frame_skip) != TR_TICK_OK) {
            atomic_store(&p->failed, 1);
        }
        tr_prog_set_stall_ticks(&e->prog, p->cfg.stall_steps * p->cfg.frame_skip);
        if (seed != 0)
            tr_rng_stream_seed(&sim->main_rand, seed);
        tr_prog_observe_actor(sim, &e->prog, e->obs);
        tr_prog_observe_critic(sim, &e->prog, e->critic_obs);
        mt_prog_fill_info(sim, &e->prog, e->info, 0.0f, 0, 0, 0);
    } else if (p->cfg.env_mode == TR_MT_MODE_BOSS) {
        /* Seed first so the boss spawn (NPC.SpawnOnPlayer draws) varies
         * with the episode seed. */
        uint32_t fl = (p->cfg.eval_mode ? TR_BOSS_F_EVAL : 0u)
                    | (p->cfg.client ? 0u : TR_BOSS_F_NO_CLIENT);
        if (seed != 0)
            tr_rng_stream_seed(&sim->main_rand, seed);
        if (tr_boss_setup_ex(sim, sim->ck, &e->boss, p->cfg.boss_type, p->cfg.boss_hp_pct,
                             p->cfg.max_steps * p->cfg.frame_skip, fl) != TR_TICK_OK) {
            atomic_store(&p->failed, 1);
        }
        tr_boss_observe_actor(sim, &e->boss, e->obs);
        tr_boss_observe_critic(sim, &e->boss, e->critic_obs);
        mt_boss_fill_info(sim, &e->boss, e->info, 0.0f, 0, 0, 0);
    } else {
        if (seed != 0)
            tr_rng_stream_seed(&sim->main_rand, seed);
        sim->main_rand.verify = 0;
        sim->main_rand.calls = NULL;
        track_init(sim, &e->tr);
        observe(sim, e->obs, e->info, 0, 0, 0);
        e->info[7] = e->info[8] = e->info[9] = e->info[21] = 0.0f;
    }
    e->steps = 0;
    e->horizon_base = 0;
    e->ticks = 0;
    e->done = 0;
    e->err = 0;
    e->fresh = 1;
}

static void mt_episode_step(const tr_mt_pool_t *p, mt_env_t *e, const int32_t *act)
{
    tr_tick_sim_t *sim = e->cur.sim;
    if (p->cfg.env_mode == TR_MT_MODE_PROGRESSION) {
        int32_t tick_act[TR_PROG_ACT];
        float step_rew = 0.0f;
        int dead = 0;
        int err = 0;
        int32_t k;
        memcpy(tick_act, act, sizeof(tick_act));
        for (k = 0; k < p->cfg.frame_skip; k++) {
            int rc;
            if (k > 0)
                tick_act[5] = TR_PROG_CRAFT_NONE;
            rc = tr_prog_step(sim, &e->prog, tick_act);
            e->ticks++;
            if (rc != TR_TICK_OK) {
                err = rc == TR_TICK_ERR_UNIMPLEMENTED ? 1 : 2;
                break;
            }
            step_rew += tr_prog_reward(sim, &e->prog, 1);
            if (te_dead(sim)) {
                dead = 1;
                break;
            }
        }
        e->steps++;
        e->fresh = 0;
        tr_prog_observe_actor(sim, &e->prog, e->obs);
        tr_prog_observe_critic(sim, &e->prog, e->critic_obs);
        e->err = err;
        mt_prog_fill_info(sim, &e->prog, e->info, step_rew, dead, err, e->ticks);
        if (err || dead || e->steps - e->horizon_base >= p->cfg.max_steps
            || (!err && tr_prog_done(sim, &e->prog)))
            e->done = 1;
        return;
    }
    if (p->cfg.env_mode == TR_MT_MODE_BOSS) {
        float step_rew = 0.0f;
        int dead = 0;
        int err = 0;
        int32_t k;
        for (k = 0; k < p->cfg.frame_skip; k++) {
            int rc = tr_boss_step(sim, &e->boss, act);
            e->ticks++;
            if (rc != TR_TICK_OK) {
                err = rc == TR_TICK_ERR_UNIMPLEMENTED ? 1 : 2;
                break;
            }
            step_rew += tr_boss_reward(sim, &e->boss);
            if (te_dead(sim) || e->boss.outcome == TR_BOSS_OUT_DEATH) {
                dead = 1;
                break;
            }
            if (e->boss.outcome != TR_BOSS_RUNNING)
                break;
        }
        e->steps++;
        e->fresh = 0;
        tr_boss_observe_actor(sim, &e->boss, e->obs);
        tr_boss_observe_critic(sim, &e->boss, e->critic_obs);
        e->err = err;
        mt_boss_fill_info(sim, &e->boss, e->info, step_rew, dead, err, e->ticks);
        /* Kill, death and despawn end the fight (TIMEOUT coincides with max_steps). */
        if (err || dead || e->boss.outcome != TR_BOSS_RUNNING
            || e->steps - e->horizon_base >= p->cfg.max_steps)
            e->done = 1;
        return;
    }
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
    if (err || dead || won || e->steps - e->horizon_base >= p->cfg.max_steps)
        e->done = 1;
}

/* Queue world W for a stager (caller holds q_mu). */
static void mt_dirty_push(tr_mt_pool_t *p, mt_world_t w)
{
    p->dirty[(p->dirty_head + p->dirty_len) % p->n_spares] = w;
    p->dirty_len++;
    pthread_cond_signal(&p->q_cv);
}

/* Take a clean spare world (preferring NEXT_SLOT) in exchange for CUR.
 * Updates *img_slot_io on swap. Returns 0 when none is ready. */
static int mt_swap_spare(tr_mt_pool_t *p, mt_world_t *cur, int32_t old_slot, int32_t next_slot,
                         int32_t *img_slot_io)
{
    int ok = 0;
    if (p->n_spares <= 0)
        return 0;
    pthread_mutex_lock(&p->q_mu);
    if (p->n_ready[next_slot] > 0) {
        mt_world_t old = *cur;
        old.img_slot = old_slot;
        *cur = p->ready[next_slot][--p->n_ready[next_slot]];
        *img_slot_io = next_slot;
        mt_dirty_push(p, old);
        ok = 1;
    } else if (next_slot != old_slot && p->n_ready[old_slot] > 0) {
        mt_world_t old = *cur;
        old.img_slot = old_slot;
        *cur = p->ready[old_slot][--p->n_ready[old_slot]];
        *img_slot_io = old_slot;
        mt_dirty_push(p, old);
        ok = 1;
    }
    pthread_mutex_unlock(&p->q_mu);
    return ok;
}

static void mt_save_term(mt_env_t *e);

static int mt_restore_snap_into_env(tr_mt_pool_t *p, mt_env_t *e, const tr_mt_snap_t *snap)
{
    const mt_image_t *im;
    uint64_t dst_delta;
    tr_tick_sim_t *sim;
    uint32_t k;
    if (!p || !e || !snap)
        return -1;
    if (snap->img_slot < 0 || snap->img_slot >= p->n_images)
        return -1;
    if (p->bank_idx[snap->img_slot] != snap->bank_idx || p->cfg.env_mode != snap->env_mode)
        return -1;
    im = mt_bank_img(p, snap->img_slot);
    if (e->img_slot != snap->img_slot || !e->cur.base) {
        void *mp;
        mt_drop(&e->cur);
        mp = mmap(NULL, MT_REG, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_NORESERVE, im->fd, 0);
        if (mp == MAP_FAILED)
            return -1;
        mt_bind(&e->cur, (uint8_t *)mp, snap->img_slot);
        e->img_slot = snap->img_slot;
    } else {
        if (madvise(e->cur.base, MT_REG, MADV_DONTNEED) != 0)
            return -1;
    }
    for (k = 0; k < snap->n_pages; k++) {
        memcpy(e->cur.base + (size_t)snap->page_idx[k] * MT_PAGE,
               snap->page_data + (size_t)k * MT_PAGE, MT_PAGE);
    }
    mt_relocate(im, e->cur.base);
    for (k = 0; k < snap->n_raw_reloc; k++) {
        uint64_t *w = (uint64_t *)(void *)(e->cur.base + snap->raw_reloc[k].off);
        *w = snap->raw_reloc[k].val;
    }
    dst_delta = (uint64_t)(uintptr_t)e->cur.base - (uint64_t)(uintptr_t)im->base;
    for (k = 0; k < snap->n_extra_reloc; k++) {
        uint64_t *w = (uint64_t *)(void *)(e->cur.base + snap->extra_reloc[k]);
        *w += dst_delta;
    }
    sim = e->cur.sim;
    sim->rl_liquid_radius = p->cfg.liquid_radius;
    sim->rl_skip_dust = p->cfg.skip_dust ? 1 : 0;
    sim->rl_skip_dirty = p->cfg.skip_dirty ? 1 : 0;
    sim->rl_skip_light = p->cfg.skip_light ? 1 : 0;
    if (sim->ck)
        sim->ck->skip_dirty = sim->rl_skip_dirty ? 1 : 0;
    e->tr = snap->tr;
    e->prog = snap->prog;
    e->boss = snap->boss;
    e->steps = snap->steps;
    e->horizon_base = snap->horizon_base;
    e->ticks = snap->ticks;
    e->done = 0;
    e->err = 0;
    e->fresh = 1;
    memcpy(e->obs, snap->obs, sizeof(e->obs));
    memcpy(e->critic_obs, snap->critic_obs, sizeof(e->critic_obs));
    memcpy(e->info, snap->info, sizeof(e->info));
    return 0;
}

/* A fresh episode in env i: rotate to the next scenario and swap in a staged
 * spare world, or reset the current world in place when no spare is ready. */
static void mt_new_episode(tr_mt_pool_t *p, mt_env_t *e, int32_t i, int32_t seed)
{
    uint64_t t0 = mt_ns();
    uint64_t dt;
    int32_t old_slot = e->img_slot;
    int32_t next_slot = p->n_images > 1 ? (old_slot + 1) % p->n_images : old_slot;
    (void)i;
    if (e->armed_snap) {
        if (mt_restore_snap_into_env(p, e, e->armed_snap) != 0)
            atomic_store(&p->failed, 1);
        /* A Go-Explore start gets a full fresh max_steps horizon: a cell
         * captured late in its episode would otherwise end within a few
         * steps (or immediately) of the restore. The done tests count steps
         * from horizon_base, so e->steps (tr_mt_env_steps) keeps the
         * snapshot's value; the prog / boss tick clocks (critic time left,
         * boss timeout) restart. Only here, not in
         * tr_mt_snapshot_restore_now, which restores the exact state. */
        e->horizon_base = e->steps;
        e->prog.ticks = 0;
        /* ... and a fresh stall window to unlock the next milestone. */
        e->prog.ticks_since_milestone = 0;
        e->boss.ticks = 0;
        if (seed != 0 && e->cur.sim)
            tr_rng_stream_seed(&e->cur.sim->main_rand, seed);
        e->episode++;
        dt = mt_ns() - t0;
        atomic_fetch_add_explicit(&p->st_resets, 1, memory_order_relaxed);
        atomic_fetch_add_explicit(&p->st_reset_ns, dt, memory_order_relaxed);
        mt_stat_max(&p->st_reset_max, dt);
        return;
    }
    if (mt_swap_spare(p, &e->cur, old_slot, next_slot, &e->img_slot)) {
        atomic_fetch_add_explicit(&p->st_swap, 1, memory_order_relaxed);
    } else {
        if (next_slot != old_slot) {
            mt_drop(&e->cur);
            if (mt_clone(mt_bank_img(p, next_slot), next_slot, &e->cur) != 0)
                atomic_store(&p->failed, 1);
            e->img_slot = next_slot;
        } else {
            if (mt_reset_world(mt_bank_img(p, old_slot), &e->cur) != 0)
                atomic_store(&p->failed, 1);
        }
        atomic_fetch_add_explicit(&p->st_sync, 1, memory_order_relaxed);
    }
    e->episode++;
    mt_episode_start(p, e, seed);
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
        rc = w.base ? mt_reset_world(mt_bank_img(p, w.img_slot), &w)
                    : mt_clone(mt_bank_img(p, w.img_slot), w.img_slot, &w);
        atomic_fetch_add_explicit(&p->st_stage_ns, mt_ns() - t0, memory_order_relaxed);
        pthread_mutex_lock(&p->q_mu);
        if (rc == 0) {
            p->ready[w.img_slot][p->n_ready[w.img_slot]++] = w;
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

static void mt_save_term(mt_env_t *e)
{
    memcpy(e->term_info, e->info, sizeof(e->info));
    e->term_done = e->done;
    e->term_err = e->err;
    e->term_steps = e->steps;
}

static void mt_copy_group_out(const tr_mt_pool_t *p, const mt_group_t *g, float *obs_out,
                              float *critic_out, float *info_out, int32_t *done_out,
                              int32_t *err_out, int32_t *steps_out)
{
    int32_t i;
    size_t obs_dim;
    int copy_critic;
    if (!obs_out && !critic_out && !info_out && !done_out && !err_out && !steps_out)
        return;
    obs_dim = (size_t)tr_mt_obs_dim(p);
    copy_critic = (critic_out != NULL && tr_mt_critic_dim(p) > 0);
    for (i = g->start; i < g->end; i++) {
        const mt_env_t *e = &p->envs[i];
        if (obs_out)
            memcpy(obs_out + (size_t)i * obs_dim, e->obs, obs_dim * sizeof(float));
        if (copy_critic)
            memcpy(critic_out + (size_t)i * TR_PROG_CRITIC_OBS, e->critic_obs,
                   sizeof(e->critic_obs));
        if (info_out)
            memcpy(info_out + (size_t)i * TE_INFO, e->term_info, sizeof(e->term_info));
        if (done_out)
            done_out[i] = e->term_done;
        if (err_out)
            err_out[i] = e->term_err;
        if (steps_out)
            steps_out[i] = e->term_steps;
    }
}

static void mt_do_env(mt_group_t *g, int32_t i)
{
    tr_mt_pool_t *p = g->pool;
    mt_env_t *e = &p->envs[i];
    int32_t seed = g->seeds ? g->seeds[i] : 0;
    switch (g->op) {
    case MT_OP_INIT: {
        int32_t slot = i % p->n_images;
        e->img_slot = slot;
        if (mt_clone(mt_bank_img(p, slot), slot, &e->cur) != 0) {
            atomic_store(&p->failed, 1);
            return;
        }
        /* The first n_spares envs each clone one spare world, in parallel. */
        for (int32_t k = i; k < p->n_spares; k += p->n_envs) {
            int32_t s_slot = k % p->n_images;
            mt_world_t w;
            if (mt_clone(mt_bank_img(p, s_slot), s_slot, &w) != 0) {
                atomic_store(&p->failed, 1);
                return;
            }
            pthread_mutex_lock(&p->q_mu);
            p->ready[s_slot][p->n_ready[s_slot]++] = w;
            pthread_mutex_unlock(&p->q_mu);
        }
        e->episode = 0;
        mt_episode_start(p, e, mt_initial_seed(p, i, 0));
        mt_save_term(e);
        return;
    }
    case MT_OP_RESET:
        if (!e->fresh || e->done)
            mt_new_episode(p, e, i, mt_initial_seed(p, i, e->episode + 1));
        mt_save_term(e);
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
        mt_save_term(e);
    } else {
        mt_episode_step(p, e, g->actions + (size_t)i * TE_ACT);
        mt_save_term(e);
        if (e->done)
            mt_new_episode(p, e, i, seed);
    }
}

/* ---- group job dispatch ---------------------------------------------- */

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

static int mt_claim(tr_mt_pool_t *p, int32_t i, uint32_t gen)
{
    unsigned int want = gen - 1u;
    atomic_uint *c = &p->claim[i];
    if (atomic_load_explicit(c, memory_order_relaxed) != want)
        return 0;
    return atomic_compare_exchange_strong_explicit(c, &want, gen, memory_order_acq_rel,
                                                   memory_order_relaxed);
}

/* Try to claim and execute one env from group G (called by wait_group caller). */
static int mt_try_group_step(tr_mt_pool_t *p, mt_group_t *g)
{
    uint32_t gen = atomic_load_explicit(&g->active_gen, memory_order_acquire);
    int32_t i;
    if (gen == 0 || atomic_load_explicit(&g->remaining, memory_order_relaxed) <= 0)
        return 0;
    for (i = g->start; i < g->end; i++) {
        if (atomic_load_explicit(&g->remaining, memory_order_relaxed) <= 0)
            return 0;
        if (mt_claim(p, i, gen)) {
            atomic_fetch_sub_explicit(&p->total_queued, 1, memory_order_relaxed);
            mt_do_env_timed(g, i, gen);
            return 1;
        }
    }
    return 0;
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
    tr_mt_pool_t *p = wa->pool;
    int slot = wa->slot;
    int32_t nw = p->n_workers > 0 ? p->n_workers : 1;
    uint32_t seen = atomic_load_explicit(&p->work_seq, memory_order_acquire);
    for (;;) {
        int did = 0;
        if (atomic_load_explicit(&p->stop, memory_order_acquire))
            return NULL;
        if (atomic_load_explicit(&p->total_queued, memory_order_acquire) > 0) {
            int32_t i;
            int32_t k;
            /* Pass 1: home stripe across all envs (keeps env i in this core's cache). */
            for (i = slot; i < p->n_envs; i += nw) {
                mt_group_t *g = &p->groups[p->env_group[i]];
                uint32_t gen = atomic_load_explicit(&g->active_gen, memory_order_acquire);
                if (gen == 0 || atomic_load_explicit(&g->remaining, memory_order_relaxed) <= 0)
                    continue;
                if (mt_claim(p, i, gen)) {
                    atomic_fetch_sub_explicit(&p->total_queued, 1, memory_order_relaxed);
                    mt_do_env_timed(g, i, gen);
                    did = 1;
                }
            }
            /* Pass 2: steal any unclaimed env from any active group. */
            for (k = 0; k < p->n_groups; k++) {
                int32_t gi = (slot + k) % p->n_groups;
                mt_group_t *g = &p->groups[gi];
                uint32_t gen = atomic_load_explicit(&g->active_gen, memory_order_acquire);
                if (gen == 0 || atomic_load_explicit(&g->remaining, memory_order_relaxed) <= 0)
                    continue;
                for (i = g->start; i < g->end; i++) {
                    if (atomic_load_explicit(&g->remaining, memory_order_relaxed) <= 0)
                        break;
                    if (mt_claim(p, i, gen)) {
                        atomic_fetch_sub_explicit(&p->total_queued, 1, memory_order_relaxed);
                        mt_do_env_timed(g, i, gen);
                        did = 1;
                    }
                }
            }
        }
        if (did) {
            seen = atomic_load_explicit(&p->work_seq, memory_order_acquire);
            continue;
        }
        if (atomic_load_explicit(&p->total_queued, memory_order_acquire) > 0)
            continue;
        seen = mt_await_change(&p->work_seq, seen, p->cfg.spin_us);
    }
}

static void mt_submit_op(tr_mt_pool_t *p, int group_id, int op, const int32_t *actions,
                         const int32_t *seeds)
{
    mt_group_t *g = &p->groups[group_id];
    uint32_t ng;
    g->op = op;
    g->actions = actions;
    g->seeds = seeds;
    atomic_store_explicit(&g->remaining, g->count, memory_order_relaxed);
    atomic_store_explicit(&g->job_max, 0, memory_order_relaxed);
    g->t_kick = mt_ns();
    ng = ++g->host_gen;
    atomic_store_explicit(&g->active_gen, ng, memory_order_release);
    atomic_fetch_add_explicit(&p->total_queued, g->count, memory_order_acq_rel);
    atomic_fetch_add_explicit(&p->work_seq, 1u, memory_order_release);
    if (p->n_workers > 0)
        mt_futex_wake(&p->work_seq, INT_MAX);
}

static void mt_wait_group_internal(tr_mt_pool_t *p, int group_id)
{
    mt_group_t *gr = &p->groups[group_id];
    uint32_t want = gr->host_gen;
    uint32_t f;
    while ((f = atomic_load_explicit(&gr->fin, memory_order_acquire)) != want) {
        if (mt_try_group_step(p, gr))
            continue;
        f = atomic_load_explicit(&gr->fin, memory_order_acquire);
        if (f == want)
            break;
        mt_await_change(&gr->fin, f, p->cfg.spin_us);
    }
    if (gr->op == MT_OP_STEP) {
        atomic_fetch_add_explicit(&p->st_jobs, 1, memory_order_relaxed);
        atomic_fetch_add_explicit(&p->st_job_ns, mt_ns() - gr->t_kick, memory_order_relaxed);
        atomic_fetch_add_explicit(&p->st_env_max_ns,
                                  atomic_load_explicit(&gr->job_max, memory_order_relaxed),
                                  memory_order_relaxed);
    }
}

static void mt_run(tr_mt_pool_t *p, int g0, int g1, int op, const int32_t *actions,
                   const int32_t *seeds, float *obs_out, float *critic_out, float *info_out,
                   int32_t *done_out, int32_t *err_out, int32_t *steps_out)
{
    int g;
    for (g = g0; g < g1; g++)
        mt_submit_op(p, g, op, actions, seeds);
    for (g = g0; g < g1; g++) {
        mt_wait_group_internal(p, g);
        mt_copy_group_out(p, &p->groups[g], obs_out, critic_out, info_out, done_out, err_out,
                          steps_out);
    }
}

/* ---- public API ------------------------------------------------------ */

/* Progression (433 actor) and boss (415 actor) modes share the 32 critic
 * layout. */
static int mt_prog_layout(const tr_mt_pool_t *p)
{
    return p && (p->cfg.env_mode == TR_MT_MODE_PROGRESSION || p->cfg.env_mode == TR_MT_MODE_BOSS);
}

int tr_mt_obs_dim(const tr_mt_pool_t *p)
{
    if (p && p->cfg.env_mode == TR_MT_MODE_PROGRESSION)
        return TR_PROG_OBS;
    if (p && p->cfg.env_mode == TR_MT_MODE_BOSS)
        return TR_BOSS_OBS;
    return TR_MT_OBS;
}

int tr_mt_critic_dim(const tr_mt_pool_t *p)
{
    return mt_prog_layout(p) ? TR_PROG_CRITIC_OBS : 0;
}

int tr_mt_info_dim(const tr_mt_pool_t *p)
{
    (void)p;
    return TR_MT_INFO;
}

int tr_mt_act_dim(const tr_mt_pool_t *p)
{
    (void)p;
    return TR_MT_ACT;
}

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
    cfg->env_mode = TR_MT_MODE_COMBAT;
    cfg->liquid_radius = 0;
    cfg->skip_dust = 0;
    cfg->skip_dirty = 0;
    cfg->skip_light = 0;
    cfg->boss_type = TR_BOSS_KING_SLIME;
    cfg->boss_hp_pct = 100;
}

int tr_mt_group_of(const tr_mt_pool_t *p, int i)
{
    return (int)((int64_t)i * p->n_groups / p->n_envs);
}

int tr_mt_group_start(const tr_mt_pool_t *p, int g)
{
    return p->group_start[g];
}

static int mt_contains_ci(const char *hay, const char *needle)
{
    size_t nlen = strlen(needle);
    size_t i;
    if (!hay || nlen == 0)
        return 0;
    for (i = 0; hay[i]; i++) {
        size_t j = 0;
        while (j < nlen && hay[i + j]
               && tolower((unsigned char)hay[i + j]) == tolower((unsigned char)needle[j]))
            j++;
        if (j == nlen)
            return 1;
    }
    return 0;
}

static int mt_span_has_holdout_seed(const char *s, size_t len)
{
    size_t i = 0;
    while (i < len) {
        if (isdigit((unsigned char)s[i])) {
            size_t j = i;
            uint64_t val = 0;
            while (j < len && isdigit((unsigned char)s[j])) {
                if (val <= (uint64_t)100000)
                    val = val * (uint64_t)10 + (uint64_t)(unsigned char)(s[j] - '0');
                j++;
            }
            if (j - i <= 6 && val >= (uint64_t)10001 && val <= (uint64_t)10999)
                return 1;
            i = j;
        } else {
            i++;
        }
    }
    return 0;
}

static int mt_is_holdout_path(const char *path)
{
    size_t len;
    size_t end;
    size_t comp_start;
    int comps = 0;
    if (!path || !path[0])
        return 0;
    if (mt_contains_ci(path, "holdout"))
        return 1;
    len = strlen(path);
    end = len;
    while (end > 0 && path[end - 1] == '/')
        end--;
    /* Check basename, parent directory, and grandparent (for .../s10001/scenario). */
    while (end > 0 && comps < 3) {
        comp_start = end;
        while (comp_start > 0 && path[comp_start - 1] != '/')
            comp_start--;
        if (mt_span_has_holdout_seed(path + comp_start, end - comp_start))
            return 1;
        comps++;
        end = comp_start;
        while (end > 0 && path[end - 1] == '/')
            end--;
    }
    return 0;
}

static void mt_bank_release(const int32_t *bank_idx, int32_t n_images)
{
    int32_t k;
    pthread_mutex_lock(&g_img_mu);
    for (k = 0; k < n_images; k++) {
        int32_t idx = bank_idx[k];
        if (idx >= 0 && idx < TR_MT_MAX_SCENARIOS && g_bank[idx].valid
            && --g_bank[idx].img.refs == 0) {
            mt_image_free(&g_bank[idx].img);
            g_bank[idx].valid = 0;
        }
    }
    pthread_mutex_unlock(&g_img_mu);
}

static int mt_bank_acquire(const tr_mt_cfg_t *c, const char *const *paths, int32_t n_paths,
                           int32_t *out_idx, int32_t *out_n_images)
{
    int32_t i;
    int32_t n_unique = 0;
    int32_t newly_reffed[TR_MT_MAX_SCENARIOS];
    int32_t n_new = 0;
    pthread_mutex_lock(&g_img_mu);
    for (i = 0; i < TR_MT_MAX_SCENARIOS; i++) {
        if (!g_bank[i].valid || g_bank[i].img.refs <= 0)
            continue;
        if (g_bank[i].img.client != c->client || g_bank[i].img.tile_updates != c->tile_updates
            || g_bank[i].img.arena != c->arena || g_bank[i].img.player_full != c->player_full
            || g_bank[i].img.env_mode != c->env_mode) {
            pthread_mutex_unlock(&g_img_mu);
            mt_fail("a live pool in this process uses another option set (%s); "
                    "destroy it first",
                    g_bank[i].img.scenario);
            return -1;
        }
    }
    g_off_sim = mt_rup(sizeof(mt_hdr_t), MT_PAGE);
    g_off_ck = g_off_sim + mt_rup(sizeof(tr_tick_sim_t), MT_PAGE);
    g_off_arena = g_off_ck + mt_rup(sizeof(tr_tick_checkpoint_t), MT_PAGE);
    /* tick_env.c's options are process globals read by te_setup / te_tick. */
    g_client = c->client;
    g_tile_updates = c->tile_updates;
    g_arena = c->arena;
    g_player_full = c->player_full;
    g_env_mode = c->env_mode;
    g_prog_max_ticks = c->max_steps * c->frame_skip;
    g_skip_light = c->skip_light;
    g_boss_type = c->boss_type;

    for (i = 0; i < n_paths; i++) {
        const char *input = paths[i];
        int32_t found = -1;
        int32_t k;
        for (k = 0; k < TR_MT_MAX_SCENARIOS; k++) {
            if (g_bank[k].valid && strcmp(g_bank[k].img.scenario, input) == 0
                && g_bank[k].img.client == c->client
                && g_bank[k].img.tile_updates == c->tile_updates
                && g_bank[k].img.arena == c->arena
                && g_bank[k].img.player_full == c->player_full
                && g_bank[k].img.env_mode == c->env_mode) {
                found = k;
                break;
            }
        }
        if (found >= 0) {
            int already = 0;
            for (k = 0; k < n_unique; k++) {
                if (out_idx[k] == found) {
                    already = 1;
                    break;
                }
            }
            if (!already) {
                g_bank[found].img.refs++;
                newly_reffed[n_new++] = found;
                out_idx[n_unique++] = found;
            }
            continue;
        }
        /* Find an empty or unreferenced bank slot. */
        for (k = 0; k < TR_MT_MAX_SCENARIOS; k++) {
            if (!g_bank[k].valid) {
                found = k;
                break;
            }
        }
        if (found < 0) {
            for (k = 0; k < TR_MT_MAX_SCENARIOS; k++) {
                if (g_bank[k].valid && g_bank[k].img.refs == 0) {
                    mt_image_free(&g_bank[k].img);
                    g_bank[k].valid = 0;
                    found = k;
                    break;
                }
            }
        }
        if (found < 0) {
            pthread_mutex_unlock(&g_img_mu);
            mt_bank_release(newly_reffed, n_new);
            mt_fail("scenario image bank full (max %d)%s", NULL);
            return -1;
        }
        memset(&g_bank[found], 0, sizeof(g_bank[found]));
        if (mt_image_build(&g_bank[found].img, input) != 0) {
            pthread_mutex_unlock(&g_img_mu);
            mt_bank_release(newly_reffed, n_new);
            return -1;
        }
        snprintf(g_bank[found].img.scenario, sizeof(g_bank[found].img.scenario), "%s", input);
        g_bank[found].img.client = c->client;
        g_bank[found].img.tile_updates = c->tile_updates;
        g_bank[found].img.arena = c->arena;
        g_bank[found].img.player_full = c->player_full;
        g_bank[found].img.env_mode = c->env_mode;
        g_bank[found].img.refs = 1;
        g_bank[found].valid = 1;
        newly_reffed[n_new++] = found;
        out_idx[n_unique++] = found;
    }
    pthread_mutex_unlock(&g_img_mu);
    *out_n_images = n_unique;
    return 0;
}

static void mt_stop_threads(tr_mt_pool_t *p)
{
    int32_t k;
    atomic_store(&p->stop, 1);
    if (p->workers) {
        atomic_fetch_add(&p->work_seq, 1u);
        mt_futex_wake(&p->work_seq, INT_MAX);
        for (k = 0; k < p->n_workers; k++)
            pthread_join(p->workers[k], NULL);
        free(p->workers);
        free(p->wargs);
        p->workers = NULL;
        p->wargs = NULL;
        p->n_workers = 0;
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
    int32_t s;
    if (!p)
        return;
    mt_stop_threads(p);
    if (p->envs) {
        for (i = 0; i < p->n_envs; i++) {
            tr_mt_snapshot_free(p->envs[i].armed_snap);
            p->envs[i].armed_snap = NULL;
            mt_drop(&p->envs[i].cur);
        }
    }
    for (s = 0; s < p->n_images; s++) {
        for (i = 0; p->ready[s] && i < p->n_ready[s]; i++)
            mt_drop(&p->ready[s][i]);
        free(p->ready[s]);
    }
    for (i = 0; p->dirty && i < p->dirty_len; i++)
        mt_drop(&p->dirty[(p->dirty_head + i) % p->n_spares]);
    free(p->envs);
    free((void *)p->claim);
    free(p->env_group);
    free(p->groups);
    free(p->dirty);
    pthread_mutex_destroy(&p->q_mu);
    pthread_cond_destroy(&p->q_cv);
    mt_bank_release(p->bank_idx, p->n_images);
    free(p);
}

tr_mt_pool_t *tr_mt_create(const tr_mt_cfg_t *cfg)
{
    tr_mt_pool_t *p;
    tr_mt_cfg_t c = *cfg;
    const char *scen_list[TR_MT_MAX_SCENARIOS];
    int32_t n_scen = 0;
    uint64_t t0 = mt_ns();
    int32_t g;
    int32_t i;
    int32_t n_cpus;
    int32_t total_threads;
    if (c.frame_skip <= 0)
        c.frame_skip = 4;
    if (c.max_steps <= 0)
        c.max_steps = 1000;
    if (c.env_mode != TR_MT_MODE_COMBAT && c.env_mode != TR_MT_MODE_PROGRESSION
        && c.env_mode != TR_MT_MODE_BOSS) {
        mt_fail("bad env_mode%s", NULL);
        return NULL;
    }
    if (c.stall_steps < 0) {
        mt_fail("stall_steps must be >= 0%s", NULL);
        return NULL;
    }
    if (c.env_mode == TR_MT_MODE_BOSS) {
        char msg[224];
        if (c.eval_mode && c.boss_hp_pct != 100) {
            snprintf(msg, sizeof(msg),
                     "EVAL guard: boss mode in eval_mode=1 requires boss_hp_pct=100 (got %d)",
                     (int)c.boss_hp_pct);
            mt_fail("%s", msg);
            return NULL;
        }
        if (c.boss_hp_pct < 1 || c.boss_hp_pct > 100) {
            snprintf(msg, sizeof(msg), "boss_hp_pct=%d out of [1, 100]", (int)c.boss_hp_pct);
            mt_fail("%s", msg);
            return NULL;
        }
        if (tr_boss_summon_item(c.boss_type) == 0) {
            snprintf(msg, sizeof(msg),
                     "unsupported boss_type=%d (50 King Slime, 4 EoC, 13 EoW, 222 Queen Bee, "
                     "113 WoF)",
                     (int)c.boss_type);
            mt_fail("%s", msg);
            return NULL;
        }
    }
    if (c.eval_mode && (c.liquid_radius != 0 || c.skip_dust != 0 || c.skip_dirty != 0
                        || c.skip_light != 0)) {
        char msg[224];
        snprintf(msg, sizeof(msg),
                 "EVAL guard: refusing RL fast-path knobs (liquid_radius=%d skip_dust=%d "
                 "skip_dirty=%d skip_light=%d) in eval_mode=1",
                 (int)c.liquid_radius, (int)c.skip_dust, (int)c.skip_dirty,
                 (int)c.skip_light);
        mt_fail("%s", msg);
        return NULL;
    }
    if (c.n_scenarios < 0 || c.n_scenarios > TR_MT_MAX_SCENARIOS) {
        mt_fail("bad n_scenarios (must be 0..%d)", NULL);
        return NULL;
    }
    if (c.n_scenarios <= 1) {
        scen_list[0] = (c.scenarios && c.scenarios[0] && c.scenarios[0][0]) ? c.scenarios[0]
                                                                            : TE_DEFAULT_SCENARIO;
        n_scen = 1;
    } else {
        if (!c.scenarios) {
            mt_fail("scenarios array is NULL%s", NULL);
            return NULL;
        }
        for (i = 0; i < c.n_scenarios; i++) {
            if (!c.scenarios[i] || !c.scenarios[i][0]) {
                mt_fail("empty scenario path in scenarios[]%s", NULL);
                return NULL;
            }
            scen_list[i] = c.scenarios[i];
        }
        n_scen = c.n_scenarios;
    }
    if (c.eval_mode == 0) {
        for (i = 0; i < n_scen; i++) {
            if (mt_is_holdout_path(scen_list[i])) {
                mt_fail("HOLDOUT guard: refusing held-out scenario '%s' in training mode "
                        "(eval_mode=0)",
                        scen_list[i]);
                return NULL;
            }
        }
    }
    if (c.n_envs < 1 || c.n_envs > MT_MAX_ENVS || c.n_groups < 1 || c.n_groups > c.n_envs
        || c.n_groups > TR_MT_MAX_GROUPS) {
        mt_fail("bad n_envs / n_groups%s", NULL);
        return NULL;
    }
    p = (tr_mt_pool_t *)calloc(1, sizeof(*p));
    if (!p) {
        mt_fail("out of memory%s", NULL);
        return NULL;
    }
    for (i = 0; i < TR_MT_MAX_SCENARIOS; i++)
        p->bank_idx[i] = -1;
    if (mt_bank_acquire(&c, scen_list, n_scen, p->bank_idx, &p->n_images) != 0) {
        free(p);
        return NULL;
    }
    pthread_mutex_init(&p->q_mu, NULL);
    pthread_cond_init(&p->q_cv, NULL);
    p->cfg = c;
    p->cfg.scenarios = NULL;
    p->n_envs = c.n_envs;
    p->n_groups = c.n_groups;
    p->envs = (mt_env_t *)calloc((size_t)c.n_envs, sizeof(mt_env_t));
    p->claim = (atomic_uint *)calloc((size_t)c.n_envs, sizeof(atomic_uint));
    p->env_group = (int32_t *)calloc((size_t)c.n_envs, sizeof(int32_t));
    p->groups = (mt_group_t *)aligned_alloc(64, mt_rup(sizeof(mt_group_t) * (size_t)c.n_groups, 64));
    if (p->groups)
        memset(p->groups, 0, sizeof(mt_group_t) * (size_t)c.n_groups);
    /* Spare worlds: 0 = auto, match n_envs (at least 8 and 2 * n_images) so
     * simultaneous reset bursts hit 0 in-place resets. */
    p->n_spares = c.prestage ? (c.n_spares > 0 ? c.n_spares : c.n_envs) : 0;
    if (c.prestage && c.n_spares <= 0 && p->n_spares < 8)
        p->n_spares = 8;
    if (c.prestage && c.n_spares <= 0 && p->n_spares < p->n_images * 2)
        p->n_spares = p->n_images * 2;
    p->cfg.n_spares = p->n_spares;
    p->dirty = (mt_world_t *)calloc((size_t)p->n_spares + 1, sizeof(mt_world_t));
    for (i = 0; i < p->n_images; i++) {
        p->ready[i] = (mt_world_t *)calloc((size_t)p->n_spares + 1, sizeof(mt_world_t));
        if (!p->ready[i]) {
            mt_fail("out of memory%s", NULL);
            tr_mt_destroy(p);
            return NULL;
        }
    }
    if (!p->envs || !p->claim || !p->env_group || !p->groups || !p->dirty) {
        mt_fail("out of memory%s", NULL);
        tr_mt_destroy(p);
        return NULL;
    }
    {
        int32_t prev = -1;
        for (i = 0; i < c.n_envs; i++) {
            int32_t gi = (int32_t)tr_mt_group_of(p, i);
            p->env_group[i] = gi;
            if (gi != prev) {
                p->group_start[gi] = i;
                prev = gi;
            }
        }
        p->group_start[c.n_groups] = c.n_envs;
    }
    for (g = 0; g < c.n_groups; g++) {
        mt_group_t *gr = &p->groups[g];
        gr->pool = p;
        gr->start = p->group_start[g];
        gr->end = p->group_start[g + 1];
        gr->count = gr->end - gr->start;
        gr->host_gen = 0;
        atomic_store(&gr->active_gen, 0);
        atomic_store(&gr->fin, 0);
    }
    n_cpus = (int32_t)sysconf(_SC_NPROCESSORS_ONLN);
    if (n_cpus < 1)
        n_cpus = 64;
    if (c.n_threads > 0) {
        total_threads = c.n_threads * (c.n_groups > 1 ? c.n_groups : 1);
        if (total_threads > c.n_envs)
            total_threads = c.n_envs;
        if (total_threads > n_cpus)
            total_threads = n_cpus;
    } else {
        total_threads = c.n_envs < n_cpus ? c.n_envs : n_cpus;
    }
    if (total_threads < 1)
        total_threads = 1;
    p->tpg = total_threads / c.n_groups;
    if (p->tpg < 1)
        p->tpg = 1;
    p->cfg.n_threads = p->tpg;
    p->n_workers = (c.n_groups == 1) ? (total_threads - 1) : total_threads;
    if (p->n_workers > 0) {
        p->workers = (pthread_t *)calloc((size_t)p->n_workers, sizeof(pthread_t));
        p->wargs = (mt_worker_arg_t *)calloc((size_t)p->n_workers, sizeof(mt_worker_arg_t));
        if (!p->workers || !p->wargs) {
            p->n_workers = 0;
            tr_mt_destroy(p);
            return NULL;
        }
        for (i = 0; i < p->n_workers; i++) {
            p->wargs[i].pool = p;
            p->wargs[i].slot = i;
            if (pthread_create(&p->workers[i], NULL, mt_worker, &p->wargs[i]) != 0) {
                p->n_workers = i;
                mt_fail("pthread_create failed%s", NULL);
                tr_mt_destroy(p);
                return NULL;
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
    /* Clone every world in parallel on the shared worker pool. */
    mt_run(p, 0, c.n_groups, MT_OP_INIT, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL);
    if (atomic_load(&p->failed)) {
        mt_fail("world clone failed (mmap)%s", NULL);
        tr_mt_destroy(p);
        return NULL;
    }
    p->create_s = (double)(mt_ns() - t0) * 1e-9;
    return p;
}

int tr_mt_reset_all_ex(tr_mt_pool_t *p, float *obs_out, float *critic_out, float *info_out)
{
    if (!p)
        return -1;
    mt_run(p, 0, p->n_groups, MT_OP_RESET, NULL, NULL, obs_out, critic_out, info_out, NULL, NULL,
           NULL);
    return atomic_load(&p->failed) ? -1 : 0;
}

int tr_mt_reset_all(tr_mt_pool_t *p, float *obs_out, float *info_out)
{
    return tr_mt_reset_all_ex(p, obs_out, NULL, info_out);
}

int tr_mt_submit_range(tr_mt_pool_t *p, int group_id, int start, int count, const int32_t *actions,
                       const int32_t *seeds)
{
    if (!p || !actions || group_id < 0 || group_id >= p->n_groups || count <= 0)
        return -1;
    if (p->group_start[group_id] != start || p->group_start[group_id + 1] != start + count) {
        snprintf(g_mt_err, sizeof(g_mt_err), "submit range [%d,%d) does not match group %d [%d,%d)",
                 start, start + count, group_id, p->group_start[group_id],
                 p->group_start[group_id + 1]);
        return -1;
    }
    mt_submit_op(p, group_id, MT_OP_STEP, actions, seeds);
    return 0;
}

int tr_mt_wait_group_ex(tr_mt_pool_t *p, int group_id, float *obs_out, float *critic_out,
                        float *info_out, int32_t *done_out, int32_t *err_out, int32_t *steps_out)
{
    if (!p || group_id < 0 || group_id >= p->n_groups)
        return -1;
    mt_wait_group_internal(p, group_id);
    mt_copy_group_out(p, &p->groups[group_id], obs_out, critic_out, info_out, done_out, err_out,
                      steps_out);
    return atomic_load(&p->failed) ? -1 : 0;
}

int tr_mt_wait_group(tr_mt_pool_t *p, int group_id, float *obs_out, float *info_out,
                     int32_t *done_out, int32_t *err_out, int32_t *steps_out)
{
    return tr_mt_wait_group_ex(p, group_id, obs_out, NULL, info_out, done_out, err_out, steps_out);
}

int tr_mt_step_range(tr_mt_pool_t *p, int start, int count, const int32_t *actions,
                     const int32_t *seeds, float *obs_out, float *info_out, int32_t *done_out,
                     int32_t *err_out, int32_t *steps_out)
{
    int g0;
    int g1;
    int g;
    if (!p || !actions || count <= 0 || start < 0 || start + count > p->n_envs)
        return -1;
    g0 = tr_mt_group_of(p, start);
    g1 = tr_mt_group_of(p, start + count - 1) + 1;
    if (p->group_start[g0] != start || p->group_start[g1] != start + count) {
        snprintf(g_mt_err, sizeof(g_mt_err), "step range [%d,%d) is not whole groups", start,
                 start + count);
        return -1;
    }
    for (g = g0; g < g1; g++) {
        int gs = p->group_start[g];
        if (tr_mt_submit_range(p, g, gs, p->group_start[g + 1] - gs, actions, seeds) != 0)
            return -1;
    }
    for (g = g0; g < g1; g++) {
        if (tr_mt_wait_group(p, g, obs_out, info_out, done_out, err_out, steps_out) != 0)
            return -1;
    }
    return atomic_load(&p->failed) ? -1 : 0;
}

const float *tr_mt_env_obs(const tr_mt_pool_t *p, int i)
{
    return p->envs[i].obs;
}

const float *tr_mt_env_critic_obs(const tr_mt_pool_t *p, int i)
{
    return p->envs[i].critic_obs;
}

const float *tr_mt_env_info(const tr_mt_pool_t *p, int i)
{
    return p->envs[i].info;
}

const struct tr_tick_sim *tr_mt_env_sim(const tr_mt_pool_t *p, int i)
{
    if (!p || i < 0 || i >= p->n_envs)
        return NULL;
    return p->envs[i].cur.sim;
}

void tr_mt_light_rgb(const struct tr_tick_sim *sim, int32_t x, int32_t y,
                     uint8_t *r, uint8_t *g, uint8_t *b)
{
    tr_light_get_color_rgb(sim, x, y, r, g, b);
}

int32_t tr_mt_proj_frames(int32_t id)
{
    return tr_proj_sets_main_proj_frames(id);
}

void tr_mt_get_stats(const tr_mt_pool_t *p, tr_mt_stats_t *out)
{
    int32_t k;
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
    for (k = 0; k < p->n_images; k++) {
        const mt_image_t *im = mt_bank_img(p, k);
        out->image_bytes += im->end;
        out->relocations += im->nreloc;
        out->reloc_pages += im->reloc_pages;
        out->load_s += im->load_s;
    }
    out->create_s = p->create_s;
    out->threads_per_group = p->tpg;
    out->n_stagers = p->n_stagers;
    out->n_spares = p->n_spares;
}

/* ---- Go-Explore sparse dirty-page snapshot / restore ------------------ */

tr_mt_snap_t *tr_mt_snapshot_capture(tr_mt_pool_t *p, int env_idx)
{
    const mt_env_t *e;
    const mt_image_t *im;
    const mt_hdr_t *h;
    size_t live_end;
    size_t scan_end;
    size_t n_total_pages;
    uint64_t src_base;
    uint64_t im_base;
    uint64_t delta;
    tr_mt_snap_t *snap;
    uint32_t *page_idx = NULL;
    uint8_t *page_data = NULL;
    uint64_t *extra_reloc = NULL;
    mt_raw_reloc_t *raw_reloc = NULL;
    size_t n_pages = 0, cap_pages = 256;
    size_t n_extra = 0, cap_extra = 64;
    size_t n_raw = 0, cap_raw = 16;
    size_t rk = 0;
    size_t pg;

    if (!p || env_idx < 0 || env_idx >= p->n_envs) {
        mt_fail("snapshot_capture: invalid pool or env_idx%s", NULL);
        return NULL;
    }
    e = &p->envs[env_idx];
    if (!e->cur.base || e->img_slot < 0 || e->img_slot >= p->n_images) {
        mt_fail("snapshot_capture: env has no mapped world%s", NULL);
        return NULL;
    }
    im = mt_bank_img(p, e->img_slot);
    h = (const mt_hdr_t *)(const void *)e->cur.base;
    live_end = mt_rup(g_off_arena + h->arena.used, MT_PAGE);
    scan_end = live_end > im->end ? live_end : im->end;
    if (scan_end > MT_REG)
        scan_end = MT_REG;
    n_total_pages = scan_end / MT_PAGE;
    src_base = (uint64_t)(uintptr_t)e->cur.base;
    im_base = (uint64_t)(uintptr_t)im->base;
    delta = src_base - im_base;

    snap = (tr_mt_snap_t *)calloc(1, sizeof(*snap));
    page_idx = (uint32_t *)malloc(cap_pages * sizeof(uint32_t));
    page_data = (uint8_t *)malloc(cap_pages * MT_PAGE);
    extra_reloc = (uint64_t *)malloc(cap_extra * sizeof(uint64_t));
    raw_reloc = (mt_raw_reloc_t *)malloc(cap_raw * sizeof(mt_raw_reloc_t));
    if (!snap || !page_idx || !page_data || !extra_reloc || !raw_reloc) {
        free(snap);
        free(page_idx);
        free(page_data);
        free(extra_reloc);
        free(raw_reloc);
        mt_fail("snapshot_capture: out of memory%s", NULL);
        return NULL;
    }

    for (pg = 0; pg < n_total_pages; pg++) {
        size_t pg_off = pg * MT_PAGE;
        int has_reloc = (rk < im->nreloc && im->reloc[rk] < pg_off + MT_PAGE);
        uint64_t tmp[MT_PAGE / 8];
        size_t n_extra_before = n_extra;
        size_t n_raw_before = n_raw;
        size_t j;

        if (!has_reloc && memcmp(e->cur.base + pg_off, im->base + pg_off, MT_PAGE) == 0)
            continue;

        memcpy(tmp, e->cur.base + pg_off, MT_PAGE);

        while (rk < im->nreloc && im->reloc[rk] < pg_off + MT_PAGE) {
            size_t in_pg = (size_t)(im->reloc[rk] - pg_off);
            uint64_t v = tmp[in_pg / 8];
            if (v >= src_base && v < src_base + MT_REG) {
                tmp[in_pg / 8] = v - delta;
            } else {
                if (n_raw == cap_raw) {
                    mt_raw_reloc_t *nr =
                        (mt_raw_reloc_t *)realloc(raw_reloc, cap_raw * 2 * sizeof(*nr));
                    if (!nr)
                        goto oom;
                    raw_reloc = nr;
                    cap_raw *= 2;
                }
                raw_reloc[n_raw].off = im->reloc[rk];
                raw_reloc[n_raw].val = v;
                n_raw++;
            }
            rk++;
        }

        for (j = 0; j < MT_PAGE / 8; j++) {
            uint64_t v = tmp[j];
            if (v >= src_base && v < src_base + scan_end) {
                tmp[j] = v - delta;
                if (n_extra == cap_extra) {
                    uint64_t *ne = (uint64_t *)realloc(extra_reloc, cap_extra * 2 * sizeof(*ne));
                    if (!ne)
                        goto oom;
                    extra_reloc = ne;
                    cap_extra *= 2;
                }
                extra_reloc[n_extra++] = (uint64_t)(pg_off + j * 8);
            }
        }

        if (n_extra == n_extra_before && n_raw == n_raw_before
            && memcmp(tmp, im->base + pg_off, MT_PAGE) == 0) {
            continue;
        }

        if (n_pages == cap_pages) {
            uint32_t *ni = (uint32_t *)realloc(page_idx, cap_pages * 2 * sizeof(uint32_t));
            uint8_t *nd = (uint8_t *)realloc(page_data, cap_pages * 2 * MT_PAGE);
            if (!ni || !nd) {
                if (ni)
                    page_idx = ni;
                if (nd)
                    page_data = nd;
                goto oom;
            }
            page_idx = ni;
            page_data = nd;
            cap_pages *= 2;
        }
        page_idx[n_pages] = (uint32_t)pg;
        memcpy(page_data + n_pages * MT_PAGE, tmp, MT_PAGE);
        n_pages++;
    }

    if (n_pages == 0) {
        free(page_idx);
        free(page_data);
        page_idx = NULL;
        page_data = NULL;
    } else {
        uint32_t *ni = (uint32_t *)realloc(page_idx, n_pages * sizeof(uint32_t));
        uint8_t *nd = (uint8_t *)realloc(page_data, n_pages * MT_PAGE);
        if (ni)
            page_idx = ni;
        if (nd)
            page_data = nd;
    }
    if (n_extra == 0) {
        free(extra_reloc);
        extra_reloc = NULL;
    } else {
        uint64_t *ne = (uint64_t *)realloc(extra_reloc, n_extra * sizeof(uint64_t));
        if (ne)
            extra_reloc = ne;
    }
    if (n_raw == 0) {
        free(raw_reloc);
        raw_reloc = NULL;
    } else {
        mt_raw_reloc_t *nr = (mt_raw_reloc_t *)realloc(raw_reloc, n_raw * sizeof(*nr));
        if (nr)
            raw_reloc = nr;
    }

    atomic_init(&snap->refcnt, 1);
    snap->img_slot = e->img_slot;
    snap->bank_idx = p->bank_idx[e->img_slot];
    snap->env_mode = p->cfg.env_mode;
    snap->img_end = im->end;
    snap->scan_end = scan_end;
    snap->n_pages = (uint32_t)n_pages;
    snap->page_idx = page_idx;
    snap->page_data = page_data;
    snap->n_extra_reloc = (uint32_t)n_extra;
    snap->extra_reloc = extra_reloc;
    snap->n_raw_reloc = (uint32_t)n_raw;
    snap->raw_reloc = raw_reloc;
    snap->tr = e->tr;
    snap->prog = e->prog;
    snap->boss = e->boss;
    snap->steps = e->steps;
    snap->horizon_base = e->horizon_base;
    snap->ticks = e->ticks;
    snap->done = e->done;
    snap->err = e->err;
    snap->fresh = e->fresh;
    memcpy(snap->obs, e->obs, sizeof(snap->obs));
    memcpy(snap->critic_obs, e->critic_obs, sizeof(snap->critic_obs));
    memcpy(snap->info, e->info, sizeof(snap->info));
    return snap;

oom:
    free(snap);
    free(page_idx);
    free(page_data);
    free(extra_reloc);
    free(raw_reloc);
    mt_fail("snapshot_capture: out of memory%s", NULL);
    return NULL;
}

void tr_mt_snapshot_free(tr_mt_snap_t *snap)
{
    if (!snap)
        return;
    if (atomic_fetch_sub_explicit(&snap->refcnt, 1, memory_order_acq_rel) == 1) {
        free(snap->page_idx);
        free(snap->page_data);
        free(snap->extra_reloc);
        free(snap->raw_reloc);
        free(snap);
    }
}

size_t tr_mt_snapshot_bytes(const tr_mt_snap_t *snap)
{
    if (!snap)
        return 0;
    return sizeof(*snap) + (size_t)snap->n_pages * (sizeof(uint32_t) + MT_PAGE)
        + (size_t)snap->n_extra_reloc * sizeof(uint64_t)
        + (size_t)snap->n_raw_reloc * sizeof(mt_raw_reloc_t);
}

int32_t tr_mt_snapshot_img_slot(const tr_mt_snap_t *snap)
{
    return snap ? snap->img_slot : -1;
}

uint32_t tr_mt_snapshot_milestones(const tr_mt_snap_t *snap)
{
    if (!snap || snap->env_mode != TR_MT_MODE_PROGRESSION)
        return 0;
    return snap->prog.milestones;
}

int tr_mt_snapshot_restore_now(tr_mt_pool_t *p, int env_idx, const tr_mt_snap_t *snap,
                               float *obs_out, float *critic_out, float *info_out)
{
    mt_env_t *e;
    if (!p || !snap || env_idx < 0 || env_idx >= p->n_envs) {
        mt_fail("snapshot_restore_now: invalid arguments%s", NULL);
        return -1;
    }
    e = &p->envs[env_idx];
    if (mt_restore_snap_into_env(p, e, snap) != 0) {
        mt_fail("snapshot_restore_now: restore failed (slot/mode mismatch or mmap)%s", NULL);
        return -1;
    }
    mt_save_term(e);
    if (obs_out) {
        size_t obs_dim = (size_t)tr_mt_obs_dim(p);
        memcpy(obs_out, e->obs, obs_dim * sizeof(float));
    }
    if (critic_out && tr_mt_critic_dim(p) > 0)
        memcpy(critic_out, e->critic_obs, sizeof(e->critic_obs));
    if (info_out)
        memcpy(info_out, e->info, sizeof(e->info));
    return 0;
}

int tr_mt_snapshot_arm(tr_mt_pool_t *p, int env_idx, tr_mt_snap_t *snap)
{
    mt_env_t *e;
    tr_mt_snap_t *old;
    if (!p || env_idx < 0 || env_idx >= p->n_envs) {
        mt_fail("snapshot_arm: invalid pool or env_idx%s", NULL);
        return -1;
    }
    if (snap) {
        if (snap->img_slot < 0 || snap->img_slot >= p->n_images
            || p->bank_idx[snap->img_slot] != snap->bank_idx
            || p->cfg.env_mode != snap->env_mode) {
            mt_fail("snapshot_arm: snapshot slot/mode mismatch%s", NULL);
            return -1;
        }
        atomic_fetch_add_explicit(&snap->refcnt, 1, memory_order_relaxed);
    }
    e = &p->envs[env_idx];
    old = e->armed_snap;
    e->armed_snap = snap;
    tr_mt_snapshot_free(old);
    return 0;
}

uint32_t tr_mt_env_milestones(const tr_mt_pool_t *p, int env_idx)
{
    if (!p || env_idx < 0 || env_idx >= p->n_envs || p->cfg.env_mode != TR_MT_MODE_PROGRESSION)
        return 0;
    return p->envs[env_idx].prog.milestones;
}

int32_t tr_mt_env_img_slot(const tr_mt_pool_t *p, int env_idx)
{
    if (!p || env_idx < 0 || env_idx >= p->n_envs)
        return -1;
    return p->envs[env_idx].img_slot;
}

int32_t tr_mt_env_steps(const tr_mt_pool_t *p, int env_idx)
{
    if (!p || env_idx < 0 || env_idx >= p->n_envs)
        return -1;
    return p->envs[env_idx].steps;
}
