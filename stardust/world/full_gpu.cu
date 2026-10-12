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
#include "terraria/tick_sim.h"
#include "terraria/tick_driver.h"
#include "terraria/tick_checkpoint.h"
#include "terraria/client_frame.h"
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
    fclose(f);
}

struct Dev {
    tr_tick_sim_t *sims = nullptr;
    tr_tick_checkpoint_t *cks = nullptr;
    std::vector<void *> arrs;
};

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
        for (int i = 0; i < n; i++)
            for (int k = 0; k < 5; k++)
                CK(cudaMalloc(&d.arrs[(size_t)i * 5 + k], bl.arr[k].size()));
    }
    for (int i = 0; i < n; i++) {
        tr_tick_sim_t *s = (tr_tick_sim_t *)host.data();
        memcpy(host.data(), bl.sim.data(), host.size());
        s->ck = &d.cks[i];
        /* The scene scan cache (biomes.c) is a CPU speed cache kept in the
         * checkpoint's chunk generations; the uncached scan gives the same
         * metrics. */
        s->scene_scan_cache = 0;
        /* The side pools that exist after setup, in device memory (pools
         * made later come from the device heap, tr_tick_sim_pool). */
        for (int k = 0; k < TR_TICK_SIM_POOL_IDS; k++)
            s->pool_ptr[k] = nullptr;
        for (auto &pl : bl.pools) {
            void *dp;
            CK(cudaMalloc(&dp, pl.second.size()));
            CK(cudaMemcpy(dp, pl.second.data(), pl.second.size(), cudaMemcpyHostToDevice));
            s->pool_ptr[pl.first] = dp;
        }
        /* tr_rng_stream_seed: UnifiedRandom(seed), draw count 0 (the
         * host-side seed runs on the device below, k_seed). */
        CK(cudaMemcpy(&d.sims[i], host.data(), host.size(), cudaMemcpyHostToDevice));
        memset(hck, 0, sizeof(*hck));
        hck->world_owned = 1;
        hck->world.width = bl.b.width;
        hck->world.height = bl.b.height;
        hck->world.tile_type = (uint16_t *)d.arrs[(size_t)i * 5 + 0];
        hck->world.wall_type = (uint16_t *)d.arrs[(size_t)i * 5 + 1];
        hck->world.liquid = (tr_liquid_t *)d.arrs[(size_t)i * 5 + 2];
        hck->world.visibility = (uint8_t *)d.arrs[(size_t)i * 5 + 3];
        hck->world.state = (tr_tile_state_t *)d.arrs[(size_t)i * 5 + 4];
        CK(cudaMemcpy(&d.cks[i], hck, sizeof(*hck), cudaMemcpyHostToDevice));
        for (int k = 0; k < 5; k++)
            CK(cudaMemcpy(d.arrs[(size_t)i * 5 + k], bl.arr[k].data(), bl.arr[k].size(),
                          cudaMemcpyHostToDevice));
    }
    (void)tiles;
    (void)seed0;
    free(hck);
}

__global__ void k_copy(uint8_t *dst, const uint8_t *src, size_t n)
{
    for (size_t k = (size_t)blockIdx.x * blockDim.x + threadIdx.x; k < n; k += (size_t)gridDim.x * blockDim.x)
        dst[k] = src[k];
}

__global__ void k_seed(tr_tick_sim_t *sims, int n, int seed0)
{
    int i = blockIdx.x * blockDim.x + threadIdx.x;
    if (i >= n)
        return;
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
    CK(cudaDeviceSetLimit(cudaLimitMallocHeapSize, (size_t)2 << 30));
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

    for (int pass = 1; pass <= 2; pass++) {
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
            fwrite(&k, sizeof(k), 1, f);
            fwrite(&sz, sizeof(sz), 1, f);
            fwrite(hp.data(), 1, sz, f);
        }
    }
    fclose(f);
    printf("pass 2: wrote %s (%d envs replayed differently)\n", argv[2], replay_bad);
    return 0;
}
