/* Standalone Go-Explore frontier archive and advance-only trajectory recycler gate.
 *
 * Dependency-free C11 module designed to plug into Luminite's snapshot lifecycle
 * via capture/free callbacks. Maintains a tier-stratified, inverse-visit-weighted
 * frontier archive with frontier-preserving RAM-cap eviction. */
#ifndef LUMINITE_GOEXPLORE_ARCHIVE_H
#define LUMINITE_GOEXPLORE_ARCHIVE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    int32_t world_slot;  /* scenario index in worldbank */
    uint32_t milestones; /* TR_PROG_M_* bitmask */
    int32_t sub_bucket;  /* 0..3 resource bucket within milestone frontier */
} lum_ge_key_t;

typedef void *(*lum_ge_capture_fn)(void *ctx, int env_idx, size_t *bytes_out);
typedef void (*lum_ge_free_fn)(void *ctx, void *snap);

typedef struct {
    int max_cells;         /* default 256 */
    size_t max_ram_bytes;  /* default 4 GiB (4ULL << 30) */
    float decay;           /* default 0.65f, geometric tier rank weight powf(decay, rank) */
    float p_archive;       /* default 0.50f, prob of archive reset vs fresh t=0 */
    int min_tier_to_save;  /* default 1, never archive empty t=0 cells */
    int frontier_min_tier; /* default 0 = auto top-K tiers, else explicit tier threshold */
    uint64_t rng_seed;     /* deterministic PRNG seed */
} lum_ge_cfg_t;

typedef struct {
    int cells;
    size_t ram_bytes;
    int max_tier;
    uint64_t adds;
    uint64_t evictions;
    uint64_t samples;
    uint64_t frontier_samples;
} lum_ge_stats_t;

typedef struct lum_ge_archive lum_ge_archive_t;

/* Returns default configuration values. */
static inline lum_ge_cfg_t lum_ge_cfg_default(void) {
    lum_ge_cfg_t cfg;
    cfg.max_cells = 256;
    cfg.max_ram_bytes = (size_t)(4ULL << 30);
    cfg.decay = 0.65f;
    cfg.p_archive = 0.50f;
    cfg.min_tier_to_save = 1;
    cfg.frontier_min_tier = 0;
    cfg.rng_seed = 1;
    return cfg;
}

/* Explicit monotonic Terraria tech-tree stage per TR_PROG_M_* bit (index = bit).
 * The raw bit order is not the tech order: surface/combat side-quests
 * (CRAFT_SWORD bit 8, KILL_HOSTILE bit 9, CRAFT_BOW bit 15, ARMOR_PIECE bit 16
 * which can be crafted from wood at a surface Work Bench) map to 0 so they
 * never hijack the Go-Explore frontier or top-K recycler above underground
 * Stone -> Ore -> Furnace -> Metal Bars -> Anvil -> Metal Pickaxe. */
#define LUM_GE_MAX_STAGE 16
static const int8_t LUM_GE_STAGE_OF_BIT[20] = {
    1,  /* bit 0  WOOD_1        */
    2,  /* bit 1  WOOD_10       */
    4,  /* bit 2  CRAFT_BENCH   */
    5,  /* bit 3  PLACE_BENCH   */
    6,  /* bit 4  STONE_20      */
    7,  /* bit 5  MINE_ORE      */
    3,  /* bit 6  CRAFT_TORCH   */
    8,  /* bit 7  CRAFT_FURNACE */
    0,  /* bit 8  CRAFT_SWORD   (surface side-quest, no tech stage) */
    0,  /* bit 9  KILL_HOSTILE  (combat side-quest, no tech stage)  */
    9,  /* bit 10 PLACE_FURNACE */
    10, /* bit 11 METAL_BAR     */
    11, /* bit 12 CRAFT_ANVIL   */
    12, /* bit 13 PLACE_ANVIL   */
    13, /* bit 14 METAL_PICK    */
    0,  /* bit 15 CRAFT_BOW     (wood bow at surface bench, no tech stage) */
    0,  /* bit 16 ARMOR_PIECE   (wood armor at surface bench, no tech stage) */
    14, /* bit 17 LIFE_CRYSTAL  */
    15, /* bit 18 BOSS_SUMMON   */
    16, /* bit 19 KILL_BOSS     */
};

/* Bits that never count as tech progress (SWORD | KILL | WOOD BOW | WOOD ARMOR). */
#define LUM_GE_NONTECH_MASK ((1u << 8) | (1u << 9) | (1u << 15) | (1u << 16))

/* Tech-tree stage: max LUM_GE_STAGE_OF_BIT over set bits (0 if none, 1..18). */
static inline int lum_ge_stage(uint32_t milestones) {
    int stage = 0;
    for (int b = 0; b < 20; ++b) {
        if ((milestones >> (unsigned)b) & 1u) {
            int s = LUM_GE_STAGE_OF_BIT[b];
            if (s > stage) stage = s;
        }
    }
    return stage;
}

/* Effective monotonic priority tier = stage * 4 + clamp(sub_bucket, 0, 3). */
static inline int lum_ge_eff_tier(uint32_t milestones, int32_t sub_bucket) {
    int stage = lum_ge_stage(milestones);
    int sb = sub_bucket < 0 ? 0 : (sub_bucket > 3 ? 3 : sub_bucket);
    return stage * 4 + sb;
}

/* Create an archive with optional snapshot capture/free callbacks.
 * Passing cfg == NULL uses lum_ge_cfg_default(). */
lum_ge_archive_t *lum_ge_create(const lum_ge_cfg_t *cfg,
                                lum_ge_capture_fn cap,
                                lum_ge_free_fn fre,
                                void *ctx);

/* Destroy archive and free all remaining snapshots via the free callback. */
void lum_ge_destroy(lum_ge_archive_t *ar);

/* Insert new cell or replace existing cell for the same key if score is strictly higher.
 * Evicts lowest-tier / oldest-visited shallow cells if needed, never evicting a
 * higher-tier cell to make room for a lower-tier cell.
 * Returns 1 if added/replaced, 0 if skipped/rejected, -1 on capture/alloc error. */
int lum_ge_maybe_add(lum_ge_archive_t *ar, int env_idx, lum_ge_key_t key, float score);

/* Sample a frontier cell using tier-stratified rank weighting and inverse-visit spread.
 * With probability (1 - p_archive) or if empty, returns NULL (*out_cell_idx = -1,
 * *out_start_stage = 0) indicating a fresh t=0 reset. */
void *lum_ge_sample(lum_ge_archive_t *ar, int *out_cell_idx, int *out_start_stage);

/* Advance-only trajectory recycler gate: returns 1 iff end_stage > start_stage && end_stage >= min_stage. */
int lum_ge_should_recycle(int start_stage, int end_stage, int min_stage);

/* Update the archive-reset probability (clamped to [0, 1]) for goexplore_p annealing.
 * Caller serializes against lum_ge_sample. */
void lum_ge_set_p_archive(lum_ge_archive_t *ar, float p_archive);

/* Copy current archive statistics into *out. */
void lum_ge_stats(const lum_ge_archive_t *ar, lum_ge_stats_t *out);

#ifdef __cplusplus
}
#endif

#endif /* LUMINITE_GOEXPLORE_ARCHIVE_H */
