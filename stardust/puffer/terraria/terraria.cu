/* terraria.cu: PufferLib 5 GPU env over the slim arena tick.
 *
 * One CUDA thread steps one environment: frame_skip arena ticks
 * (stardust/arena/arena_core.h, the same headers the parity harness checks
 * against the real CPU tick), the tick_env observation (376 floats), and a
 * shaped reward computed on the device. Episodes end at max_steps, on
 * player death, or when a tick reaches a path the arena does not port
 * (fail-closed, counted per site). Reset copies the exported init state
 * (parity --export) and reseeds main_rand per episode.
 *
 * Actions: multidiscrete {3, 2, 2, 9}: move, jump, use, aim (item 0).
 * [env] keys: init (blob path), max_steps, frame_skip, seed, and reward
 * weights r_kill, r_dealt, r_hit, r_approach, r_err, r_gel, r_taken (per
 * point of damage the player takes; death adds -2).
 */
#ifndef PUFFER_TERRARIA_GPU_CU
#define PUFFER_TERRARIA_GPU_CU

#define PUF_BACKEND PUF_GPU

#include <assert.h>
#include <cuda_runtime.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Every CUDA call is checked, release builds included (assert() would drop
 * the call itself under NDEBUG). An allocation failure exits 2 naming the
 * free and total device memory, so a GPU another process has filled reads
 * as "out of GPU memory", never as a parity or training failure. */
static void tg_cuda_fail(cudaError_t e, const char* what, const char* file, int line)
{
    size_t fr = 0, tot = 0;
    cudaGetLastError();
    if (e == cudaErrorMemoryAllocation || e == cudaErrorLaunchOutOfResources) {
        cudaMemGetInfo(&fr, &tot);
        fprintf(stderr, "terraria: out of GPU memory: %s failed (%s) at %s:%d; device has %zu MB free of %zu MB\n",
                what, cudaGetErrorString(e), file, line, fr >> 20, tot >> 20);
        exit(2);
    }
    fprintf(stderr, "terraria: CUDA error: %s failed (%s) at %s:%d\n", what, cudaGetErrorString(e), file, line);
    exit(3);
}
#define TG_CU(call) do { cudaError_t tg_e_ = (call); if (tg_e_ != cudaSuccess) tg_cuda_fail(tg_e_, #call, __FILE__, __LINE__); } while (0)

#if defined(from_float) && !defined(PRECISION_FLOAT)
typedef precision_t obs_t;
#else
typedef float obs_t;
#endif
#include "pufferenv.h"

#include "arena_core.h"

#ifdef TG_PX_OBS
/* Pixel-observation trainer build (TG_LIGHT_OBS too): the head (11 player
 * scalars), the 64x36x7 pixel observation (arena_obs_px.h; tile and wall
 * ids divided by 700 and 350 for the network) and the tail's last 11
 * scalars (time and inventory), in place of the 21x15 grid and the NPC /
 * item lists. */
#define OBS_SIZE (11 + TG_PX_N + 11)
#else
#define OBS_SIZE TG_OBS
#endif
#define NUM_ATNS 4
#define ACT_SIZES {3, 2, 2, 9}

struct Log {
    float score;          /* kills per episode */
    float perf;           /* kills per 1000 steps */
    float episode_return;
    float episode_length;
    float hits;
    float dealt;
    float gel;
    float err_rate;
    float spawns;         /* monsters spawned per episode */
    float kill_share;     /* kills / (monsters at start + spawned) */
    float win;            /* [env] king 1: King Slime killed */
    float king_left;      /* [env] king 1: King Slime life / lifeMax at the end */
    float n;
};

typedef struct {
    float r_kill, r_dealt, r_hit, r_approach, r_err, r_gel, r_taken, r_win;
    int32_t king; /* tick_env --king: the episode ends when no boss is left */
    int32_t boss; /* [env] boss: the boss NPC type (50 King Slime, 4 Eye of Cthulhu) */
    /* [env] king_life_lo / king_life_hi > 0: each episode starts King Slime
     * at a life drawn uniformly in [lo, hi] (capped at lifeMax), a training
     * curriculum; the same start as the scenario key npc.life. */
    int32_t king_life_lo, king_life_hi;
    int32_t max_steps;
    int32_t frame_skip;
    uint32_t seed;
} tg_cfg_t;

struct Env {
    Log log;
    Agent agents[1]; /* CPU-path fields the trainer references */
    int num_agents;
    int tag;
    int boundary_reached;
    unsigned int rng;
    int32_t steps;
    int32_t ticks;
    uint32_t episode;
    float ret;
    float kills;
    float hits;
    float dealt;
    float prev_nearest;
    float prev_gel;
    int32_t start_monsters;
    tg_track_t track;
    tg_sim_t sim;
};

enum { TG_ERR_HIST = 4096 };
static float g_tg_l2_mb;
static int32_t g_tg_fence;
static int32_t g_tg_fence_x; /* [env] fence_x: the fence centre tile (0 = spawn) */
static int g_tg_no_pack; /* 1: device collision reads the three tile arrays (A/B tests) */ /* [env] fence: tick_env --fence, tiles from spawn (0 off) */
/* Unported-site histogram: open addressing on the site number. */
__device__ int g_tg_err_site[TG_ERR_HIST];
__device__ int g_tg_err_hist[TG_ERR_HIST];

__device__ static void tg_err_count(int32_t site)
{
    uint32_t h = ((uint32_t)site * 2654435761u) % TG_ERR_HIST;
    for (int k = 0; k < 64; k++, h = (h + 1) % TG_ERR_HIST) {
        int prev = atomicCAS(&g_tg_err_site[h], 0, site);
        if (prev == 0 || prev == site) {
            atomicAdd(&g_tg_err_hist[h], 1);
            return;
        }
    }
}

static struct {
    Env* envs;
    int n;
    obs_t* observations;
    float* actions;
    float* rewards;
    float* terminals;
    tg_sim_t* init;
    tg_cfg_t cfg;
    void* dev_blob;
    void* dev_sat;
    void* dev_pack;
    void* dev_vis;
    tg_ck_t* dev_ck;
#ifdef TG_PX_OBS
    tr_light_vec3_t* px_colors;
    uint8_t* px_mask;
    int px_blocks;
#endif
    cudaStream_t stream;
} g_tg;

__device__ static uint32_t tg_hash(uint32_t x)
{
    x ^= x >> 16;
    x *= 0x7feb352dU;
    x ^= x >> 15;
    x *= 0x846ca68bU;
    x ^= x >> 16;
    return x;
}

__device__ static void tg_begin_episode(Env* e, const tg_sim_t* init, const tg_cfg_t* cfg, int idx)
{
    int32_t seed;
    e->sim = *init;
    seed = (int32_t)(tg_hash(cfg->seed * 0x9e3779b9U ^ tg_hash((uint32_t)idx * 0x85ebca6bU
                                                               + e->episode)) & 0x7fffffff);
    tr_rng_stream_seed(&e->sim.main_rand, seed);
    if (cfg->king_life_hi > 0) {
        uint32_t h = tg_hash((uint32_t)seed ^ 0x6b696e67u);
        int32_t span = cfg->king_life_hi - cfg->king_life_lo + 1;
        int32_t life = cfg->king_life_lo + (int32_t)(h % (uint32_t)(span > 0 ? span : 1));
        for (int q = 0; q < e->sim.npc_count; q++) {
            tg_npc_t* n = &e->sim.npcs[q];
            if (n->active && n->type == cfg->boss && life > 0 && life < n->life_max)
                n->life = life;
        }
    }
    e->steps = 0;
    e->ticks = 0;
    e->ret = 0.0f;
    e->kills = 0.0f;
    e->hits = 0.0f;
    e->dealt = 0.0f;
    tg_track_init(&e->sim, &e->track);
    e->start_monsters = 0;
    for (int q = 0; q < e->sim.npc_count; q++)
        e->start_monsters += tg_is_monster(&e->sim.npcs[q]);
    tg_reward_inputs(&e->sim, &e->prev_nearest, &e->prev_gel);
}

/* Observation head and tail for one env (its tick thread writes them). */
__device__ static void tg_write_head_tail(const tg_sim_t* s, obs_t* o)
{
    float head[11];
    float tail[TG_OBS_TAIL];
    tg_obs_head(s, head);
    tg_obs_tail(s, tail, 0, 0, 0, 0);
    for (int k = 0; k < 11; k++)
        o[k] = (obs_t)head[k];
#ifdef TG_PX_OBS
    for (int k = 0; k < 11; k++)
        o[11 + TG_PX_N + k] = (obs_t)tail[TG_OBS_TAIL - 11 + k];
#else
    for (int k = 0; k < TG_OBS_TAIL; k++)
        o[11 + TG_GRID_W * TG_GRID_H + k] = (obs_t)tail[k];
#endif
}

/* The 21x15 tile grid, one thread per (env, cell). Values are tg_observe's
 * (same functions), so obs match the host build bit for bit. */
__global__ void tg_k_obs_grid(const Env* envs, int n, obs_t* out)
{
    size_t idx = (size_t)blockIdx.x * blockDim.x + threadIdx.x;
    const int cells = TG_GRID_W * TG_GRID_H;
    if (idx >= (size_t)n * cells)
        return;
    int w = (int)(idx / cells);
    int k = (int)(idx % cells);
    out[(size_t)w * TG_OBS + 11 + k] = (obs_t)tg_obs_cell(&envs[w].sim, k);
}

#ifdef TG_LIGHT_OBS
/* The pixel observation (arena_obs_px.h): one block per env (blocks loop
 * over envs), threads over the light map's cells (arena_light.h): the scan
 * cells in parallel, the per-frame lights on one thread, each blur sweep
 * one thread per line, then the window. colors / mask are TR_LIGHT_CAP_CELLS
 * scratch per block. An unported tile light fails the env (tg_fail; its
 * next tick ends the episode). Output n x TG_PX_N floats. */
enum { TG_PX_THREADS = 256 };
template <typename T>
__global__ void __launch_bounds__(TG_PX_THREADS) tg_k_obs_px(Env* envs, int n, T* out,
                                                             tr_light_vec3_t* colors_all,
                                                             uint8_t* mask_all, int stride, int off,
                                                             int scale_ids)
{
    tr_light_vec3_t* colors = colors_all + (size_t)blockIdx.x * TR_LIGHT_CAP_CELLS;
    uint8_t* mask = mask_all + (size_t)blockIdx.x * TR_LIGHT_CAP_CELLS;
    __shared__ int bad;
    for (int e = blockIdx.x; e < n; e += gridDim.x) {
        tg_sim_t* sim = &envs[e].sim;
        const tg_light_t* L = &sim->light;
        T* o = out + (size_t)e * stride + off;
        int k;
        if (L->presented) {
            tr_light_map_t m;
            int32_t cells = tg_light_scan_cells(L);
            int32_t W, H, P, pass;
            if (threadIdx.x == 0)
                bad = 0;
            __syncthreads();
            for (k = threadIdx.x; k < cells; k += blockDim.x)
                if (tg_light_scan_cell(L, k, colors, mask))
                    bad = 1;
            __syncthreads();
            tg_light_map(L, colors, mask, &m);
            if (threadIdx.x == 0)
                tg_light_apply_lights(L, &m);
            __syncthreads();
            /* light.c map_blur (LightMap.Blur): two passes of columns then
             * rows; lines of one sweep touch disjoint cells. */
            W = m.width;
            H = m.height;
            P = m.non_visible_padding;
            for (pass = 0; pass < 2; pass++) {
                for (k = threadIdx.x; k < W; k += blockDim.x) {
                    tgl_light::blur_line(&m, k * H + 0, k * H + (H - 1 - P), 1);
                    tgl_light::blur_line(&m, k * H + (H - 1), k * H + P, -1);
                }
                __syncthreads();
                for (k = threadIdx.x; k < H; k += blockDim.x) {
                    tgl_light::blur_line(&m, 0 * H + k, (W - 1 - P) * H + k, H);
                    tgl_light::blur_line(&m, (W - 1) * H + k, P * H + k, -H);
                }
                __syncthreads();
            }
            if (bad && threadIdx.x == 0)
                tg_fail(sim, TG_ERR_UNPORTED, 990012u); /* unported tile light */
        }
        for (k = threadIdx.x; k < TG_PX_W * TG_PX_H; k += blockDim.x) {
            float c[TG_PX_C];
            int q;
            tg_obs_px_cell(sim, colors, k % TG_PX_W, k / TG_PX_W, c);
            if (scale_ids) {
                c[1] *= 1.0f / 700.0f;
                c[2] *= 1.0f / 350.0f;
            }
            for (q = 0; q < TG_PX_C; q++)
                o[(size_t)k * TG_PX_C + q] = (T)c[q];
        }
        __syncthreads();
    }
}
#endif

/* [env] king 1 (tick_env te_king_gone): no King Slime (type 50) is active;
 * *won is 1 when one died (life <= 0) rather than despawned. */
/* tick_env te_boss_part: the boss type, or any Eater of Worlds segment. */
__device__ static int tg_boss_part(int32_t type, int32_t boss)
{
    return type == boss || (boss == 13 && type >= 13 && type <= 15);
}

__device__ static int tg_king_gone(const tg_sim_t* s, int32_t boss, int* won)
{
    int q;
    *won = 0;
    for (q = 0; q < s->npc_count; q++)
        if (s->npcs[q].active && tg_boss_part(s->npcs[q].type, boss))
            return 0;
    for (q = 0; q < s->npc_count; q++)
        if (tg_boss_part(s->npcs[q].type, boss) && s->npcs[q].life <= 0)
            *won = 1;
    return 1;
}

__device__ static float tg_king_left(const tg_sim_t* s, int32_t boss)
{
    int q;
    for (q = 0; q < s->npc_count; q++)
        if (s->npcs[q].active && tg_boss_part(s->npcs[q].type, boss) && s->npcs[q].life_max > 0)
            return (float)s->npcs[q].life / (float)s->npcs[q].life_max;
    return 0.0f;
}

__global__ void tg_k_reset(Env* envs, int n, const tg_sim_t* init, tg_cfg_t cfg, float* rewards,
                           float* terminals, obs_t* obs)
{
    int i = blockIdx.x * blockDim.x + threadIdx.x;
    if (i >= n)
        return;
    Env* e = &envs[i];
    e->num_agents = 1;
    e->episode = 0;
    memset(&e->log, 0, sizeof(e->log));
    tg_begin_episode(e, init, &cfg, i);
    tg_write_head_tail(&e->sim, obs + (size_t)i * OBS_SIZE);
    rewards[i] = 0.0f;
    terminals[i] = 0.0f;
}

__global__ void tg_k_step(Env* envs, int n, const tg_sim_t* init, tg_cfg_t cfg,
                          const float* actions, float* rewards, float* terminals, obs_t* obs)
{
    int i = blockIdx.x * blockDim.x + threadIdx.x;
    if (i >= n)
        return;
    Env* e = &envs[i];
    int32_t a[6];
    float dealt = 0.0f, kills = 0.0f, hits = 0.0f, taken = 0.0f;
    int dead = 0;
    int won = 0;
    int king_gone = 0;
    int err = 0;
    int k;
    float r;
    a[0] = (int32_t)actions[(size_t)i * NUM_ATNS + 0];
    a[1] = (int32_t)actions[(size_t)i * NUM_ATNS + 1];
    a[2] = (int32_t)actions[(size_t)i * NUM_ATNS + 2];
    a[3] = (int32_t)actions[(size_t)i * NUM_ATNS + 3];
    a[4] = 0;
    a[5] = 0;
    for (k = 0; k < cfg.frame_skip; k++) {
        int rc = tg_tick(&e->sim, a);
        e->ticks++;
        if (rc) {
            err = 1;
            tg_err_count(e->sim.err_site);
            break;
        }
        tg_track_step(&e->sim, &e->track, &dealt, &kills, &hits, &taken);
        if (e->sim.players[0].dead || e->sim.players[0].stat_life <= 0) {
            dead = 1;
            break;
        }
        if (cfg.king && tg_king_gone(&e->sim, cfg.boss, &won)) {
            king_gone = 1;
            break;
        }
    }
    e->steps++;
    {
        float near;
        float gel;
        float approach = 0.0f;
        tg_reward_inputs(&e->sim, &near, &gel);
        if (near >= 0.0f && e->prev_nearest >= 0.0f) {
            approach = e->prev_nearest - near;
            approach = approach < -3.0f ? -3.0f : (approach > 3.0f ? 3.0f : approach);
        }
        r = cfg.r_kill * kills + cfg.r_dealt * dealt + cfg.r_hit * hits
            + cfg.r_approach * approach - cfg.r_err * (float)err
            + cfg.r_gel * fminf(fmaxf(gel - e->prev_gel, 0.0f), 5.0f) - cfg.r_taken * taken
            - 2.0f * (float)dead + cfg.r_win * (float)won;
        e->prev_nearest = near;
        e->prev_gel = gel;
    }
    e->ret += r;
    e->kills += kills;
    e->hits += hits;
    e->dealt += dealt;
    rewards[i] = r;
    if (err || dead || king_gone || e->steps >= cfg.max_steps) {
        terminals[i] = 1.0f;
        e->log.score += e->kills;
        e->log.perf += e->kills * 1000.0f / (float)e->steps;
        e->log.episode_return += e->ret;
        e->log.episode_length += (float)e->steps;
        e->log.hits += e->hits;
        e->log.dealt += e->dealt;
        e->log.gel += e->prev_gel;
        e->log.err_rate += (float)err;
        {
            float supply = (float)(e->track.spawns + e->start_monsters);
            e->log.spawns += (float)e->track.spawns;
            e->log.kill_share += supply > 0.0f ? e->kills / supply : 0.0f;
        }
        if (cfg.king) {
            e->log.win += (float)won;
            e->log.king_left += tg_king_left(&e->sim, cfg.boss);
        }
        e->log.n += 1.0f;
        e->episode++;
        tg_begin_episode(e, init, &cfg, i);
    } else {
        terminals[i] = 0.0f;
    }
    tg_write_head_tail(&e->sim, obs + (size_t)i * OBS_SIZE);
}

static float tg_kw(Dict* kwargs, const char* key, float dflt)
{
    DictItem* it = dict_find(kwargs, key);
    return it ? (float)it->value : dflt;
}

/* Version 2 blobs end with the item def rows (parity.c export_blob):
 * int32 count, int32 pad, int16 index[TG_ITEM_TYPES], tg_item_def_t
 * rows[count]. Binds ck's pointers into base (host or device copy of the
 * blob) and returns the offset past the section. */
static size_t tg_blob_item_section(int32_t version, const unsigned char* host, unsigned char* base,
                                   size_t off, tg_ck_t* ck)
{
    int32_t cnt;
    if (version < 2)
        return off;
    memcpy(&cnt, host + off, sizeof(cnt));
    off += 8;
    ck->item_def_index = (const int16_t*)(base + off);
    off += (size_t)TG_ITEM_TYPES * sizeof(int16_t);
    ck->item_defs = (const tg_item_def_t*)(base + off);
    off += (size_t)cnt * sizeof(tg_item_def_t);
    if (version >= 3) {
        /* Main.player[255] (parity.c player_ext), 16-aligned. */
        off = (off + 15) & ~(size_t)15;
        ck->player_ext = (const tg_player_t*)(base + off);
        off += sizeof(tg_player_t);
    }
    return off;
}

/* Blob from `parity --export`: int32 header[8] (magic, version,
 * sizeof(tg_sim_t), width, height), tg_sim_t, shared tables, then the tile
 * arrays tile_type, wall_type, liquid, state, then (version 2) the item
 * def rows. */
/* Per-thread device stack. TileFrame's reframing recurses
 * (worldgen_tile_core.c maybe_reframe_cardinals, at most 25 deep), so the
 * compiler cannot size the stack and the 1 KB default overflows in the
 * lifted NewProjectile / PlaceTile paths. */
enum { TG_STACK_BYTES = 16384 };

static void tg_load_blob(const char* path)
{
    TG_CU(cudaDeviceSetLimit(cudaLimitStackSize, TG_STACK_BYTES));
    FILE* f = fopen(path, "rb");
    int32_t hdr[8];
    long size;
    unsigned char* buf;
    tg_sim_t host_init;
    size_t n;
    unsigned long shared_bytes;
    tg_ck_t host_ck;
    if (!f) {
        fprintf(stderr, "terraria: cannot open init blob %s\n", path);
        exit(1);
    }
    fseek(f, 0, SEEK_END);
    size = ftell(f);
    fseek(f, 0, SEEK_SET);
    buf = (unsigned char*)malloc((size_t)size);
    if (fread(buf, 1, (size_t)size, f) != (size_t)size) {
        fprintf(stderr, "terraria: short read %s\n", path);
        exit(1);
    }
    fclose(f);
    memcpy(hdr, buf, sizeof(hdr));
    if (hdr[0] != 0x41524e41 || hdr[2] != (int32_t)sizeof(tg_sim_t)) {
        fprintf(stderr, "terraria: blob %s does not match this build (sim %d vs %zu)\n", path,
                hdr[2], sizeof(tg_sim_t));
        exit(1);
    }
    if (hdr[5] != 0x5354504f) {
        fprintf(stderr, "terraria: blob %s has no arena options (fence, fence_x, god); "
                        "re-export it with parity --export\n", path);
        exit(1);
    }
    memcpy(&host_init, buf + sizeof(hdr), sizeof(tg_sim_t));
    TG_CU(cudaMalloc(&g_tg.dev_blob, (size_t)size));
    TG_CU(cudaMemcpy(g_tg.dev_blob, buf, (size_t)size, cudaMemcpyHostToDevice));
    {
        unsigned char* dev = (unsigned char*)g_tg.dev_blob;
        size_t off = sizeof(hdr) + sizeof(tg_sim_t);
        shared_bytes = tg_bind_shared(&host_init.world, dev + off);
        off += shared_bytes;
        n = (size_t)hdr[3] * (size_t)hdr[4];
        memset(&host_ck, 0, sizeof(host_ck));
        host_ck.world_owned = 1;
        host_ck.world.width = hdr[3];
        host_ck.world.height = hdr[4];
        host_ck.world.tile_type = (uint16_t*)(dev + off);
        off += n * sizeof(uint16_t);
        host_ck.world.wall_type = (uint16_t*)(dev + off);
        off += n * sizeof(uint16_t);
        host_ck.world.liquid = (tr_liquid_t*)(dev + off);
        off += n * sizeof(tr_liquid_t);
        host_ck.world.state = (tr_tile_state_t*)(dev + off);
        off += n * sizeof(tr_tile_state_t);
        /* Visibility (invisible / fullbright paint): all zero in an
         * exported world (parity.c export_blob checks); the light map
         * reads it. */
        TG_CU(cudaMalloc(&g_tg.dev_vis, n));
        TG_CU(cudaMemset(g_tg.dev_vis, 0, n));
        host_ck.world.visibility = (uint8_t*)g_tg.dev_vis;
        off = tg_blob_item_section(hdr[1], buf, dev, off, &host_ck);
        if (off != (size_t)size) {
            fprintf(stderr, "terraria: blob size %ld, layout %zu\n", size, off);
            exit(1);
        }
    }
    /* Biome-scan summed-area tables, built on the host from the same
     * per-tile function the host scan sums (exact integer sums). */
    {
        tg_sim_t hsim;
        tg_ck_t hck;
        size_t off = sizeof(hdr) + sizeof(tg_sim_t);
        size_t cells = (size_t)hdr[3] * (size_t)hdr[4];
        size_t sat_n;
        int32_t* sat;
        memcpy(&hsim, buf + sizeof(hdr), sizeof(tg_sim_t));
        off += tg_bind_shared(&hsim.world, buf + off);
        memset(&hck, 0, sizeof(hck));
        hck.world.width = hdr[3];
        hck.world.height = hdr[4];
        hck.world.tile_type = (uint16_t*)(buf + off);
        off += cells * 2;
        hck.world.wall_type = (uint16_t*)(buf + off);
        off += cells * 2;
        hck.world.liquid = (tr_liquid_t*)(buf + off);
        off += cells * sizeof(tr_liquid_t);
        hck.world.state = (tr_tile_state_t*)(buf + off);
        hsim.ck = &hck;
        tg_bind_tiles(&hsim, &hck);
        sat_n = tg_scene_sat_plane(&hck.world) * TG_SC_N;
        sat = (int32_t*)malloc(sat_n * sizeof(int32_t));
        tg_scene_sat_build(&hsim, sat);
        TG_CU(cudaMalloc(&g_tg.dev_sat, sat_n * sizeof(int32_t)));
        TG_CU(cudaMemcpy(g_tg.dev_sat, sat, sat_n * sizeof(int32_t), cudaMemcpyHostToDevice));
        free(sat);
        host_ck.scene_sat = (const int32_t*)g_tg.dev_sat;
        /* Waterfall sources for the slim's FindWaterfalls guard. */
        {
            int32_t wn = tg_wf_src_build(&hck.world, NULL);
            int32_t* wf = (int32_t*)malloc((size_t)(wn > 0 ? wn : 1) * sizeof(int32_t));
            void* dwf;
            tg_wf_src_build(&hck.world, wf);
            TG_CU(cudaMalloc(&dwf, (size_t)(wn > 0 ? wn : 1) * sizeof(int32_t)));
            TG_CU(cudaMemcpy(dwf, wf, (size_t)(wn > 0 ? wn : 1) * sizeof(int32_t), cudaMemcpyHostToDevice));
            free(wf);
            host_ck.wf_src = (const int32_t*)dwf;
            host_ck.wf_src_n = wn;
        }
        /* Packed tile records for the device collision fast path. */
        {
            uint32_t* pack = (uint32_t*)malloc(cells * sizeof(uint32_t));
            for (size_t id = 0; id < cells; id++)
                pack[id] = tg_tile_pack_one(&hck.world, id);
            TG_CU(cudaMalloc(&g_tg.dev_pack, cells * sizeof(uint32_t)));
            TG_CU(cudaMemcpy(g_tg.dev_pack, pack, cells * sizeof(uint32_t), cudaMemcpyHostToDevice));
            free(pack);
            host_ck.tile_pack = g_tg_no_pack ? NULL : (const uint32_t*)g_tg.dev_pack;
        }
        fprintf(stderr, "terraria: scene tables %.0f MB\n", sat_n * 4.0 / 1e6);
    }
    TG_CU(cudaMalloc(&g_tg.dev_ck, sizeof(tg_ck_t)));
    TG_CU(cudaMemcpy(g_tg.dev_ck, &host_ck, sizeof(tg_ck_t), cudaMemcpyHostToDevice));
    host_init.ck = g_tg.dev_ck;
    tg_bind_tiles(&host_init, &host_ck); /* device tile pointers, empty overlay */
    TG_CU(cudaMemcpyToSymbol(g_tg_world_c, &host_ck.world, sizeof(tr_world_t)));
    TG_CU(cudaMemcpyToSymbol(g_tg_pack_c, &host_ck.tile_pack, sizeof(host_ck.tile_pack)));
    host_init.fence_tiles = g_tg_fence;
    host_init.fence_x = g_tg_fence_x;
    TG_CU(cudaMalloc(&g_tg.init, sizeof(tg_sim_t)));
    TG_CU(cudaMemcpy(g_tg.init, &host_init, sizeof(tg_sim_t), cudaMemcpyHostToDevice));
    fprintf(stderr, "terraria: blob %s (%.1f MB), sim %zu B/env, Env %zu B/env, world %dx%d\n", path,
            size / 1e6, sizeof(tg_sim_t), sizeof(Env), hdr[3], hdr[4]);
    free(buf);
}

Env* puf_vec_create(int n, Dict* env_kwargs, obs_t* observations, float* actions, float* rewards,
                    float* terminals)
{
    DictItem* init = dict_find(env_kwargs, "init");
    const char* path = (init && init->str && init->str[0]) ? init->str : "arena_init.bin";
    g_tg_fence = (int32_t)tg_kw(env_kwargs, "fence", 0);
    g_tg_fence_x = (int32_t)tg_kw(env_kwargs, "fence_x", 0);
    tg_load_blob(path);
    g_tg.cfg.max_steps = (int32_t)tg_kw(env_kwargs, "max_steps", 1000);
    g_tg.cfg.frame_skip = (int32_t)tg_kw(env_kwargs, "frame_skip", 4);
    g_tg.cfg.seed = (uint32_t)tg_kw(env_kwargs, "seed", 1);
    g_tg.cfg.r_kill = tg_kw(env_kwargs, "r_kill", 1.0f);
    g_tg.cfg.r_dealt = tg_kw(env_kwargs, "r_dealt", 0.1f);
    g_tg.cfg.r_hit = tg_kw(env_kwargs, "r_hit", 0.3f);
    g_tg.cfg.r_approach = tg_kw(env_kwargs, "r_approach", 0.1f);
    g_tg.cfg.r_err = tg_kw(env_kwargs, "r_err", 1.0f);
    g_tg.cfg.r_gel = tg_kw(env_kwargs, "r_gel", 0.0f);
    g_tg.cfg.r_taken = tg_kw(env_kwargs, "r_taken", 0.0f);
    g_tg.cfg.r_win = tg_kw(env_kwargs, "r_win", 0.0f);
    g_tg.cfg.king = (int32_t)tg_kw(env_kwargs, "king", 0);
    g_tg.cfg.boss = (int32_t)tg_kw(env_kwargs, "boss", 50);
    g_tg.cfg.king_life_lo = (int32_t)tg_kw(env_kwargs, "king_life_lo", 0);
    g_tg.cfg.king_life_hi = (int32_t)tg_kw(env_kwargs, "king_life_hi", 0);
    g_tg_l2_mb = tg_kw(env_kwargs, "l2_persist_mb", 0.0f);
    TG_CU(cudaMalloc(&g_tg.envs, (size_t)n * sizeof(Env)));
    g_tg.n = n;
    g_tg.observations = observations;
    g_tg.actions = actions;
    g_tg.rewards = rewards;
    g_tg.terminals = terminals;
    g_tg.stream = 0;
#ifdef TG_PX_OBS
    g_tg.px_blocks = n < 2048 ? n : 2048;
    TG_CU(cudaMalloc(&g_tg.px_colors, (size_t)g_tg.px_blocks * TR_LIGHT_CAP_CELLS * sizeof(tr_light_vec3_t)));
    TG_CU(cudaMalloc(&g_tg.px_mask, (size_t)g_tg.px_blocks * TR_LIGHT_CAP_CELLS));
#endif
    fprintf(stderr, "terraria: %d envs, %.2f GB env state\n", n, (double)n * sizeof(Env) / 1e9);
    return g_tg.envs;
}

/* [env] l2_persist_mb > 0 pins up to that much of the env state array in
 * L2 (CUDA access policy window on the env stream), so the trainer's GEMM
 * traffic between env steps does not evict it. */
void puf_bind_stream(cudaStream_t stream)
{
    g_tg.stream = stream;
    if (g_tg_l2_mb > 0.0f && stream) {
        cudaDeviceProp prop;
        size_t want = (size_t)(g_tg_l2_mb * 1048576.0f);
        size_t bytes = (size_t)g_tg.n * sizeof(Env);
        cudaStreamAttrValue attr;
        cudaGetDeviceProperties(&prop, 0);
        if (want > (size_t)prop.persistingL2CacheMaxSize)
            want = (size_t)prop.persistingL2CacheMaxSize;
        cudaDeviceSetLimit(cudaLimitPersistingL2CacheSize, want);
        memset(&attr, 0, sizeof(attr));
        attr.accessPolicyWindow.base_ptr = g_tg.envs;
        attr.accessPolicyWindow.num_bytes = bytes < (size_t)prop.accessPolicyMaxWindowSize
                                                ? bytes : (size_t)prop.accessPolicyMaxWindowSize;
        attr.accessPolicyWindow.hitRatio = bytes > want ? (float)want / (float)bytes : 1.0f;
        attr.accessPolicyWindow.hitProp = cudaAccessPropertyPersisting;
        attr.accessPolicyWindow.missProp = cudaAccessPropertyStreaming;
        cudaStreamSetAttribute(stream, cudaStreamAttributeAccessPolicyWindow, &attr);
        static int said;
        if (!said++)
            fprintf(stderr, "terraria: L2 persist %zu MB of %zu MB env state (L2 %d MB, max persist %d MB, max window %d MB)\n",
                    want >> 20, bytes >> 20, prop.l2CacheSize >> 20, prop.persistingL2CacheMaxSize >> 20,
                    prop.accessPolicyMaxWindowSize >> 20);
    }
}

void puf_init(Env* env, Dict*) { env->num_agents = 1; }

#ifndef TG_BLOCK
#define TG_BLOCK 64
#endif

static void tg_launch_observe(void)
{
    int n = g_tg.n;
#ifdef TG_PX_OBS
    tg_k_obs_px<<<g_tg.px_blocks, TG_PX_THREADS, 0, g_tg.stream>>>(g_tg.envs, n, g_tg.observations,
                                                                  g_tg.px_colors, g_tg.px_mask, OBS_SIZE,
                                                                  11, 1);
    return;
#endif
    size_t cnt = (size_t)n * TG_GRID_W * TG_GRID_H;
    tg_k_obs_grid<<<(unsigned)((cnt + 255) / 256), 256, 0, g_tg.stream>>>(g_tg.envs, n,
                                                                       g_tg.observations);
}

/* A kernel error names itself before the trainer aborts. */
static void tg_check(const char* where)
{
    cudaError_t e = cudaGetLastError();
    if (e != cudaSuccess)
        tg_cuda_fail(e, where, __FILE__, __LINE__);
}

void puf_reset(Env*)
{
    int n = g_tg.n;
    tg_k_reset<<<(n + TG_BLOCK - 1) / TG_BLOCK, TG_BLOCK, 0, g_tg.stream>>>(
        g_tg.envs, n, g_tg.init, g_tg.cfg, g_tg.rewards, g_tg.terminals, g_tg.observations);
    tg_launch_observe();
    tg_check("reset kernels");
}

void puf_step(Env*)
{
    int n = g_tg.n;
    tg_k_step<<<(n + TG_BLOCK - 1) / TG_BLOCK, TG_BLOCK, 0, g_tg.stream>>>(
        g_tg.envs, n, g_tg.init, g_tg.cfg, g_tg.actions, g_tg.rewards, g_tg.terminals,
        g_tg.observations);
    tg_launch_observe();
    tg_check("step kernels");
}

void puf_close(Env*)
{
    static int hist[TG_ERR_HIST], site[TG_ERR_HIST];
    int i;
    TG_CU(cudaMemcpyFromSymbol(hist, g_tg_err_hist, sizeof(hist)));
    TG_CU(cudaMemcpyFromSymbol(site, g_tg_err_site, sizeof(site)));
    for (i = 0; i < TG_ERR_HIST; i++)
        if (hist[i])
            fprintf(stderr, "terraria: unported site %d x%d\n", site[i], hist[i]);
    cudaFree(g_tg.envs);
    cudaFree(g_tg.init);
    cudaFree(g_tg.dev_ck);
    cudaFree(g_tg.dev_blob);
    cudaFree(g_tg.dev_sat);
    cudaFree(g_tg.dev_pack);
    cudaFree(g_tg.dev_vis);
}

void puf_render(Env*) {}

void puf_log(Log* log, Dict* out)
{
    dict_set(out, "score", log->score);
    dict_set(out, "perf", log->perf);
    dict_set(out, "episode_return", log->episode_return);
    dict_set(out, "episode_length", log->episode_length);
    dict_set(out, "hits", log->hits);
    dict_set(out, "dealt", log->dealt);
    dict_set(out, "gel", log->gel);
    dict_set(out, "err_rate", log->err_rate);
    dict_set(out, "spawns", log->spawns);
    dict_set(out, "kill_share", log->kill_share);
    dict_set(out, "win", log->win);
    dict_set(out, "king_left", log->king_left);
}

#endif
