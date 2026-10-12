/* fp_action.h: full_parity's scripted actions, a pure function of (env,
 * tick), shared by the CPU tool (C) and the GPU tool (CUDA). Movement,
 * jumps and item use in bursts, so physics, combat and item code run. */
#ifndef FP_ACTION_H
#define FP_ACTION_H

#include <stdint.h>
#include <string.h>

#ifndef TG_HD
#ifdef __CUDACC__
#define TG_HD __host__ __device__
#else
#define TG_HD
#endif
#endif

/* Header of the blob full_cpu export writes and full_gpu reads. */
typedef struct {
    uint32_t magic;          /* FP_MAGIC */
    uint32_t sim_bytes;      /* sizeof(tr_tick_sim_t) on the CPU */
    int32_t width, height;   /* world tiles */
    uint32_t tile_bytes[5];  /* bytes per tile of tile_type, wall_type, liquid, visibility, state */
} fp_blob_t;
#define FP_MAGIC 0x31504646u

/* The relocatable checkpoint after the pools: host addresses of the tree
 * arena, the binary's static data, the checkpoint struct, the sim and the
 * world arrays, then the struct, the static data and the arena bytes.
 * full_gpu rebases every pointer word that falls in one of these ranges. */
typedef struct {
    uint64_t arena_lo, arena_used;
    uint64_t bin_lo, bin_hi;
    uint64_t ck_addr, ck_bytes;
    uint64_t sim_addr;
    uint64_t world[5];
} fp_tree_t;

/* Per env result of full_gpu (followed by the env's sim bytes). */
typedef struct {
    int32_t ticks;      /* complete ticks before the stop */
    int32_t stop_rc;    /* tick rc at the stop (0 = ran all ticks) */
    int32_t cold_site;  /* gen/cold_sites.txt number, 0 = none */
    int32_t fail_site;  /* unit id * 100000 + line of a fail-closed site */
    uint64_t world_hash;
} fp_result_t;

TG_HD static inline uint32_t fp_hash(uint32_t env, uint32_t step)
{
    uint32_t h = env * 2654435761u ^ (step * 0x9e3779b9u + 0x7f4a7c15u);
    h ^= h >> 16;
    h *= 0x7feb352du;
    h ^= h >> 15;
    h *= 0x846ca68bu;
    h ^= h >> 16;
    return h;
}

/* Fill the movement and use keys of an idle action (the caller starts
 * from tr_tick_action_idle). Actions hold for 8 ticks. */
#define FP_SET_ACTION(act, env, tick) do { \
        uint32_t h_ = fp_hash((uint32_t)(env), (uint32_t)(tick) / 8u); \
        (act)->left = (h_ % 3u) == 1u; \
        (act)->right = (h_ % 3u) == 2u; \
        (act)->jump = ((h_ >> 4) % 4u) == 0u; \
        (act)->use = ((h_ >> 8) % 3u) == 0u; \
        (act)->mouse_left = (act)->use; \
    } while (0)

/* FNV-1a over the five tile arrays. */
TG_HD static inline uint64_t fp_fnv(uint64_t h, const void *p, size_t n)
{
    const uint8_t *b = (const uint8_t *)p;
    size_t i;
    for (i = 0; i < n; i++) {
        h ^= b[i];
        h *= 1099511628211ull;
    }
    return h;
}

#endif
