/* mt_env: tick_env worlds stepped by a persistent thread pool in one process.
 *
 * The in-process form of tests/tick_env.c (same setup, tick, action and
 * observation code, included verbatim) built on the memfd world image of
 * tests/tick_mt_bench.c: one image per scenario, every env a MAP_PRIVATE
 * clone with the image's in-image pointers relocated. A reset swaps in a
 * clean spare world from a shared pool (a pointer swap); stager threads
 * clean the old world (MADV_DONTNEED and the relocations again) off the
 * step's critical path.
 *
 * Layout matches tick_env protocol v2: actions int32[n, 6], obs
 * float[n, 379], info float[n, 24], done/err/steps int32[n].
 *
 * Reset semantics:
 *   passthrough_reset = 1 (tick_env): the step after a done starts the next
 *     episode, ignores that step's action and reports the new episode's
 *     first obs and info with done = err = steps = 0.
 *   passthrough_reset = 0 (immediate): the step that ends an episode reports
 *     done = 1 with the terminal step's info, err and steps, and the NEXT
 *     episode's first obs in obs_out (no wasted pass-through step). The new
 *     episode's first info is tr_mt_env_info(p, i).
 *
 * Seeds: seeds[i] (if seeds is non-NULL and nonzero) seeds main_rand of the
 * episode env i starts during the call, as tick_env's env_seed does. Zero
 * keeps the image's RNG state (tick_env's first episode).
 *
 * Process-wide state: the hellstone loader keeps the last checkpoint's
 * collections mapping process-wide and tick_env.c's options are globals, so
 * every live pool in a process shares one scenario and one set of
 * client / tile_updates / arena / player_full options (pools with the same
 * options share the image; tr_mt_create fails on a conflict).
 */
#ifndef TERRARIA_MT_ENV_H
#define TERRARIA_MT_ENV_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/* libhellstone_env.so is built -fvisibility=hidden: only TR_MT_API is exported. */
#if defined(__GNUC__)
#define TR_MT_API __attribute__((visibility("default")))
#else
#define TR_MT_API
#endif

#define TR_MT_ACT 6
#define TR_MT_OBS 379
#define TR_MT_PROG_OBS 458      /* env_mode 1 actor obs (prog_env.h TR_PROG_OBS) */
#define TR_MT_BOSS_OBS 415      /* env_mode 2 actor obs (boss_env.h TR_BOSS_OBS) */
#define TR_MT_PROG_CRITIC_OBS 32
#define TR_MT_INFO 24
#define TR_MT_MAX_GROUPS 64
#define TR_MT_MAX_SCENARIOS 256
#define TR_MT_HAS_FASTPATH 1
#define TR_MT_HAS_SNAPSHOT 1
#define TR_MT_HAS_SKIP_LIGHT 1
#define TR_MT_HAS_BOSS 1
#define TR_MT_HAS_STALL 1       /* tr_mt_cfg_t.stall_steps; env_mode 1 obs is TR_MT_PROG_OBS */
#define TR_MT_HAS_SELF_HIST 1   /* env_mode 1 obs [433..452]: own episode milestone bits */
#define TR_MT_HAS_IRON_OBS 1    /* env_mode 1 obs [453..457]: Iron/Lead ore, bars, memory */

enum {
    TR_MT_MODE_COMBAT = 0,
    TR_MT_MODE_PROGRESSION = 1,
    TR_MT_MODE_BOSS = 2 /* boss gauntlet (boss_env.h): 415 + 32 critic obs, 6 heads */
};

/* TR_MT_MODE_BOSS info[TR_MT_INFO] layout (TR_BOSS_I_* in boss_env.h):
 *   0 step reward          1 0 (no milestones)     2 player x (tiles)
 *   3 player y (tiles)     4 life                  5 life max
 *   6 dead                 7 boss x (tiles)        8 boss y (tiles)
 *   9 episode HP taken    10 boss killed          11 boss life / life_max
 *  12 episode boss damage 13 err                  14 ticks
 *  15 world time          16 day                  17 selected slot
 *  18 minion kills        19 QuickGrapple uses    20 QuickHeal uses
 *  21 live boss parts     22 outcome (TR_BOSS_*)  23 boss hp_pct
 * Done: dead, boss killed, boss despawned, err or max_steps. */

typedef struct {
    const char *const *scenarios; /* up to TR_MT_MAX_SCENARIOS paths (NULL = base-v2 default) */
    int32_t n_scenarios;          /* 0 or 1 = single scenario; 1..64 = multi-seed bank */
    int32_t n_envs;
    int32_t n_groups;             /* contiguous env groups, one per caller buffer */
    int32_t n_threads;            /* threads per group (0 = auto up to n_cpus) */
    int32_t frame_skip;           /* default 4 */
    int32_t max_steps;            /* default 1000 */
    int32_t client;               /* 0 dedicated server, 1 client frame */
    int32_t tile_updates;
    int32_t arena;
    int32_t player_full;          /* default 1 */
    uint64_t seed;                /* 0 = first episodes keep the image RNG (tick_env) */
    int32_t passthrough_reset;    /* 1 = tick_env pass-through step, 0 = immediate */
    int32_t prestage;             /* default 1: spare worlds cleaned by stager threads */
    int32_t n_spares;             /* spare worlds shared by all envs, 0 = max(8, n_envs) */
    int32_t n_stagers;            /* 0 = auto */
    int32_t spin_us;              /* workers / caller spin before a futex sleep, default 200 */
    int32_t eval_mode;            /* 0 = training (refuses holdout / s10001..s10999), 1 = eval */
    int32_t env_mode;             /* 0 = combat (default), 1 = progression, 2 = boss (TR_MT_MODE_BOSS) */
    int32_t liquid_radius;        /* 0 = full exact, >0 = radial tiles around player, <0 = off */
    int32_t skip_dust;            /* 0 = exact dust, 1 = skip dust in RL mode */
    int32_t skip_dirty;           /* 0 = exact dirty tracking, 1 = skip dirty tile log */
    int32_t skip_light;           /* 0 = exact client frame, 1 = skip light/waterfall/sky passes */
    int32_t boss_type;            /* env_mode 2: boss NPC type (50 King Slime, 4 EoC, 222 Queen Bee,
                                     113 WoF), default 50 */
    int32_t boss_hp_pct;          /* env_mode 2: boss starting HP percent 1..100, default 100
                                     (eval_mode 1 requires 100) */
    int32_t stall_steps;          /* env_mode 1: end the episode after this many env steps
                                     without a new milestone bit (0 = off). An episode-end
                                     rule only, so eval_mode 1 allows it. An armed Go-Explore
                                     restore starts a fresh stall window. */
} tr_mt_cfg_t;

typedef struct {
    uint64_t steps;          /* env steps (pass-through steps included) */
    uint64_t resets;         /* episode starts after the first */
    uint64_t swap_resets;    /* resets served by a ready spare */
    uint64_t sync_resets;    /* resets done in place on the step path */
    uint64_t reset_ns;       /* step-path reset time, summed */
    uint64_t reset_max_ns;   /* worst step-path reset */
    uint64_t stage_ns;       /* stager time, summed */
    uint64_t jobs;           /* group step jobs */
    uint64_t job_ns;         /* group step wall (kick to last env done), summed */
    uint64_t env_ns;         /* per-env step time (tick + observe + reset), summed */
    uint64_t env_max_ns;     /* slowest env of each job, summed */
    uint64_t image_bytes;
    uint64_t relocations;
    uint64_t reloc_pages;
    double load_s;           /* image build (two loads) */
    double create_s;         /* tr_mt_create wall */
    int32_t threads_per_group;
    int32_t n_stagers;
    int32_t n_spares;
} tr_mt_stats_t;

typedef struct tr_mt_pool tr_mt_pool_t;

TR_MT_API void tr_mt_cfg_default(tr_mt_cfg_t *cfg);
/* NULL on failure (reason on stderr and in tr_mt_last_error()). */
TR_MT_API tr_mt_pool_t *tr_mt_create(const tr_mt_cfg_t *cfg);
TR_MT_API const char *tr_mt_last_error(void);
TR_MT_API int tr_mt_obs_dim(const tr_mt_pool_t *p);
TR_MT_API int tr_mt_critic_dim(const tr_mt_pool_t *p);
TR_MT_API int tr_mt_info_dim(const tr_mt_pool_t *p);
TR_MT_API int tr_mt_act_dim(const tr_mt_pool_t *p);
/* Every env's current obs / info (starts a fresh episode first for any env
 * that has stepped since its episode began). 0 on success. */
TR_MT_API int tr_mt_reset_all(tr_mt_pool_t *p, float *obs_out, float *info_out);
TR_MT_API int tr_mt_reset_all_ex(tr_mt_pool_t *p, float *obs_out, float *critic_out,
                                 float *info_out);
/* Steps envs [start, start + count), which must be whole groups. Each
 * group is stepped by its own worker threads plus the calling thread.
 * Different callers may step disjoint groups concurrently. Any output may
 * be NULL. 0 on success. */
TR_MT_API int tr_mt_step_range(tr_mt_pool_t *p, int start, int count, const int32_t *actions,
                               const int32_t *seeds, float *obs_out, float *info_out,
                               int32_t *done_out, int32_t *err_out, int32_t *steps_out);
/* Non-blocking / async multi-buffer step API:
 * tr_mt_submit_range enqueues group_id's envs [start, start + count) into the
 * shared atomic work queue and returns immediately so multiple groups 0..B-1
 * can overlap in flight concurrently. actions and seeds are indexed by global
 * env index i in [start, start + count). 0 on success. */
TR_MT_API int tr_mt_submit_range(tr_mt_pool_t *p, int group_id, int start, int count,
                                 const int32_t *actions, const int32_t *seeds);
/* Wait only for group_id to complete (while other submitted groups keep
 * running on the persistent worker pool) and copy out its outputs. Any output
 * pointer may be NULL. 0 on success. */
TR_MT_API int tr_mt_wait_group(tr_mt_pool_t *p, int group_id, float *obs_out, float *info_out,
                               int32_t *done_out, int32_t *err_out, int32_t *steps_out);
TR_MT_API int tr_mt_wait_group_ex(tr_mt_pool_t *p, int group_id, float *obs_out,
                                  float *critic_out, float *info_out, int32_t *done_out,
                                  int32_t *err_out, int32_t *steps_out);
/* Env i's current episode state (immediate mode: after a done step, the
 * new episode's first obs / info). Valid until the next step of env i. */
struct tr_tick_sim;
TR_MT_API const float *tr_mt_env_obs(const tr_mt_pool_t *p, int i);
TR_MT_API const float *tr_mt_env_critic_obs(const tr_mt_pool_t *p, int i);
TR_MT_API const float *tr_mt_env_info(const tr_mt_pool_t *p, int i);
TR_MT_API const struct tr_tick_sim *tr_mt_env_sim(const tr_mt_pool_t *p, int i);
TR_MT_API void tr_mt_light_rgb(const struct tr_tick_sim *sim, int32_t x, int32_t y,
                               uint8_t *r, uint8_t *g, uint8_t *b);
TR_MT_API int32_t tr_mt_proj_frames(int32_t id);
TR_MT_API int tr_mt_group_of(const tr_mt_pool_t *p, int i);
TR_MT_API int tr_mt_group_start(const tr_mt_pool_t *p, int g);
TR_MT_API void tr_mt_get_stats(const tr_mt_pool_t *p, tr_mt_stats_t *out);
TR_MT_API void tr_mt_destroy(tr_mt_pool_t *p);

/* ---- Go-Explore sparse dirty-page snapshot / restore ------------------ */

typedef struct tr_mt_snap tr_mt_snap_t;

/* Capture env_idx's complete live state (sparse dirty 4 KiB pages vs its
 * memfd image, plus env metadata/prog/obs/critic/info). Must be called when
 * env_idx's group is idle (not mid-step). Returns NULL on error. */
TR_MT_API tr_mt_snap_t *tr_mt_snapshot_capture(tr_mt_pool_t *p, int env_idx);

/* Free a snapshot created by tr_mt_snapshot_capture. NULL-safe. */
TR_MT_API void tr_mt_snapshot_free(tr_mt_snap_t *snap);

/* Total heap bytes occupied by snap (struct + dirty page data). */
TR_MT_API size_t tr_mt_snapshot_bytes(const tr_mt_snap_t *snap);

/* Metadata getters on a snapshot. */
TR_MT_API int32_t tr_mt_snapshot_img_slot(const tr_mt_snap_t *snap);
TR_MT_API uint32_t tr_mt_snapshot_milestones(const tr_mt_snap_t *snap);

/* Restore snap immediately into env_idx (which must be idle; handles
 * cross-scenario img_slot switches cleanly by mapping/swapping to snap's
 * img_slot if different). Writes restored obs/critic/info to optional outputs.
 * Returns 0 on success. */
TR_MT_API int tr_mt_snapshot_restore_now(tr_mt_pool_t *p, int env_idx,
                                         const tr_mt_snap_t *snap,
                                         float *obs_out, float *critic_out,
                                         float *info_out);

/* Arm snap to be restored into env_idx on its NEXT episode reset (when
 * done==1 triggers reset in immediate mode, or on pass-through reset).
 * Passing snap == NULL clears any armed snapshot (returns to normal t=0 reset).
 * Snapshots are reference-counted internally (capture starts at 1, arm
 * retains, free/disarm/destroy releases) so freeing a snapshot while armed
 * cannot cause use-after-free. */
TR_MT_API int tr_mt_snapshot_arm(tr_mt_pool_t *p, int env_idx,
                                 tr_mt_snap_t *snap);

/* Fast O(1) getters on live env_idx for Go-Explore archive checks. */
TR_MT_API uint32_t tr_mt_env_milestones(const tr_mt_pool_t *p, int env_idx);
TR_MT_API int32_t tr_mt_env_img_slot(const tr_mt_pool_t *p, int env_idx);
TR_MT_API int32_t tr_mt_env_steps(const tr_mt_pool_t *p, int env_idx);

#ifdef __cplusplus
}
#endif

#endif
