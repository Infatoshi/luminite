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

extern char __executable_start, etext, edata, end;

static int fc_writes(int32_t ticks, int32_t envs);
static uint8_t *g_wr_lo;
static size_t g_wr_pages;
static uint8_t *g_wr_hit;
static int g_wr_quiet;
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
        }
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

static void fc_attrib(const uint8_t *hit, uintptr_t lo, size_t pages)
{
    int s, i, l;
    size_t k, j;
    long pages_of[4096];
    const tr_tick_checkpoint_t *ck = &g_fc_ck;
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

int main(int argc, char **argv)
{
    if (argc < 3 || (argc < 4 && strcmp(argv[1], "scan") && strcmp(argv[1], "writes"))) {
        fprintf(stderr, "usage: full_cpu export SCENARIO BLOB | cmp SCENARIO RESULTS [jobs]\n");
        return 2;
    }
    if (fc_load(argv[2]))
        return 1;
    if (!strcmp(argv[1], "scan"))
        return fc_scan();
    if (!strcmp(argv[1], "writes"))
        return fc_writes(argc > 3 ? atoi(argv[3]) : 200, argc > 4 ? atoi(argv[4]) : 4);
    if (!strcmp(argv[1], "export"))
        return fc_export(argv[3]);
    if (!strcmp(argv[1], "cmp"))
        return fc_cmp(argv[3], argc > 4 ? atoi(argv[4]) : 8);
    return 2;
}
