/* full_gpu: the whole hellstone tick (gen_full.py units) on the GPU, one
 * env per thread, from full_cpu's blob.
 *
 *   full_gpu BLOB RESULTS [envs] [ticks] [seed0]
 *
 * Each env gets its own copy of the sim and the world tiles, seed seed0 + i
 * and fp_action.h's scripted actions. Pass 1 runs up to `ticks` ticks and
 * finds where each env stops (a cold site: code the GPU does not run, or a
 * fail-closed site). Pass 2 reruns every env from the blob for exactly its
 * complete ticks and writes the sims and world hashes to RESULTS for
 * `full_cpu cmp`. Prints the stop sites by count.
 */
#include "tg_full_pre.h"
#include <cuda.h>
#include "terraria/tick_sim.h"
#include "terraria/tick_driver.h"
#include "terraria/tick_checkpoint.h"
#include "terraria/client_frame.h"
#include "terraria/collision_tile.h"
#include "fp_action.h"
#include <cstdio>
#include <cstdlib>
#include <algorithm>
#include <map>
#include <string>
#include <vector>

__device__ int *tg_cold_site;
__device__ int *tg_fail_site;
/* Census mode: hits per cold site (open addressing on the site number). */
#define TG_CENSUS_CAP 8192
__device__ unsigned tg_census_key[TG_CENSUS_CAP];
__device__ unsigned long long tg_census_hits[TG_CENSUS_CAP];
__device__ int tg_census_on;
__device__ int tg_dbg[8];

__host__ __device__ void tg_cold(unsigned site)
{
#ifdef __CUDA_ARCH__
    int t = blockIdx.x * blockDim.x + threadIdx.x;
    if (!tg_cold_site[t])
        tg_cold_site[t] = (int)site;
    /* The env goes to the CPU from the start of this tick: end the thread
     * here, so no caller acts on the stub's return value (k_run stores the
     * env's progress before every tick). */
    __threadfence();
    asm volatile("exit;");
    if (tg_census_on) {
        unsigned h = (site * 2654435761u) % TG_CENSUS_CAP;
        for (int probe = 0; probe < TG_CENSUS_CAP; probe++, h = (h + 1) % TG_CENSUS_CAP) {
            unsigned k = atomicCAS(&tg_census_key[h], 0u, site);
            if (k == 0u || k == site) {
                atomicAdd(&tg_census_hits[h], 1ull);
                break;
            }
        }
    }
#else
    (void)site;
    abort(); /* the host never runs the units */
#endif
}

__device__ int tg_dev_fail(const void *sim, int code, unsigned site)
{
    int t = blockIdx.x * blockDim.x + threadIdx.x;
    (void)sim;
    if (!tg_fail_site[t])
        tg_fail_site[t] = (int)site;
    return code;
}

__device__ int tg_d_strcmp(const char *a, const char *b)
{
    while (*a && *a == *b) {
        a++;
        b++;
    }
    return (int)(unsigned char)*a - (int)(unsigned char)*b;
}

__device__ int tg_d_strncmp(const char *a, const char *b, size_t n)
{
    for (; n; n--, a++, b++) {
        if (*a != *b || !*a)
            return (int)(unsigned char)*a - (int)(unsigned char)*b;
    }
    return 0;
}

__device__ size_t tg_d_strlen(const char *a)
{
    size_t n = 0;
    while (a[n])
        n++;
    return n;
}

__device__ int tg_d_memcmp(const void *a, const void *b, size_t n)
{
    const unsigned char *x = (const unsigned char *)a, *y = (const unsigned char *)b;
    for (; n; n--, x++, y++)
        if (*x != *y)
            return (int)*x - (int)*y;
    return 0;
}

__device__ long tg_d_strtol(const char *s, char **end, int base)
{
    /* Base 10 (the tick's phase names: "npc[12]"). */
    long v = 0;
    int neg = 0;
    const char *p = s;
    (void)base;
    while (*p == ' ' || *p == '\t')
        p++;
    if (*p == '-' || *p == '+')
        neg = *p++ == '-';
    const char *d = p;
    while (*p >= '0' && *p <= '9')
        v = v * 10 + (*p++ - '0');
    if (end)
        *end = (char *)(p == d ? s : p);
    return neg ? -v : v;
}

__device__ int tg_d_atoi(const char *s)
{
    return (int)tg_d_strtol(s, nullptr, 10);
}

__device__ void *tg_d_memmove(void *d, const void *s, size_t n)
{
    unsigned char *a = (unsigned char *)d;
    const unsigned char *b = (const unsigned char *)s;
    if (a < b)
        for (size_t k = 0; k < n; k++)
            a[k] = b[k];
    else
        for (size_t k = n; k > 0; k--)
            a[k - 1] = b[k - 1];
    return d;
}

__device__ char *tg_d_strchr(const char *s, int c)
{
    for (;; s++) {
        if (*s == (char)c)
            return (char *)s;
        if (!*s)
            return nullptr;
    }
}

__device__ char *tg_d_strrchr(const char *s, int c)
{
    const char *r = nullptr;
    for (;; s++) {
        if (*s == (char)c)
            r = s;
        if (!*s)
            return (char *)r;
    }
}

__device__ char *tg_d_strncpy(char *d, const char *s, size_t n)
{
    size_t k = 0;
    for (; k < n && s[k]; k++)
        d[k] = s[k];
    for (; k < n; k++)
        d[k] = 0;
    return d;
}

__device__ char *tg_d_strcpy(char *d, const char *s)
{
    size_t k = 0;
    for (; s[k]; k++)
        d[k] = s[k];
    d[k] = 0;
    return d;
}

/* The CUDA device heap (cudaLimitMallocHeapSize). The CPU's malloc does
 * not fail, so a NULL here ends the env (cold site 3) instead of letting
 * the tick take its NULL path. */
__device__ void *tg_d_malloc(size_t sz)
{
    void *p = malloc(sz);
    if (!p && sz)
        tg_cold(3u);
    return p;
}

__device__ void *tg_d_calloc(size_t n, size_t sz)
{
    void *p = tg_d_malloc(n * sz);
    if (p)
        memset(p, 0, n * sz);
    return p;
}

__device__ char *tg_d_strstr(const char *h, const char *n)
{
    if (!*n)
        return (char *)h;
    for (; *h; h++) {
        const char *a = h, *b = n;
        while (*a && *b && *a == *b) {
            a++;
            b++;
        }
        if (!*b)
            return (char *)h;
    }
    return nullptr;
}

__device__ void tg_d_abort(void)
{
    tg_cold(2u);
}

__global__ void k_run(tr_tick_sim_t *sims, int n, int ticks, const int32_t *limit, int32_t *done,
                      int32_t *stop_rc)
{
    int i = blockIdx.x * blockDim.x + threadIdx.x;
    if (i >= n)
        return;
    tr_tick_sim_t *s = &sims[i];
    int lim = limit ? limit[i] : ticks;
    if (i == 0 && tg_census_on > 1) {
        tg_dbg[0] = s->player_count;
        tg_dbg[1] = s->world.my_player;
        tg_dbg[2] = s->player_update_full;
        tg_dbg[3] = (int)offsetof(tr_tick_sim_t, player_count);
    }
    int t;
    int rc = 0;
    for (t = 0; t < lim; t++) {
        tr_tick_action_t act;
        done[i] = t;
        stop_rc[i] = 0;
        tr_tick_action_idle(&act);
        FP_SET_ACTION(&act, i, t);
        rc = tr_client_frame_before_tick(s, 0);
        if (rc == TR_TICK_OK)
            rc = tr_tick_apply_action(s, &act);
        if (rc == TR_TICK_OK) {
            tr_client_frame_after_action(s, act.mouse_left || act.use, act.mouse_right || act.interact);
            rc = tr_tick_run_in_world(s);
        }
        if (rc != TR_TICK_OK || (tg_cold_site[i] && !tg_census_on))
            break;
    }
    done[i] = t;
    stop_rc[i] = rc;
    if (i == 0 && tg_census_on > 1) {
        tg_dbg[4] = s->player_count;
        tg_dbg[5] = s->world.my_player;
        tg_dbg[6] = rc;
        tg_dbg[7] = (int)s->players[0].active;
    }
}

#define CK(x) do { cudaError_t e_ = (x); if (e_ != cudaSuccess) { \
    fprintf(stderr, "%s:%d %s\n", __FILE__, __LINE__, cudaGetErrorString(e_)); exit(1); } } while (0)

struct Blob {
    fp_blob_t b;
    std::vector<uint8_t> sim;
    std::vector<uint8_t> arr[5];
    std::vector<std::pair<int32_t, std::vector<uint8_t>>> pools; /* side pools after setup */
    fp_tree_t tree;                /* the relocatable checkpoint */
    std::vector<uint8_t> ck;       /* the checkpoint struct */
    std::vector<uint8_t> bin;      /* the binary's static data */
    std::vector<uint8_t> arena;    /* the tree arena */
    uint64_t touch_lo = 0;         /* page-aligned host address of touch[0] */
    std::vector<uint8_t> touch;    /* arena pages the tick touches (empty: all) */
};

static void load_blob(const char *path, Blob &bl)
{
    FILE *f = fopen(path, "rb");
    if (!f || fread(&bl.b, sizeof(bl.b), 1, f) != 1 || bl.b.magic != FP_MAGIC) {
        fprintf(stderr, "bad blob %s\n", path);
        exit(1);
    }
    if (bl.b.sim_bytes != sizeof(tr_tick_sim_t)) {
        fprintf(stderr, "sim size: blob %u, units %zu\n", bl.b.sim_bytes, sizeof(tr_tick_sim_t));
        exit(1);
    }
    bl.sim.resize(bl.b.sim_bytes);
    if (fread(bl.sim.data(), 1, bl.sim.size(), f) != bl.sim.size())
        exit(1);
    size_t n = (size_t)bl.b.width * (size_t)bl.b.height;
    for (int k = 0; k < 5; k++) {
        bl.arr[k].resize(n * bl.b.tile_bytes[k]);
        if (fread(bl.arr[k].data(), 1, bl.arr[k].size(), f) != bl.arr[k].size())
            exit(1);
    }
    int32_t np = 0;
    if (fread(&np, sizeof(np), 1, f) != 1)
        exit(1);
    for (int q = 0; q < np; q++) {
        int32_t id;
        uint64_t sz;
        if (fread(&id, sizeof(id), 1, f) != 1 || fread(&sz, sizeof(sz), 1, f) != 1)
            exit(1);
        bl.pools.emplace_back(id, std::vector<uint8_t>(sz));
        if (fread(bl.pools.back().second.data(), 1, sz, f) != sz)
            exit(1);
    }
    if (fread(&bl.tree, sizeof(bl.tree), 1, f) != 1) {
        fprintf(stderr, "blob has no checkpoint tree (old full_cpu export)\n");
        exit(1);
    }
    if (bl.tree.ck_bytes != sizeof(tr_tick_checkpoint_t)) {
        fprintf(stderr, "checkpoint size: blob %llu, units %zu\n", (unsigned long long)bl.tree.ck_bytes,
                sizeof(tr_tick_checkpoint_t));
        exit(1);
    }
    bl.ck.resize(bl.tree.ck_bytes);
    bl.bin.resize(bl.tree.bin_hi - bl.tree.bin_lo);
    bl.arena.resize(bl.tree.arena_used);
    if (fread(bl.ck.data(), 1, bl.ck.size(), f) != bl.ck.size()
        || fread(bl.bin.data(), 1, bl.bin.size(), f) != bl.bin.size()
        || fread(bl.arena.data(), 1, bl.arena.size(), f) != bl.arena.size())
        exit(1);
    uint32_t magic = 0;
    if (fread(&magic, sizeof(magic), 1, f) == 1 && magic == 0x48434f54u) {
        uint64_t np = 0;
        if (fread(&bl.touch_lo, 8, 1, f) != 1 || fread(&np, 8, 1, f) != 1)
            exit(1);
        bl.touch.resize(np);
        if (fread(bl.touch.data(), 1, np, f) != np)
            exit(1);
    }
    fclose(f);
}

/* Where an env's host pointers go on the device. */
struct Reloc {
    uint64_t arena_lo, arena_hi, bin_lo, bin_hi, ck_lo, ck_hi, sim;
    uint64_t world[5];
    uint64_t d_arena, d_bin, d_ck, d_sim;
    uint64_t d_world[5];
};

struct Dev {
    tr_tick_sim_t *sims = nullptr;
    tr_tick_checkpoint_t *cks = nullptr;
    std::vector<void *> arrs;
    std::vector<uint8_t *> arenas; /* per env tree arena */
    std::vector<Reloc> relocs;     /* per env: host ranges to device copies */
    uint8_t *bin = nullptr;        /* the binary's static data, shared */
};

/* The inverse: a device copy's address back to the host address it
 * stands for (a dumped pool compares with the CPU's). */
static inline uint64_t unreloc_word(const Reloc &r, uint64_t v, uint64_t arena_bytes, uint64_t bin_bytes)
{
    if (v >= r.d_ck && v < r.d_ck + (r.ck_hi - r.ck_lo))
        return v - r.d_ck + r.ck_lo;
    if (v >= r.d_arena && v < r.d_arena + arena_bytes)
        return v - r.d_arena + r.arena_lo;
    if (v >= r.d_bin && v < r.d_bin + bin_bytes)
        return v - r.d_bin + r.bin_lo;
    for (int k = 0; k < 5; k++)
        if (v == r.d_world[k])
            return r.world[k];
    if (v == r.d_sim)
        return r.sim;
    return v;
}

__host__ __device__ static inline uint64_t reloc_word(const Reloc &r, uint64_t v)
{
    if (v >= r.ck_lo && v < r.ck_hi)
        return v - r.ck_lo + r.d_ck;
    if (v >= r.arena_lo && v < r.arena_hi)
        return v - r.arena_lo + r.d_arena;
    if (v >= r.bin_lo && v < r.bin_hi)
        return v - r.bin_lo + r.d_bin;
    for (int k = 0; k < 5; k++)
        if (v == r.world[k])
            return r.d_world[k];
    if (v == r.sim)
        return r.d_sim;
    return v;
}

/* Rebase every 8-byte word of a relocated block (the tree arena, the
 * checkpoint struct) that points into a host range. */
__global__ void k_reloc(uint64_t *w, size_t n, Reloc r)
{
    for (size_t k = (size_t)blockIdx.x * blockDim.x + threadIdx.x; k < n; k += (size_t)gridDim.x * blockDim.x)
        w[k] = reloc_word(r, w[k]);
}

#define CU(x) do { CUresult e_ = (x); if (e_ != CUDA_SUCCESS) { const char *m_ = ""; \
    cuGetErrorString(e_, &m_); fprintf(stderr, "%s:%d %s\n", __FILE__, __LINE__, m_); exit(1); } } while (0)

/* The env's tree arena with only its touched 2 MB granules backed (CUDA
 * virtual memory): the arena's offsets are kept, so pointers rebase as one
 * range; a granule outside the touch set is unmapped and faults. The host
 * arena's 2 MB alignment is kept so host granules are device granules. */
static size_t g_gran;
static std::vector<std::pair<size_t, size_t>> g_spans; /* mapped [lo, hi) arena offsets */

static uint8_t *vmm_arena(const Blob &bl, Dev &d, int i)
{
    (void)d;
    if (!g_gran) {
        CUmemAllocationProp prop = {};
        prop.type = CU_MEM_ALLOCATION_TYPE_PINNED;
        prop.location.type = CU_MEM_LOCATION_TYPE_DEVICE;
        prop.location.id = 0;
        CU(cuMemGetAllocationGranularity(&g_gran, &prop, CU_MEM_ALLOC_GRANULARITY_MINIMUM));
    }
    uint64_t lo = bl.tree.arena_lo, used = bl.tree.arena_used;
    uint64_t glo = lo / g_gran * g_gran;                       /* host granule start */
    uint64_t span = ((lo + used + g_gran - 1) / g_gran * g_gran) - glo;
    std::vector<uint8_t> need(span / g_gran, 0);
    for (size_t pg = 0; pg < bl.touch.size(); pg++)
        if (bl.touch[pg]) {
            uint64_t a = bl.touch_lo + pg * 4096;
            need[(a - glo) / g_gran] = 1;
            need[(a + 4095 - glo) / g_gran] = 1;
        }
    CUdeviceptr va;
    CU(cuMemAddressReserve(&va, span, g_gran, 0, 0));
    CUmemAllocationProp prop = {};
    prop.type = CU_MEM_ALLOCATION_TYPE_PINNED;
    prop.location.type = CU_MEM_LOCATION_TYPE_DEVICE;
    prop.location.id = 0;
    CUmemAccessDesc acc = {};
    acc.location = prop.location;
    acc.flags = CU_MEM_ACCESS_FLAGS_PROT_READWRITE;
    size_t mapped = 0;
    bool first = g_spans.empty();
    for (size_t g = 0; g < need.size(); g++) {
        if (!need[g])
            continue;
        CUmemGenericAllocationHandle h;
        CU(cuMemCreate(&h, g_gran, &prop, 0));
        CU(cuMemMap(va + g * g_gran, g_gran, 0, h, 0));
        CU(cuMemSetAccess(va + g * g_gran, g_gran, &acc, 1));
        CU(cuMemRelease(h));
        mapped++;
        if (first) {
            /* arena offsets this granule covers (for copy and relocation) */
            int64_t a = (int64_t)(glo + g * g_gran) - (int64_t)lo;
            int64_t b = a + (int64_t)g_gran;
            if (a < 0)
                a = 0;
            if (b > (int64_t)used)
                b = (int64_t)used;
            if (b > a)
                g_spans.push_back({(size_t)a, (size_t)b});
        }
    }
    if (i == 0)
        printf("arena: %zu of %zu %zu MB granules backed per env (%zu MB instead of %zu MB)\n", mapped,
               need.size(), g_gran >> 20, mapped * g_gran >> 20, (size_t)(used >> 20));
    return (uint8_t *)(va + (lo - glo));
}

/* Fresh device state for n envs: the blob's sim seeded per env, each env's
 * own checkpoint holding only the world (every other checkpoint member is
 * cold on the GPU) and its own tile arrays. */
static void upload(const Blob &bl, int n, int seed0, Dev &d)
{
    size_t tiles = (size_t)bl.b.width * (size_t)bl.b.height;
    std::vector<uint8_t> host(sizeof(tr_tick_sim_t));
    tr_tick_checkpoint_t *hck = (tr_tick_checkpoint_t *)calloc(1, sizeof(tr_tick_checkpoint_t));
    if (!d.sims) {
        CK(cudaMalloc(&d.sims, sizeof(tr_tick_sim_t) * (size_t)n));
        CK(cudaMalloc(&d.cks, sizeof(tr_tick_checkpoint_t) * (size_t)n));
        d.arrs.resize((size_t)n * 5);
        d.arenas.resize((size_t)n);
        d.relocs.resize((size_t)n);
        for (int i = 0; i < n; i++) {
            for (int k = 0; k < 5; k++)
                CK(cudaMalloc(&d.arrs[(size_t)i * 5 + k], bl.arr[k].size()));
            if (bl.touch.empty())
                CK(cudaMalloc(&d.arenas[i], bl.arena.size()));
            else
                d.arenas[i] = vmm_arena(bl, d, i);
        }
        CK(cudaMalloc(&d.bin, bl.bin.size()));
        CK(cudaMemcpy(d.bin, bl.bin.data(), bl.bin.size(), cudaMemcpyHostToDevice));
    }
    for (int i = 0; i < n; i++) {
        tr_tick_sim_t *s = (tr_tick_sim_t *)host.data();
        memcpy(host.data(), bl.sim.data(), host.size());
        /* The scene scan cache (biomes.c) is a CPU speed cache kept in the
         * checkpoint's chunk generations; the uncached scan gives the same
         * metrics. */
        s->scene_scan_cache = 0;
        /* The side pools that exist after setup, in device memory (pools
         * made later come from the device heap, tr_tick_sim_pool). */
        for (int k = 0; k < TR_TICK_SIM_POOL_IDS; k++)
            s->pool_ptr[k] = nullptr;
        /* The env's checkpoint: the CPU's struct and tree arena, every pointer
         * into them, the static data or the world rebased to this env's
         * device copies. */
        Reloc r;
        r.arena_lo = bl.tree.arena_lo;
        r.arena_hi = bl.tree.arena_lo + bl.tree.arena_used;
        r.bin_lo = bl.tree.bin_lo;
        r.bin_hi = bl.tree.bin_hi;
        r.ck_lo = bl.tree.ck_addr;
        r.ck_hi = bl.tree.ck_addr + bl.tree.ck_bytes;
        r.sim = bl.tree.sim_addr;
        for (int k = 0; k < 5; k++) {
            r.world[k] = bl.tree.world[k];
            r.d_world[k] = (uint64_t)d.arrs[(size_t)i * 5 + k];
        }
        r.d_arena = (uint64_t)d.arenas[i];
        r.d_bin = (uint64_t)d.bin;
        r.d_ck = (uint64_t)&d.cks[i];
        r.d_sim = (uint64_t)&d.sims[i];
        d.relocs[i] = r;
        CK(cudaMemcpy(&d.cks[i], bl.ck.data(), bl.ck.size(), cudaMemcpyHostToDevice));
        if (bl.touch.empty()) {
            CK(cudaMemcpy(d.arenas[i], bl.arena.data(), bl.arena.size(), cudaMemcpyHostToDevice));
            k_reloc<<<1024, 256>>>((uint64_t *)d.arenas[i], bl.arena.size() / 8, r);
        } else {
            for (auto &sp : g_spans) {
                size_t a = sp.first & ~(size_t)7, b = sp.second & ~(size_t)7;
                CK(cudaMemcpy(d.arenas[i] + a, bl.arena.data() + a, b - a, cudaMemcpyHostToDevice));
                k_reloc<<<256, 256>>>((uint64_t *)(d.arenas[i] + a), (b - a) / 8, r);
            }
        }
        k_reloc<<<64, 256>>>((uint64_t *)&d.cks[i], bl.ck.size() / 8, r);
        CK(cudaGetLastError());
        /* Side pools may hold tree pointers too (rebased the same way). */
        for (auto &pl : bl.pools) {
            void *dp;
            CK(cudaMalloc(&dp, pl.second.size()));
            CK(cudaMemcpy(dp, pl.second.data(), pl.second.size(), cudaMemcpyHostToDevice));
            k_reloc<<<64, 256>>>((uint64_t *)dp, pl.second.size() / 8, r);
            s->pool_ptr[pl.first] = dp;
        }
        /* The sim's pointers into the checkpoint, rebased on the host. */
        s->ck = (tr_tick_checkpoint_t *)reloc_word(r, (uint64_t)s->ck);
        for (size_t q = 0; q < sizeof(s->world_bind_fp) / sizeof(s->world_bind_fp[0]); q++)
            s->world_bind_fp[q] = (tr_ck_field_t *)reloc_word(r, (uint64_t)s->world_bind_fp[q]);
        CK(cudaMemcpy(&d.sims[i], host.data(), host.size(), cudaMemcpyHostToDevice));
        for (int k = 0; k < 5; k++)
            CK(cudaMemcpy(d.arrs[(size_t)i * 5 + k], bl.arr[k].data(), bl.arr[k].size(),
                          cudaMemcpyHostToDevice));
    }
    (void)tiles;
    (void)seed0;
    free(hck);
}

/* Free the side pools a pass made on the device heap (the heap outlives
 * kernels; a replay must start from an empty heap). blob_mask: the pools
 * uploaded from the blob (cudaMalloc, not the heap). */
__global__ void k_free_pools(tr_tick_sim_t *sims, int n, unsigned long long blob_mask)
{
    int i = blockIdx.x * blockDim.x + threadIdx.x;
    if (i >= n)
        return;
    for (int k = 0; k < TR_TICK_SIM_POOL_IDS; k++) {
        if (sims[i].pool_ptr[k] && !((blob_mask >> k) & 1ull))
            free(sims[i].pool_ptr[k]);
        sims[i].pool_ptr[k] = nullptr;
    }
}

__global__ void k_copy(uint8_t *dst, const uint8_t *src, size_t n)
{
    for (size_t k = (size_t)blockIdx.x * blockDim.x + threadIdx.x; k < n; k += (size_t)gridDim.x * blockDim.x)
        dst[k] = src[k];
}

__device__ void tg_envinit_all(int t);

__global__ void k_seed(tr_tick_sim_t *sims, int n, int seed0)
{
    int i = blockIdx.x * blockDim.x + threadIdx.x;
    if (i >= n)
        return;
    tg_envinit_all(i);
    /* What tr_tick_sim_load does to process state after binding the sim:
     * the live Main.tileSolid tables (collision_tile.c), and the per-call
     * statics it resets (0, the device copies' start). */
    tr_collision_set_live_tables(sims[i].world.tile_solid, sims[i].world.tile_solid_top);
    tr_rng_stream_seed(&sims[i].main_rand, seed0 + i);
    sims[i].main_rand.verify = 0;
    sims[i].main_rand.calls = nullptr;
}

static std::map<int, std::string> cold_names(const char *path)
{
    std::map<int, std::string> m;
    FILE *f = fopen(path, "r");
    char line[512];
    while (f && fgets(line, sizeof(line), f)) {
        int site;
        char name[256];
        if (sscanf(line, "%d %255s", &site, name) == 2)
            m[site] = std::string(name) + " (" + std::string(strchr(strchr(line, ' ') + 1, ' ') + 1);
    }
    if (f)
        fclose(f);
    for (auto &kv : m)
        if (!kv.second.empty() && kv.second.back() == '\n')
            kv.second.back() = ')';
    return m;
}

int main(int argc, char **argv)
{
    if (argc < 3) {
        fprintf(stderr, "usage: full_gpu BLOB RESULTS [envs] [ticks] [seed0]\n");
        return 2;
    }
    int n = argc > 3 ? atoi(argv[3]) : 32;
    int ticks = argc > 4 ? atoi(argv[4]) : 600;
    int seed0 = argc > 5 ? atoi(argv[5]) : 1000;
    /* FP_CENSUS=1: cold sites record a hit and the env keeps running (its
     * state is no longer exact after the first one); prints the sites by
     * hits and stops after pass 1. */
    int census = getenv("FP_CENSUS") ? atoi(getenv("FP_CENSUS")) : 0;
    Blob bl;
    load_blob(argv[1], bl);
    if (getenv("FP_DEBUG")) {
        const tr_tick_sim_t *hs = (const tr_tick_sim_t *)bl.sim.data();
        printf("blob: player_count %d my_player %d npc_count %d players[0].active %d off(player_count) %zu\n",
               hs->player_count, hs->world.my_player, hs->npc_count, (int)hs->players[0].active,
               offsetof(tr_tick_sim_t, player_count));
    }
    /* FP_STACK_KB: the per-thread device stack (-O0 builds keep every local
     * on it). CUDA reserves it for every resident thread of the GPU. */
    size_t stack_kb = getenv("FP_STACK_KB") ? (size_t)atoi(getenv("FP_STACK_KB")) : 32;
    CK(cudaDeviceSetLimit(cudaLimitStackSize, stack_kb * 1024));
    /* FP_HEAP_MB: the device heap (tr_tick_sim_pool's pools and the tick's
     * malloc calls). A NULL from malloc changes the tick's path. */
    size_t heap_mb = getenv("FP_HEAP_MB") ? (size_t)atoi(getenv("FP_HEAP_MB")) : 256;
    CK(cudaDeviceSetLimit(cudaLimitMallocHeapSize, heap_mb << 20));
    Dev d;
    int32_t *d_done, *d_rc, *d_cold, *d_fail, *d_limit;
    CK(cudaMalloc(&d_done, sizeof(int32_t) * n));
    CK(cudaMalloc(&d_rc, sizeof(int32_t) * n));
    CK(cudaMalloc(&d_cold, sizeof(int32_t) * n));
    CK(cudaMalloc(&d_fail, sizeof(int32_t) * n));
    CK(cudaMalloc(&d_limit, sizeof(int32_t) * n));
    CK(cudaMemcpyToSymbol(tg_cold_site, &d_cold, sizeof(d_cold)));
    CK(cudaMemcpyToSymbol(tg_fail_site, &d_fail, sizeof(d_fail)));
    std::vector<int32_t> done(n), rc(n), cold(n), fail(n);
    CK(cudaMemcpyToSymbol(tg_census_on, &census, sizeof(census)));

    unsigned long long blob_mask = 0;
    for (auto &pl : bl.pools)
        blob_mask |= 1ull << pl.first;
    for (int pass = 1; pass <= 2; pass++) {
        if (pass == 2) {
            k_free_pools<<<(n + 31) / 32, 32>>>(d.sims, n, blob_mask);
            CK(cudaDeviceSynchronize());
        }
        upload(bl, n, seed0, d);
        CK(cudaMemset(d_cold, 0, sizeof(int32_t) * n));
        CK(cudaMemset(d_fail, 0, sizeof(int32_t) * n));
        int bs = 32;
        k_seed<<<(n + bs - 1) / bs, bs>>>(d.sims, n, seed0);
        CK(cudaGetLastError());
        if (pass == 2)
            CK(cudaMemcpy(d_limit, done.data(), sizeof(int32_t) * n, cudaMemcpyHostToDevice));
        cudaEvent_t e0, e1;
        cudaEventCreate(&e0);
        cudaEventCreate(&e1);
        cudaEventRecord(e0);
        k_run<<<(n + bs - 1) / bs, bs>>>(d.sims, n, ticks, pass == 2 ? d_limit : nullptr, d_done, d_rc);
        CK(cudaGetLastError());
        cudaEventRecord(e1);
        CK(cudaDeviceSynchronize());
        float ms = 0;
        cudaEventElapsedTime(&ms, e0, e1);
        if (pass == 1) {
            CK(cudaMemcpy(done.data(), d_done, sizeof(int32_t) * n, cudaMemcpyDeviceToHost));
            CK(cudaMemcpy(rc.data(), d_rc, sizeof(int32_t) * n, cudaMemcpyDeviceToHost));
            CK(cudaMemcpy(cold.data(), d_cold, sizeof(int32_t) * n, cudaMemcpyDeviceToHost));
            CK(cudaMemcpy(fail.data(), d_fail, sizeof(int32_t) * n, cudaMemcpyDeviceToHost));
            long total = 0;
            for (int i = 0; i < n; i++)
                total += done[i];
            printf("pass 1: %d envs, %ld env-ticks in %.1f ms (%.0f env-ticks/s)\n", n, total, ms,
                   total / (ms / 1000.0));
            std::map<int, int> cold_count, fail_count;
            int ran_all = 0;
            for (int i = 0; i < n; i++) {
                if (cold[i])
                    cold_count[cold[i]]++;
                else if (rc[i])
                    fail_count[fail[i]]++;
                else
                    ran_all++;
            }
            auto names = cold_names(argc > 6 ? argv[6] : "gen/cold_sites.txt");
            printf("ran all %d ticks: %d envs\n", ticks, ran_all);
            for (auto &kv : cold_count)
                printf("cold %5d envs  site %d %s\n", kv.second, kv.first, names[kv.first].c_str());
            for (auto &kv : fail_count)
                printf("fail %5d envs  site %d (unit %d line %d)\n", kv.second, kv.first, kv.first / 100000,
                       kv.first % 100000);
            if (census > 1) {
                int dbg[8];
                CK(cudaMemcpyFromSymbol(dbg, tg_dbg, sizeof(dbg)));
                printf("device env0 at start: player_count %d my_player %d player_update_full %d off %d\n",
                       dbg[0], dbg[1], dbg[2], dbg[3]);
                printf("device env0 at stop: player_count %d my_player %d rc %d active %d\n", dbg[4], dbg[5],
                       dbg[6], dbg[7]);
            }
            if (census) {
                std::vector<unsigned> keys(TG_CENSUS_CAP);
                std::vector<unsigned long long> hits(TG_CENSUS_CAP);
                CK(cudaMemcpyFromSymbol(keys.data(), tg_census_key, sizeof(unsigned) * TG_CENSUS_CAP));
                CK(cudaMemcpyFromSymbol(hits.data(), tg_census_hits, sizeof(unsigned long long) * TG_CENSUS_CAP));
                std::vector<std::pair<unsigned long long, unsigned>> v;
                for (int k = 0; k < TG_CENSUS_CAP; k++)
                    if (keys[k])
                        v.push_back({hits[k], keys[k]});
                std::sort(v.rbegin(), v.rend());
                printf("census: %zu cold sites hit\n", v.size());
                for (auto &e : v)
                    printf("census %10llu  %s\n", e.first, names[(int)e.second].c_str());
                return 0;
            }
        }
    }
    /* Pass 2 results: sims and world hashes. */
    FILE *f = fopen(argv[2], "wb");
    int32_t hdr[4] = {n, ticks, seed0, (int32_t)sizeof(tr_tick_sim_t)};
    fwrite(hdr, sizeof(hdr), 1, f);
    std::vector<uint8_t> sim(sizeof(tr_tick_sim_t));
    std::vector<uint8_t> a;
    std::vector<int32_t> done2(n), cold2(n);
    CK(cudaMemcpy(done2.data(), d_done, sizeof(int32_t) * n, cudaMemcpyDeviceToHost));
    CK(cudaMemcpy(cold2.data(), d_cold, sizeof(int32_t) * n, cudaMemcpyDeviceToHost));
    int replay_bad = 0;
    for (int i = 0; i < n; i++) {
        fp_result_t r;
        memset(&r, 0, sizeof(r));
        r.ticks = done[i];
        r.stop_rc = rc[i];
        r.cold_site = cold[i];
        r.fail_site = fail[i];
        if (done2[i] != done[i] || cold2[i])
            replay_bad++;
        uint64_t h = 1469598103934665603ull;
        for (int k = 0; k < 5; k++) {
            a.resize(bl.arr[k].size());
            CK(cudaMemcpy(a.data(), d.arrs[(size_t)i * 5 + k], a.size(), cudaMemcpyDeviceToHost));
            h = fp_fnv(h, a.data(), a.size());
        }
        r.world_hash = h;
        CK(cudaMemcpy(sim.data(), &d.sims[i], sim.size(), cudaMemcpyDeviceToHost));
        fwrite(&r, sizeof(r), 1, f);
        fwrite(sim.data(), 1, sim.size(), f);
        /* The env's side pools (device heap memory: copied by a kernel). */
        const tr_tick_sim_t *hs = (const tr_tick_sim_t *)sim.data();
        int32_t np = 0;
        for (int k = 0; k < TR_TICK_SIM_POOL_IDS; k++)
            np += hs->pool_ptr[k] != nullptr;
        fwrite(&np, sizeof(np), 1, f);
        for (int32_t k = 0; k < TR_TICK_SIM_POOL_IDS; k++) {
            if (!hs->pool_ptr[k])
                continue;
            uint64_t sz = hs->pool_size[k];
            uint8_t *stage;
            std::vector<uint8_t> hp(sz);
            CK(cudaMalloc(&stage, sz));
            k_copy<<<64, 256>>>(stage, (const uint8_t *)hs->pool_ptr[k], sz);
            CK(cudaMemcpy(hp.data(), stage, sz, cudaMemcpyDeviceToHost));
            CK(cudaFree(stage));
            for (size_t q = 0; q + 8 <= sz; q += 8) {
                uint64_t v;
                memcpy(&v, hp.data() + q, 8);
                v = unreloc_word(d.relocs[i], v, bl.arena.size(), bl.bin.size());
                memcpy(hp.data() + q, &v, 8);
            }
            fwrite(&k, sizeof(k), 1, f);
            fwrite(&sz, sizeof(sz), 1, f);
            fwrite(hp.data(), 1, sz, f);
        }
    }
    fclose(f);
    printf("pass 2: wrote %s (%d envs replayed differently)\n", argv[2], replay_bad);
    return 0;
}
