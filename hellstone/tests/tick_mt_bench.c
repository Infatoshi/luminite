/* tick_mt_bench: tick_env worlds stepped by threads in one process.
 *
 * tick_env forks one process per environment so each world gets a
 * copy-on-write copy of the loaded state. This tool keeps every world in
 * one process instead:
 *
 * World image. One world (sim, checkpoint, load arena, tile arrays and
 * sim pools) lives in one contiguous region backed by a memfd: the arena
 * struct sits at the region start, then the tr_tick_sim_t, the
 * tr_tick_checkpoint_t and the arena bytes. The tile arrays (allocated by
 * the loader) are copied into the arena after load, and sim->pool_arena
 * makes every tr_tick_sim_pool block come from the arena too. The image is
 * loaded and set up exactly as tick_env's holder does (te_setup).
 *
 * Relocation. The image holds absolute pointers into itself. The image is
 * built twice at two addresses; every 8-byte word that differs by exactly
 * the base delta and points into the region is a relocation. Words that
 * point outside the region (the read-only collections payload the loader
 * maps, process-wide tables) are the same for every clone.
 *
 * Clone. A world is a MAP_PRIVATE mapping of the image memfd with the
 * relocations applied: pages stay shared with the image until a world
 * writes them, like a forked tick_env child. Reset is MADV_DONTNEED on the
 * mapping (the private pages go, the image pages come back) plus the
 * relocations again.
 *
 * Modes:
 *   --mode parity: N worlds, one deterministic action stream and seed each,
 *     stepped (a) by N threads in parallel (each world first runs and
 *     resets a decoy trajectory, so reset is covered), (b) serially on one
 *     thread, (c) each in a forked child of the image at its own address
 *     (the tick_env model). Every step's obs and info, the final obs and
 *     info, the main RNG state and a hash of the whole world image (every
 *     sim, checkpoint and arena byte, in-image pointers taken as offsets)
 *     must be bit-identical across the three. Exit 1 on any difference.
 *   --mode bench: E worlds on E threads stepping random actions (prof.py
 *     --envonly's ranges) for --seconds after --warmup; prints SPS, ticks/s,
 *     wall and CPU us/step, process memory (VmHWM, smaps_rollup Pss and
 *     private dirty) and reset latency. --mode memory prints the image and
 *     reset-path measurements (clone, reset, fork, reload).
 *
 * Options mirror tick_env (--input, --frame-skip, --max-steps,
 * --tile-updates, --arena, --client, --player-full, ...) plus --mode,
 * --worlds, --ticks, --envs, --seconds, --warmup.
 */
#define _GNU_SOURCE /* memfd_create */
#define TE_NO_MAIN

/* tick_env.c brings the env's setup, tick, action and observation code;
 * the fork, shared-memory and frame helpers it also defines are unused. */
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#include "tick_env.c"
#pragma GCC diagnostic pop

#include <pthread.h>
#include <stdatomic.h>
#include <sys/resource.h>
#include <time.h>

#define MB_REG ((size_t)2 << 30)
enum { MB_PAGE = 4096, MB_MAX_ENVS = 1024 };

typedef struct {
    tr_ck_arena_t arena;
} mb_hdr_t;

typedef struct {
    int fd;
    uint8_t *base;
    size_t end;          /* image bytes [0, end) */
    uint64_t *reloc;     /* byte offsets of in-image pointer words */
    size_t nreloc;
    size_t reloc_pages;  /* distinct pages the relocations write */
    size_t outside;      /* words that differ between the two builds and point outside */
    size_t shifted;      /* relocations whose target offset differs between the builds */
    size_t mismatch;     /* relocations that are not image pointers in the first build */
    double load_s;
} mb_image_t;

typedef struct {
    uint8_t *base;
    tr_tick_sim_t *sim;
    tr_tick_checkpoint_t *ck;
} mb_world_t;

typedef struct {
    char mode[32];
    int32_t worlds;
    int32_t ticks;
    int32_t envs;
    double seconds;
    double warmup;
    int32_t frame_skip;
    int32_t max_steps;
} mb_cfg_t;

static size_t g_off_sim;
static size_t g_off_ck;
static size_t g_off_arena;
static char g_input[4096];

static double mb_now(void)
{
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (double)t.tv_sec + (double)t.tv_nsec * 1e-9;
}

static size_t mb_rup(size_t x, size_t a)
{
    return (x + a - 1) & ~(a - 1);
}

static void *mb_arena_alloc(tr_ck_arena_t *a, size_t n, size_t align)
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

/* Copy the loader's five calloc'd tile arrays into the arena. */
static int mb_move_world(tr_tick_checkpoint_t *ck, tr_ck_arena_t *a)
{
    tr_world_t *w = &ck->world;
    tr_world_t old = *w;
    size_t n = (size_t)w->width * (size_t)w->height;
    void *tt = mb_arena_alloc(a, n * sizeof(*w->tile_type), 64);
    void *wt = mb_arena_alloc(a, n * sizeof(*w->wall_type), 64);
    void *lq = mb_arena_alloc(a, n * sizeof(*w->liquid), 64);
    void *vi = mb_arena_alloc(a, n * sizeof(*w->visibility), 64);
    void *st = mb_arena_alloc(a, n * sizeof(*w->state), 64);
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
static int mb_load_at(uint8_t *base, size_t *end, double *secs)
{
    mb_hdr_t *h = (mb_hdr_t *)base;
    tr_tick_sim_t *sim = (tr_tick_sim_t *)(base + g_off_sim);
    tr_tick_checkpoint_t *ck = (tr_tick_checkpoint_t *)(base + g_off_ck);
    char err[512];
    double t0 = mb_now();
    int rc;
    tr_ck_arena_init(&h->arena, base + g_off_arena, MB_REG - g_off_arena);
    tr_tick_checkpoint_init(ck);
    tr_tick_sim_init(sim);
    sim->pool_arena = &h->arena;
    err[0] = 0;
    rc = tr_tick_checkpoint_load(g_input, &h->arena, ck, err, sizeof(err));
    if (rc != TR_CK_OK) {
        fprintf(stderr, "load failed rc=%d %s\n", rc, err);
        return -1;
    }
    if (tr_tick_sim_load(sim, ck) != TR_TICK_OK) {
        fprintf(stderr, "sim load failed %s\n", sim->err);
        return -1;
    }
    if (sim->player_count < 1 || !sim->players[0].active) {
        fprintf(stderr, "no local player\n");
        return -1;
    }
    if (te_setup(sim, ck) < 0) {
        fprintf(stderr, "setup failed %s\n", sim->err);
        return -1;
    }
    if (mb_move_world(ck, &h->arena) != 0) {
        fprintf(stderr, "tile arrays do not fit the region\n");
        return -1;
    }
    *end = mb_rup(g_off_arena + h->arena.used, MB_PAGE);
    *secs = mb_now() - t0;
    return 0;
}

static uint8_t *mb_map_shared(int *fd)
{
    void *p;
    *fd = memfd_create("tick_mt_world", MFD_CLOEXEC);
    if (*fd < 0 || ftruncate(*fd, (off_t)MB_REG) != 0)
        return NULL;
    p = mmap(NULL, MB_REG, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_NORESERVE, *fd, 0);
    return p == MAP_FAILED ? NULL : (uint8_t *)p;
}

/* Build the image twice and keep the second; the diff gives the
 * relocations. The second load also replaces the loader's process-wide
 * load state (the collections mapping), which the kept image points into. */
static int mb_image_build(mb_image_t *im)
{
    int fda;
    uint8_t *a = mb_map_shared(&fda);
    uint8_t *b;
    size_t enda;
    size_t endb;
    double la;
    size_t o;
    size_t cap = 1u << 20;
    uint64_t delta;
    size_t last_page = SIZE_MAX;
    memset(im, 0, sizeof(*im));
    if (!a || mb_load_at(a, &enda, &la) != 0)
        return -1;
    b = mb_map_shared(&im->fd);
    if (!b || mb_load_at(b, &endb, &im->load_s) != 0)
        return -1;
    if (enda != endb) {
        fprintf(stderr, "image sizes differ: %zu %zu\n", enda, endb);
        return -1;
    }
    im->base = b;
    im->end = endb;
    im->reloc = (uint64_t *)malloc(cap * sizeof(uint64_t));
    if (!im->reloc)
        return -1;
    delta = (uint64_t)(uintptr_t)b - (uint64_t)(uintptr_t)a;
    for (o = 0; o + 8 <= endb; o += 8) {
        uint64_t x;
        uint64_t y;
        memcpy(&x, a + o, 8);
        memcpy(&y, b + o, 8);
        if (x == y)
            continue;
        int xin = x >= (uint64_t)(uintptr_t)a && x < (uint64_t)(uintptr_t)a + MB_REG;
        int yin = y >= (uint64_t)(uintptr_t)b && y < (uint64_t)(uintptr_t)b + MB_REG;
        if (yin) {
            /* An in-image pointer of the kept build. The loader decodes in
             * parallel, so the two builds may place an object at different
             * arena offsets: the word need not be a pointer to the same
             * offset, or a pointer at all, in the first build. A word equal
             * in both builds is data, never a relocation. The parity mode's
             * clone-vs-fork image hash catches a missed pointer. */
            if (!xin)
                im->mismatch++;
            else if (y - x != delta)
                im->shifted++;
            if (im->nreloc == cap) {
                uint64_t *g = (uint64_t *)realloc(im->reloc, cap * 2 * sizeof(uint64_t));
                if (!g)
                    return -1;
                im->reloc = g;
                cap *= 2;
            }
            im->reloc[im->nreloc++] = o;
            if (o / MB_PAGE != last_page) {
                im->reloc_pages++;
                last_page = o / MB_PAGE;
            }
        } else {
            im->outside++;
        }
    }
    munmap(a, MB_REG);
    close(fda);
    return 0;
}

static void mb_relocate(const mb_image_t *im, uint8_t *base)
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

static void mb_bind(mb_world_t *w, uint8_t *base)
{
    w->base = base;
    w->sim = (tr_tick_sim_t *)(base + g_off_sim);
    w->ck = (tr_tick_checkpoint_t *)(base + g_off_ck);
}

static int mb_clone(const mb_image_t *im, mb_world_t *w)
{
    void *p = mmap(NULL, MB_REG, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_NORESERVE, im->fd, 0);
    if (p == MAP_FAILED)
        return -1;
    mb_relocate(im, (uint8_t *)p);
    mb_bind(w, (uint8_t *)p);
    return 0;
}

static int mb_reset(const mb_image_t *im, mb_world_t *w)
{
    if (madvise(w->base, MB_REG, MADV_DONTNEED) != 0)
        return -1;
    mb_relocate(im, w->base);
    return 0;
}

static void mb_drop(mb_world_t *w)
{
    if (w->base)
        munmap(w->base, MB_REG);
    w->base = NULL;
}

/* ---- episodes (tick_env's episode() without the shared-memory IPC) ---- */

typedef struct {
    te_track tr;
    int32_t steps;
    int32_t ticks;
    int32_t done;
    int32_t err;
    float obs[TE_OBS];
    float info[TE_INFO];
} mb_ep_t;

static void mb_episode_start(tr_tick_sim_t *sim, mb_ep_t *ep, int32_t seed)
{
    if (seed != 0)
        tr_rng_stream_seed(&sim->main_rand, seed);
    sim->main_rand.verify = 0;
    sim->main_rand.calls = NULL;
    memset(ep, 0, sizeof(*ep));
    track_init(sim, &ep->tr);
    observe(sim, ep->obs, ep->info, 0, 0, 0);
    ep->info[7] = ep->info[8] = ep->info[9] = ep->info[21] = 0.0f;
}

static void mb_episode_step(tr_tick_sim_t *sim, mb_ep_t *ep, const int32_t *act,
                            int32_t frame_skip, int32_t max_steps)
{
    float dealt = 0.0f;
    float kills = 0.0f;
    float taken = 0.0f;
    float hits = 0.0f;
    int dead = 0;
    int won = 0;
    int err = 0;
    int32_t k;
    for (k = 0; k < frame_skip; k++) {
        int rc = te_tick(sim, act);
        ep->ticks++;
        if (rc != TR_TICK_OK) {
            err = rc == TR_TICK_ERR_UNIMPLEMENTED ? 1 : 2;
            break;
        }
        track_step(sim, &ep->tr, &dealt, &kills, &hits, &taken);
        if (te_dead(sim)) {
            dead = 1;
            break;
        }
        if (te_king_gone(sim)) {
            won = 1;
            break;
        }
    }
    ep->steps++;
    observe(sim, ep->obs, ep->info, dead, err, ep->ticks);
    ep->info[7] = dealt;
    ep->info[8] = kills;
    ep->info[9] = taken;
    ep->info[21] = hits;
    ep->err = err;
    if (err || dead || won || ep->steps >= max_steps)
        ep->done = 1;
}

static uint64_t mb_splitmix(uint64_t *s)
{
    uint64_t z = (*s += 0x9E3779B97F4A7C15ull);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    return z ^ (z >> 31);
}

/* prof.py --envonly's random action: move 0-2, jump 0-1, use 0-1, aim 0-8,
 * hotbar slot 0. */
static void mb_action(uint64_t *s, int32_t *a)
{
    uint64_t r = mb_splitmix(s);
    a[0] = (int32_t)(r % 3u);
    a[1] = (int32_t)((r >> 8) % 2u);
    a[2] = (int32_t)((r >> 16) % 2u);
    a[3] = (int32_t)((r >> 24) % 9u);
    a[4] = 0;
    a[5] = 0;
}

/* ---- state hashing -------------------------------------------------- */

static uint64_t mb_mix(uint64_t h, uint64_t w)
{
    h ^= w * 0x9E3779B97F4A7C15ull;
    h = (h << 31) | (h >> 33);
    return h * 0xBF58476D1CE4E5B9ull;
}

static uint64_t mb_hash_bytes(uint64_t h, const void *p, size_t n)
{
    const uint8_t *b = (const uint8_t *)p;
    size_t i = 0;
    for (; i + 8 <= n; i += 8) {
        uint64_t w;
        memcpy(&w, b + i, 8);
        h = mb_mix(h, w);
    }
    for (; i < n; i++)
        h = mb_mix(h, b[i]);
    return h;
}

/* Every image byte up to the arena's current end; a word that points into
 * this world's region hashes as its offset, so two copies of one state at
 * different addresses hash equal. */
static uint64_t mb_hash_image(const mb_world_t *w)
{
    const mb_hdr_t *h = (const mb_hdr_t *)(const void *)w->base;
    size_t end = g_off_arena + h->arena.used;
    uint64_t lo = (uint64_t)(uintptr_t)w->base;
    uint64_t hs = 0x6A09E667F3BCC908ull;
    size_t o;
    end &= ~(size_t)7;
    for (o = 0; o < end; o += 8) {
        uint64_t x;
        memcpy(&x, w->base + o, 8);
        if (x >= lo && x < lo + MB_REG)
            x = (x - lo) ^ 0xA5A5000000000000ull;
        hs = mb_mix(hs, x);
    }
    return hs;
}

typedef struct {
    uint64_t step_hash;  /* every step's obs and info, chained */
    uint64_t rng_hash;   /* sim->main_rand */
    uint64_t image_hash; /* mb_hash_image */
    int32_t steps;
    int32_t ticks;
    int32_t done;
    int32_t err;
    float obs[TE_OBS];
    float info[TE_INFO];
} mb_result_t;

static int32_t mb_seed(int32_t world)
{
    return 1000 + 7 * world;
}

/* One parity trajectory: TICKS ticks (TICKS / frame_skip steps) of world
 * index WI's action stream. */
static void mb_trajectory(mb_world_t *w, int32_t wi, int32_t ticks, int32_t frame_skip,
                          int32_t max_steps, mb_result_t *out)
{
    mb_ep_t ep;
    uint64_t s = 0x1234567ull + (uint64_t)(uint32_t)wi * 0x10001ull;
    uint64_t hs = 0xCBF29CE484222325ull;
    int32_t act[TE_ACT];
    int32_t nsteps = ticks / frame_skip;
    int32_t i;
    memset(out, 0, sizeof(*out));
    mb_episode_start(w->sim, &ep, mb_seed(wi));
    hs = mb_hash_bytes(hs, ep.obs, sizeof(ep.obs));
    hs = mb_hash_bytes(hs, ep.info, sizeof(ep.info));
    for (i = 0; i < nsteps && !ep.done; i++) {
        mb_action(&s, act);
        mb_episode_step(w->sim, &ep, act, frame_skip, max_steps);
        hs = mb_hash_bytes(hs, ep.obs, sizeof(ep.obs));
        hs = mb_hash_bytes(hs, ep.info, sizeof(ep.info));
    }
    out->step_hash = hs;
    {
        /* The stream's state, not its record-buffer pointers. */
        const tr_rng_stream_t *r = &w->sim->main_rand;
        uint64_t rh = mb_hash_bytes(0x243F6A8885A308D3ull, &r->u, sizeof(r->u));
        rh = mb_mix(rh, r->draw_count);
        rh = mb_mix(rh, r->call_count);
        rh = mb_mix(rh, r->digest);
        rh = mb_mix(rh, r->oracle_digest);
        rh = mb_mix(rh, (uint64_t)r->stream_id << 8 | r->verify);
        out->rng_hash = rh;
    }
    out->image_hash = mb_hash_image(w);
    out->steps = ep.steps;
    out->ticks = ep.ticks;
    out->done = ep.done;
    out->err = ep.err;
    memcpy(out->obs, ep.obs, sizeof(out->obs));
    memcpy(out->info, ep.info, sizeof(out->info));
}

/* ---- parity --------------------------------------------------------- */

typedef struct {
    const mb_image_t *im;
    const mb_cfg_t *cfg;
    int32_t wi;
    mb_result_t *out;
    int keep; /* leave the world mapped in w (diff mode) */
    mb_world_t w;
    int rc;
} mb_par_job_t;

static void *mb_par_thread(void *arg)
{
    mb_par_job_t *j = (mb_par_job_t *)arg;
    mb_world_t w;
    mb_result_t decoy;
    j->rc = -1;
    if (mb_clone(j->im, &w) != 0)
        return NULL;
    /* A different trajectory first, then a reset: the measured run starts
     * from a reset world, not a fresh clone. */
    mb_trajectory(&w, j->wi + 1000, 64, j->cfg->frame_skip, j->cfg->max_steps, &decoy);
    if (mb_reset(j->im, &w) != 0)
        return NULL;
    mb_trajectory(&w, j->wi, j->cfg->ticks, j->cfg->frame_skip, j->cfg->max_steps, j->out);
    if (j->keep)
        j->w = w;
    else
        mb_drop(&w);
    j->rc = 0;
    return NULL;
}

static int mb_same(const mb_result_t *a, const mb_result_t *b)
{
    return a->step_hash == b->step_hash && a->rng_hash == b->rng_hash
        && a->image_hash == b->image_hash && a->steps == b->steps && a->ticks == b->ticks
        && a->done == b->done && a->err == b->err
        && memcmp(a->obs, b->obs, sizeof(a->obs)) == 0
        && memcmp(a->info, b->info, sizeof(a->info)) == 0;
}

static int mb_parity(const mb_image_t *im, const mb_cfg_t *cfg)
{
    int32_t n = cfg->worlds;
    mb_result_t *par = (mb_result_t *)calloc((size_t)n, sizeof(mb_result_t));
    mb_result_t *ser = (mb_result_t *)calloc((size_t)n, sizeof(mb_result_t));
    mb_result_t *frk;
    mb_par_job_t *jobs = (mb_par_job_t *)calloc((size_t)n, sizeof(mb_par_job_t));
    pthread_t *th = (pthread_t *)calloc((size_t)n, sizeof(pthread_t));
    int32_t i;
    int32_t ok_par_ser = 0;
    int32_t ok_par_frk = 0;
    int32_t distinct = 0;
    double t0;
    double t_par;
    double t_ser;
    double t_frk;
    if (!par || !ser || !jobs || !th)
        return 1;
    frk = (mb_result_t *)mmap(NULL, (size_t)n * sizeof(mb_result_t), PROT_READ | PROT_WRITE,
                              MAP_SHARED | MAP_ANONYMOUS, -1, 0);
    if (frk == MAP_FAILED)
        return 1;
    memset(frk, 0, (size_t)n * sizeof(mb_result_t));

    /* (a) N threads, one world each. */
    t0 = mb_now();
    for (i = 0; i < n; i++) {
        jobs[i].im = im;
        jobs[i].cfg = cfg;
        jobs[i].wi = i;
        jobs[i].out = &par[i];
        if (pthread_create(&th[i], NULL, mb_par_thread, &jobs[i]) != 0)
            return 1;
    }
    for (i = 0; i < n; i++) {
        pthread_join(th[i], NULL);
        if (jobs[i].rc != 0) {
            fprintf(stderr, "parallel world %d failed\n", (int)i);
            return 1;
        }
    }
    t_par = mb_now() - t0;

    /* (b) one thread, one world after another, each a fresh clone. */
    t0 = mb_now();
    for (i = 0; i < n; i++) {
        mb_world_t w;
        if (mb_clone(im, &w) != 0)
            return 1;
        mb_trajectory(&w, i, cfg->ticks, cfg->frame_skip, cfg->max_steps, &ser[i]);
        mb_drop(&w);
    }
    t_ser = mb_now() - t0;

    /* (c) the tick_env model: a forked child per world, its copy of the
     * image private at the image's own address (no relocation). */
    t0 = mb_now();
    for (i = 0; i < n; i++) {
        pid_t pid = fork();
        if (pid < 0)
            return 1;
        if (pid == 0) {
            mb_world_t w;
            void *p = mmap(im->base, MB_REG, PROT_READ | PROT_WRITE,
                           MAP_PRIVATE | MAP_FIXED | MAP_NORESERVE, im->fd, 0);
            if (p == MAP_FAILED)
                _exit(2);
            mb_bind(&w, (uint8_t *)p);
            mb_trajectory(&w, i, cfg->ticks, cfg->frame_skip, cfg->max_steps, &frk[i]);
            _exit(0);
        }
    }
    for (i = 0; i < n; i++) {
        int st;
        if (wait(&st) < 0 || !WIFEXITED(st) || WEXITSTATUS(st) != 0) {
            fprintf(stderr, "fork reference child failed\n");
            return 1;
        }
    }
    t_frk = mb_now() - t0;

    for (i = 0; i < n; i++) {
        int32_t j;
        int uniq = 1;
        ok_par_ser += mb_same(&par[i], &ser[i]);
        ok_par_frk += mb_same(&par[i], &frk[i]);
        if (!mb_same(&par[i], &ser[i]) || !mb_same(&par[i], &frk[i]))
            printf("  diff world %d: step %016llx/%016llx/%016llx rng %016llx/%016llx/%016llx "
                   "image %016llx/%016llx/%016llx (parallel/serial/fork)\n",
                   (int)i, (unsigned long long)par[i].step_hash,
                   (unsigned long long)ser[i].step_hash, (unsigned long long)frk[i].step_hash,
                   (unsigned long long)par[i].rng_hash, (unsigned long long)ser[i].rng_hash,
                   (unsigned long long)frk[i].rng_hash, (unsigned long long)par[i].image_hash,
                   (unsigned long long)ser[i].image_hash,
                   (unsigned long long)frk[i].image_hash);
        for (j = 0; j < i; j++)
            if (par[j].step_hash == par[i].step_hash)
                uniq = 0;
        distinct += uniq;
        printf("world %2d seed %d steps %d ticks %d done %d err %d step_hash %016llx "
               "rng %016llx image %016llx pos %.2f,%.2f life %.0f ser %s fork %s\n",
               (int)i, (int)mb_seed(i), (int)par[i].steps, (int)par[i].ticks, (int)par[i].done,
               (int)par[i].err, (unsigned long long)par[i].step_hash,
               (unsigned long long)par[i].rng_hash, (unsigned long long)par[i].image_hash,
               (double)par[i].info[0], (double)par[i].info[1], (double)par[i].info[4],
               mb_same(&par[i], &ser[i]) ? "same" : "DIFF",
               mb_same(&par[i], &frk[i]) ? "same" : "DIFF");
    }
    printf("parity client=%d worlds=%d ticks=%d distinct_trajectories=%d "
           "parallel_vs_serial=%d/%d parallel_vs_fork=%d/%d wall_s parallel=%.2f serial=%.2f "
           "fork=%.2f\n",
           g_client, (int)n, (int)cfg->ticks, (int)distinct, (int)ok_par_ser, (int)n,
           (int)ok_par_frk, (int)n, t_par, t_ser, t_frk);
    printf("%s parity client=%d\n", ok_par_ser == n && ok_par_frk == n ? "PASS" : "FAIL",
           g_client);
    fflush(stdout);
    munmap(frk, (size_t)n * sizeof(mb_result_t));
    free(par);
    free(ser);
    free(jobs);
    free(th);
    return ok_par_ser == n && ok_par_frk == n ? 0 : 1;
}

/* --mode diff: world --worlds-1 stepped on a thread (decoy, reset, run)
 * and on the main thread from a fresh clone; prints the image words that
 * differ (in-image pointers compared as offsets). */
static void mb_where(size_t o, char *buf, size_t n)
{
    if (o < g_off_sim)
        snprintf(buf, n, "hdr+%zu", o);
    else if (o < g_off_ck)
        snprintf(buf, n, "sim+%zu", o - g_off_sim);
    else if (o < g_off_arena)
        snprintf(buf, n, "ck+%zu", o - g_off_ck);
    else
        snprintf(buf, n, "arena+%zu", o - g_off_arena);
}

/* The sim pool (if any) of world BASE that holds image offset O. */
static void mb_where_pool(const uint8_t *base, size_t o)
{
    const tr_tick_sim_t *sim = (const tr_tick_sim_t *)(const void *)(base + g_off_sim);
    const uint8_t *p = base + o;
    int k;
    for (k = 0; k < TR_TICK_SIM_POOL_IDS; k++) {
        const uint8_t *q = (const uint8_t *)sim->pool_ptr[k];
        if (q && p >= q && p < q + sim->pool_size[k]) {
            printf("    pool %d +%zu (size %zu)\n", k, (size_t)(p - q), sim->pool_size[k]);
            return;
        }
    }
    {
        /* The nearest array a sim or checkpoint struct word points at. */
        size_t best = 0;
        size_t bo = 0;
        size_t q;
        for (q = g_off_sim; q + 8 <= g_off_arena; q += 8) {
            uint64_t v;
            memcpy(&v, base + q, 8);
            if (v >= (uint64_t)(uintptr_t)base && v <= (uint64_t)(uintptr_t)p
                && v - (uint64_t)(uintptr_t)base > best) {
                best = (size_t)(v - (uint64_t)(uintptr_t)base);
                bo = q;
            }
        }
        printf("    not in a sim pool; nearest struct pointer: %s+%zu -> +%zu (o-%zu)\n",
               bo < g_off_ck ? "sim" : "ck", bo < g_off_ck ? bo - g_off_sim : bo - g_off_ck,
               best, o - best);
    }
}

/* Count (and print the first MAXP of) the words in [0, END) that differ
 * between images A (mapped at LA) and B (mapped at LB). */
static long mb_diff_words(const uint8_t *a, uint64_t la, const uint8_t *b, uint64_t lb,
                          size_t end, long maxp)
{
    size_t o;
    long nd = 0;
    for (o = 0; o + 8 <= end; o += 8) {
        uint64_t x;
        uint64_t y;
        memcpy(&x, a + o, 8);
        memcpy(&y, b + o, 8);
        if (x >= la && x < la + MB_REG)
            x = (x - la) ^ 0xA5A5000000000000ull;
        if (y >= lb && y < lb + MB_REG)
            y = (y - lb) ^ 0xA5A5000000000000ull;
        if (x != y) {
            if (nd < maxp) {
                char where[64];
                mb_where(o, where, sizeof(where));
                printf("  %-16s %016llx %016llx\n", where, (unsigned long long)x,
                       (unsigned long long)y);
                mb_where_pool(b, o);
            }
            nd++;
        }
    }
    return nd;
}

static int mb_diff(const mb_image_t *im, const mb_cfg_t *cfg)
{
    int32_t n = cfg->worlds;
    mb_par_job_t *jobs = (mb_par_job_t *)calloc((size_t)n, sizeof(mb_par_job_t));
    mb_result_t *outs = (mb_result_t *)calloc((size_t)n, sizeof(mb_result_t));
    pthread_t *th = (pthread_t *)calloc((size_t)n, sizeof(pthread_t));
    mb_world_t s;
    mb_result_t rs;
    const mb_hdr_t *hb;
    size_t end = 0;
    long nd = 0;
    uint64_t lb = 0;
    int32_t i;
    if (!jobs || !outs || !th)
        return 1;
    for (i = 0; i < n; i++) {
        jobs[i].im = im;
        jobs[i].cfg = cfg;
        jobs[i].wi = i;
        jobs[i].keep = 1;
        jobs[i].out = &outs[i];
        if (pthread_create(&th[i], NULL, mb_par_thread, &jobs[i]) != 0)
            return 1;
    }
    for (i = 0; i < n; i++) {
        pthread_join(th[i], NULL);
        if (jobs[i].rc != 0)
            return 1;
    }
    for (i = 0; i < n; i++) {
        const mb_hdr_t *ha = (const mb_hdr_t *)(const void *)jobs[i].w.base;
        long d;
        if (mb_clone(im, &s) != 0)
            return 1;
        mb_trajectory(&s, i, cfg->ticks, cfg->frame_skip, cfg->max_steps, &rs);
        hb = (const mb_hdr_t *)(const void *)s.base;
        end = g_off_arena + (ha->arena.used < hb->arena.used ? ha->arena.used : hb->arena.used);
        lb = (uint64_t)(uintptr_t)s.base;
        d = mb_diff_words(jobs[i].w.base, (uint64_t)(uintptr_t)jobs[i].w.base, s.base, lb, end,
                          40);
        printf("world %d: arena used thread=%zu main=%zu, %ld differing words thread vs main\n",
               (int)i, ha->arena.used, hb->arena.used, d);
        fflush(stdout);
        nd += d;
        mb_drop(&jobs[i].w);
        if (i + 1 < n)
            mb_drop(&s);
    }
    {
        /* The forked child's image, copied out through a shared mapping. */
        uint8_t *cp = (uint8_t *)mmap(NULL, end, PROT_READ | PROT_WRITE,
                                      MAP_SHARED | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
        pid_t pid;
        int st;
        long nf = 0;
        uint64_t lc = (uint64_t)(uintptr_t)im->base;
        if (cp == MAP_FAILED)
            return 1;
        pid = fork();
        if (pid == 0) {
            mb_world_t w;
            mb_result_t r;
            void *p = mmap(im->base, MB_REG, PROT_READ | PROT_WRITE,
                           MAP_PRIVATE | MAP_FIXED | MAP_NORESERVE, im->fd, 0);
            if (p == MAP_FAILED)
                _exit(2);
            mb_bind(&w, (uint8_t *)p);
            mb_trajectory(&w, n - 1, cfg->ticks, cfg->frame_skip, cfg->max_steps, &r);
            memcpy(cp, p, end);
            _exit(0);
        }
        if (pid < 0 || waitpid(pid, &st, 0) < 0 || !WIFEXITED(st) || WEXITSTATUS(st) != 0)
            return 1;
        nf = mb_diff_words(cp, lc, s.base, lb, end, 40);
        printf("world %d: %ld differing words fork vs main\n", (int)(n - 1), nf);
        nd += nf;
        munmap(cp, end);
        mb_drop(&s);
    }
    free(jobs);
    free(outs);
    free(th);
    printf("%s diff: %ld differing words\n", nd ? "FAIL" : "PASS", nd);
    return nd != 0;
}

/* ---- memory and reset paths ----------------------------------------- */

static long mb_status_kb(const char *key)
{
    FILE *f = fopen("/proc/self/status", "r");
    char line[256];
    long v = -1;
    size_t kl = strlen(key);
    if (!f)
        return -1;
    while (fgets(line, sizeof(line), f))
        if (strncmp(line, key, kl) == 0 && line[kl] == ':')
            v = atol(line + kl + 1);
    fclose(f);
    return v;
}

static long mb_rollup_kb(const char *key)
{
    FILE *f = fopen("/proc/self/smaps_rollup", "r");
    char line[256];
    long v = -1;
    size_t kl = strlen(key);
    if (!f)
        return -1;
    while (fgets(line, sizeof(line), f))
        if (strncmp(line, key, kl) == 0 && line[kl] == ':')
            v = atol(line + kl + 1);
    fclose(f);
    return v;
}

static int mb_cmp_double(const void *a, const void *b)
{
    double x = *(const double *)a;
    double y = *(const double *)b;
    return x < y ? -1 : (x > y ? 1 : 0);
}

static int mb_memory(const mb_image_t *im, const mb_cfg_t *cfg)
{
    enum { REPS = 20 };
    mb_world_t w;
    mb_ep_t ep;
    uint64_t s = 99;
    int32_t act[TE_ACT];
    double t_clone[REPS];
    double t_reset[REPS];
    double t_fork[REPS];
    long dirty0;
    long dirty1;
    int32_t i;
    int r;
    const tr_tick_checkpoint_t *ck = (const tr_tick_checkpoint_t *)(const void *)(im->base + g_off_ck);
    size_t tiles = (size_t)ck->world.width * (size_t)ck->world.height
        * (sizeof(uint16_t) * 2 + sizeof(tr_liquid_t) + 1 + sizeof(tr_tile_state_t));
    const mb_hdr_t *h = (const mb_hdr_t *)(const void *)im->base;
    size_t pools = 0;
    const tr_tick_sim_t *isim = (const tr_tick_sim_t *)(const void *)(im->base + g_off_sim);
    for (i = 0; i < TR_TICK_SIM_POOL_IDS; i++)
        pools += isim->pool_size[i];

    printf("image: sizeof(tr_tick_sim_t)=%zu sizeof(tr_tick_checkpoint_t)=%zu arena_used=%zu "
           "(tile arrays %zu, sim pools %zu) image_bytes=%zu relocations=%zu reloc_pages=%zu "
           "outside_words=%zu load_s=%.3f\n",
           sizeof(tr_tick_sim_t), sizeof(tr_tick_checkpoint_t), h->arena.used, tiles, pools,
           im->end, im->nreloc, im->reloc_pages, im->outside, im->load_s);

    for (r = 0; r < REPS; r++) {
        double t0 = mb_now();
        if (mb_clone(im, &w) != 0)
            return 1;
        t_clone[r] = mb_now() - t0;
        mb_drop(&w);
    }
    if (mb_clone(im, &w) != 0)
        return 1;
    dirty0 = mb_rollup_kb("Private_Dirty");
    for (r = 0; r < REPS; r++) {
        double t0;
        int32_t k;
        mb_episode_start(w.sim, &ep, 1 + r);
        for (k = 0; k < 64 && !ep.done; k++) {
            mb_action(&s, act);
            mb_episode_step(w.sim, &ep, act, cfg->frame_skip, cfg->max_steps);
        }
        if (r == 0) {
            dirty1 = mb_rollup_kb("Private_Dirty");
            printf("one world after 64 steps (256 ticks): private dirty %ld kB "
                   "(clone alone: relocated pages)\n",
                   dirty1 - dirty0 + (long)(im->reloc_pages * MB_PAGE / 1024));
        }
        t0 = mb_now();
        if (mb_reset(im, &w) != 0)
            return 1;
        t_reset[r] = mb_now() - t0;
    }
    mb_drop(&w);

    /* tick_env resets by fork: the cost of forking a process that holds one
     * world in private anonymous memory (what the holder is). */
    {
        uint8_t *anon = (uint8_t *)mmap(NULL, im->end, PROT_READ | PROT_WRITE,
                                        MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
        if (anon == MAP_FAILED)
            return 1;
        memcpy(anon, im->base, im->end);
        for (r = 0; r < REPS; r++) {
            double t0 = mb_now();
            pid_t pid = fork();
            if (pid < 0)
                return 1;
            if (pid == 0)
                _exit(0);
            t_fork[r] = mb_now() - t0;
            waitpid(pid, NULL, 0);
        }
        munmap(anon, im->end);
    }
    qsort(t_clone, REPS, sizeof(double), mb_cmp_double);
    qsort(t_reset, REPS, sizeof(double), mb_cmp_double);
    qsort(t_fork, REPS, sizeof(double), mb_cmp_double);
    printf("reset paths (median of %d, ms): clone(mmap+relocate)=%.3f "
           "reset(MADV_DONTNEED+relocate, after 64 steps)=%.3f fork(holder with %zu MB "
           "anonymous)=%.3f reload(checkpoint load + setup)=%.1f\n",
           REPS, t_clone[REPS / 2] * 1e3, t_reset[REPS / 2] * 1e3, im->end >> 20,
           t_fork[REPS / 2] * 1e3, im->load_s * 1e3);
    printf("reset max (ms): clone=%.3f reset=%.3f fork=%.3f\n", t_clone[REPS - 1] * 1e3,
           t_reset[REPS - 1] * 1e3, t_fork[REPS - 1] * 1e3);
    return 0;
}

/* ---- throughput ----------------------------------------------------- */

typedef struct {
    const mb_image_t *im;
    const mb_cfg_t *cfg;
    mb_world_t w;
    int32_t idx;
    _Atomic long steps;
    _Atomic long resets;
    double reset_s;
    double reset_max;
    int rc;
} mb_env_t;

static _Atomic int g_stop;
static pthread_barrier_t g_start;

static void *mb_env_thread(void *arg)
{
    mb_env_t *e = (mb_env_t *)arg;
    mb_ep_t ep;
    uint64_t s = 0xABCDEF00ull + (uint64_t)(uint32_t)e->idx;
    int32_t act[TE_ACT];
    int32_t episode = 0;
    e->rc = -1;
    if (mb_clone(e->im, &e->w) != 0) {
        pthread_barrier_wait(&g_start);
        return NULL;
    }
    mb_episode_start(e->w.sim, &ep, 1 + e->idx);
    pthread_barrier_wait(&g_start);
    while (!atomic_load_explicit(&g_stop, memory_order_relaxed)) {
        mb_action(&s, act);
        mb_episode_step(e->w.sim, &ep, act, e->cfg->frame_skip, e->cfg->max_steps);
        atomic_fetch_add_explicit(&e->steps, 1, memory_order_relaxed);
        if (ep.done) {
            double t0 = mb_now();
            double dt;
            if (ep.err)
                fprintf(stderr, "env %d err %s\n", (int)e->idx, e->w.sim->err);
            if (mb_reset(e->im, &e->w) != 0)
                break;
            episode++;
            mb_episode_start(e->w.sim, &ep, 1 + e->idx + 4096 * episode);
            dt = mb_now() - t0;
            e->reset_s += dt;
            if (dt > e->reset_max)
                e->reset_max = dt;
            atomic_fetch_add_explicit(&e->resets, 1, memory_order_relaxed);
        }
    }
    mb_drop(&e->w);
    e->rc = 0;
    return NULL;
}

static double mb_cpu_s(void)
{
    struct rusage u;
    getrusage(RUSAGE_SELF, &u);
    return (double)u.ru_utime.tv_sec + (double)u.ru_utime.tv_usec * 1e-6
        + (double)u.ru_stime.tv_sec + (double)u.ru_stime.tv_usec * 1e-6;
}

static double mb_sys_s(void)
{
    struct rusage u;
    getrusage(RUSAGE_SELF, &u);
    return (double)u.ru_stime.tv_sec + (double)u.ru_stime.tv_usec * 1e-6;
}

static long mb_sum_steps(mb_env_t *e, int32_t n)
{
    long s = 0;
    int32_t i;
    for (i = 0; i < n; i++)
        s += atomic_load_explicit(&e[i].steps, memory_order_relaxed);
    return s;
}

static int mb_bench(const mb_image_t *im, const mb_cfg_t *cfg)
{
    int32_t n = cfg->envs;
    mb_env_t *e = (mb_env_t *)calloc((size_t)n, sizeof(mb_env_t));
    pthread_t *th = (pthread_t *)calloc((size_t)n, sizeof(pthread_t));
    long s0;
    long s1;
    long resets = 0;
    double reset_s = 0.0;
    double reset_max = 0.0;
    double c0;
    double c1;
    double k0;
    double k1;
    double t0;
    double t1;
    long pss;
    long dirty;
    long hwm;
    long rss;
    int32_t i;
    struct timespec ts;
    if (!e || !th)
        return 1;
    atomic_store(&g_stop, 0);
    pthread_barrier_init(&g_start, NULL, (unsigned)n + 1u);
    for (i = 0; i < n; i++) {
        e[i].im = im;
        e[i].cfg = cfg;
        e[i].idx = i;
        if (pthread_create(&th[i], NULL, mb_env_thread, &e[i]) != 0)
            return 1;
    }
    pthread_barrier_wait(&g_start);
    ts.tv_sec = (time_t)cfg->warmup;
    ts.tv_nsec = (long)((cfg->warmup - (double)ts.tv_sec) * 1e9);
    nanosleep(&ts, NULL);
    s0 = mb_sum_steps(e, n);
    c0 = mb_cpu_s();
    k0 = mb_sys_s();
    t0 = mb_now();
    ts.tv_sec = (time_t)cfg->seconds;
    ts.tv_nsec = (long)((cfg->seconds - (double)ts.tv_sec) * 1e9);
    nanosleep(&ts, NULL);
    s1 = mb_sum_steps(e, n);
    c1 = mb_cpu_s();
    k1 = mb_sys_s();
    t1 = mb_now();
    pss = mb_rollup_kb("Pss");
    dirty = mb_rollup_kb("Private_Dirty");
    rss = mb_status_kb("VmRSS");
    atomic_store(&g_stop, 1);
    for (i = 0; i < n; i++) {
        pthread_join(th[i], NULL);
        if (e[i].rc != 0) {
            fprintf(stderr, "env %d failed\n", (int)i);
            return 1;
        }
        resets += atomic_load(&e[i].resets);
        reset_s += e[i].reset_s;
        if (e[i].reset_max > reset_max)
            reset_max = e[i].reset_max;
    }
    hwm = mb_status_kb("VmHWM");
    {
        double dt = t1 - t0;
        double steps = (double)(s1 - s0);
        printf("bench client=%d envs=%d threads=%d frame_skip=%d seconds=%.1f sps=%.0f "
               "ticks_per_s=%.0f wall_us_per_step=%.1f cpu_us_per_step=%.1f cores_busy=%.1f "
               "kernel_frac=%.3f pss_mb=%.0f private_dirty_mb=%.0f vmrss_mb=%.0f vmhwm_mb=%.0f "
               "resets=%ld reset_mean_ms=%.3f reset_max_ms=%.3f\n",
               g_client, (int)n, (int)n, (int)cfg->frame_skip, dt, steps / dt,
               steps * cfg->frame_skip / dt, dt * n / steps * 1e6, (c1 - c0) / steps * 1e6,
               (c1 - c0) / dt, (k1 - k0) / (c1 - c0), (double)pss / 1024.0,
               (double)dirty / 1024.0, (double)rss / 1024.0, (double)hwm / 1024.0, resets,
               resets ? reset_s / (double)resets * 1e3 : 0.0, reset_max * 1e3);
        fflush(stdout);
    }
    pthread_barrier_destroy(&g_start);
    free(e);
    free(th);
    return 0;
}

static int mb_parse(mb_cfg_t *c, int argc, char **argv)
{
    int i;
    memset(c, 0, sizeof(*c));
    snprintf(c->mode, sizeof(c->mode), "parity");
    snprintf(g_input, sizeof(g_input), "%s", TE_DEFAULT_SCENARIO);
    c->worlds = 16;
    c->ticks = 256;
    c->envs = 32;
    c->seconds = 10.0;
    c->warmup = 2.0;
    c->frame_skip = 4;
    c->max_steps = 1000;
    for (i = 1; i + 1 < argc; i += 2) {
        const char *k = argv[i];
        const char *v = argv[i + 1];
        if (strcmp(k, "--mode") == 0)
            snprintf(c->mode, sizeof(c->mode), "%s", v);
        else if (strcmp(k, "--input") == 0)
            snprintf(g_input, sizeof(g_input), "%s", v);
        else if (strcmp(k, "--worlds") == 0)
            c->worlds = (int32_t)atoi(v);
        else if (strcmp(k, "--ticks") == 0)
            c->ticks = (int32_t)atoi(v);
        else if (strcmp(k, "--envs") == 0)
            c->envs = (int32_t)atoi(v);
        else if (strcmp(k, "--seconds") == 0)
            c->seconds = atof(v);
        else if (strcmp(k, "--warmup") == 0)
            c->warmup = atof(v);
        else if (strcmp(k, "--frame-skip") == 0)
            c->frame_skip = (int32_t)atoi(v);
        else if (strcmp(k, "--max-steps") == 0)
            c->max_steps = (int32_t)atoi(v);
        else if (strcmp(k, "--tile-updates") == 0)
            g_tile_updates = atoi(v);
        else if (strcmp(k, "--arena") == 0)
            g_arena = atoi(v);
        else if (strcmp(k, "--client") == 0)
            g_client = atoi(v);
        else if (strcmp(k, "--player-full") == 0)
            g_player_full = atoi(v);
        else if (strcmp(k, "--locomotion") == 0)
            g_locomotion = atoi(v);
        else if (strcmp(k, "--spawns") == 0)
            g_spawns = atoi(v);
        else if (strcmp(k, "--battle") == 0)
            g_battle = atoi(v);
        else {
            fprintf(stderr, "unknown argument %s\n", k);
            return 2;
        }
    }
    if (c->worlds < 1 || c->worlds > MB_MAX_ENVS || c->envs < 1 || c->envs > MB_MAX_ENVS
        || c->frame_skip < 1 || c->ticks < c->frame_skip || c->seconds <= 0.0
        || c->warmup < 0.0) {
        fprintf(stderr, "usage: tick_mt_bench --mode parity|bench|memory [--input CK] "
                        "[--worlds N] [--ticks T] [--envs E] [--seconds S] [--warmup W] "
                        "[--frame-skip K] [--max-steps M] [--tile-updates 0|1] [--arena 0|1] "
                        "[--client 0|1] [--player-full 0|1]\n");
        return 2;
    }
    return 0;
}

int main(int argc, char **argv)
{
    mb_cfg_t cfg;
    mb_image_t im;
    int rc = mb_parse(&cfg, argc, argv);
    if (rc)
        return rc;
    g_off_sim = mb_rup(sizeof(mb_hdr_t), MB_PAGE);
    g_off_ck = g_off_sim + mb_rup(sizeof(tr_tick_sim_t), MB_PAGE);
    g_off_arena = g_off_ck + mb_rup(sizeof(tr_tick_checkpoint_t), MB_PAGE);
    if (mb_image_build(&im) != 0)
        return 1;
    printf("image built: %zu bytes, %zu relocations (%zu to a different offset and %zu not a "
           "pointer in the first build), %zu other words differ between builds, load %.3f s\n",
           im.end, im.nreloc, im.shifted, im.mismatch, im.outside, im.load_s);
    fflush(stdout);
    if (strcmp(cfg.mode, "parity") == 0)
        return mb_parity(&im, &cfg);
    if (strcmp(cfg.mode, "bench") == 0)
        return mb_bench(&im, &cfg);
    if (strcmp(cfg.mode, "diff") == 0)
        return mb_diff(&im, &cfg);
    if (strcmp(cfg.mode, "memory") == 0)
        return mb_memory(&im, &cfg);
    fprintf(stderr, "unknown mode %s\n", cfg.mode);
    return 2;
}
