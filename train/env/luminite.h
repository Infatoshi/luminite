/* ocean/luminite/luminite.h - Native C PufferLib 6.0 environment for Luminite
 * (the from-scratch C port of Terraria 1.4.4.9) over hellstone's tick.
 *
 * Two simulator backends with one env layout (tick_env protocol v2 arrays):
 *   sim_backend = 1 (default): libhellstone_env.so (hellstone mt_env.h) in
 *     process. Every env is a relocated MAP_PRIVATE clone of one memfd world
 *     image, stepped by a persistent per-group thread pool; resets swap in a
 *     pre-staged spare world. passthrough_reset = 0 (default) auto-resets in
 *     the done step itself (no pass-through step, below); 1 keeps tick_env's
 *     pass-through semantics bit for bit (parity tests).
 *   sim_backend = 0: spawns out/hellstone/tick_env (fork + execv), maps its
 *     protocol v2 futex shared-memory file.
 * Either way whole env groups are stepped (one group per PufferLib buffer, so
 * the two halves stay one step in flight). Zero Python, numpy, or ctypes in
 * the rollout loop.
 *
 *   - Legal multi-discrete action space {move 3, jump 2, use 2, aim 8, item 5}:
 *     aim is one of the 8 fixed directions (no aim=8 nearest-monster cheat),
 *     item selects any of the 5 hotbar slots unless lock_slot0 = 1.
 *   - 399-float observation: 15x21 tile grid, 11 player scalars, 53 NPC / item /
 *     time / inventory / nearest-hostile scalars (all exact tick_env floats),
 *     plus a 20-float previous-action one-hot (zero on episode start).
 *   - Bit-exact stardust/train/rewards.py::hunt_v5 (float32, same operation
 *     order, no FMA contraction) plus default-off shaping: r_gel, r_coins, and
 *     persistent per-pool 1/sqrt(n) cell novelty r_cell.
 *   - Pass-through reset (sim_backend 0, or 1 with passthrough_reset = 1):
 *     the step after a done answers with the next episode's first
 *     observation and ignores that step's action. That pass-through step gets
 *     reward 0 and terminal 1 (the RNN resets on the new episode's first
 *     observation and V(terminal obs) regresses to 0).
 *   - Immediate reset (sim_backend 1, passthrough_reset = 0): the done step
 *     returns the terminal step's reward and terminal 1 together with the
 *     next episode's first observation (prev-action one-hot zero); episode
 *     stats, prev_info and the cell-visit bitset restart from that episode's
 *     first info. Per-env episode seeds come from the same stream in the
 *     same order as the pass-through path.
 *   - Microsecond phase timers (kick, wait, reward, featurize, batch) and an
 *     atexit / destructor / SIGTERM reaper that kills the whole tick_env
 *     process group.
 */
#ifndef PUFFER_OCEAN_LUMINITE_H
#define PUFFER_OCEAN_LUMINITE_H

#ifndef _GNU_SOURCE
#define _GNU_SOURCE
#endif

#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <poll.h>
#include <pthread.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/prctl.h>
#include <sys/stat.h>
#include <sys/syscall.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include <linux/futex.h>

#include "terraria/mt_env.h"
#include "goexplore_archive.h"

/* Online DAgger collector (dagger_path): hellstone's scripted progression
 * teacher (hellstone/tests/prog_teacher.h, -I from build.sh) labels the
 * states the student visits. Its prog_env.h chain uses C11 _Static_assert,
 * which nvcc compiles as C++ here. tr_prog_aim_offset is hidden inside
 * libhellstone_env.so, so prog_aim.c carries a copy of the aim table. */
#if defined(__cplusplus) && !defined(_Static_assert)
#define _Static_assert static_assert
#define LUM_UNDEF_STATIC_ASSERT 1
#endif
#include "prog_teacher.h"
#ifdef LUM_UNDEF_STATIC_ASSERT
#undef _Static_assert
#undef LUM_UNDEF_STATIC_ASSERT
#endif

#ifndef TR_MT_HAS_STALL
#error "libhellstone_env mt_env.h predates TR_MT_HAS_STALL (stall_steps): rebuild luminite"
#endif
#ifndef TR_MT_HAS_SELF_HIST
#error "libhellstone_env mt_env.h predates TR_MT_HAS_SELF_HIST (453-float env_mode 1 obs): rebuild luminite"
#endif
#ifndef TR_MT_HAS_IRON_OBS
#error "libhellstone_env mt_env.h predates TR_MT_HAS_IRON_OBS (458-float env_mode 1 obs): rebuild luminite"
#endif

#ifndef TR_PROG_OBS
#define TR_PROG_OBS        TR_MT_PROG_OBS /* 458 */
#define TR_PROG_CRITIC_OBS 32
#define TR_PROG_ACT        6
#define TR_PROG_M_WOOD_1        (1u << 0)
#define TR_PROG_M_WOOD_10       (1u << 1)
#define TR_PROG_M_CRAFT_BENCH   (1u << 2)
#define TR_PROG_M_PLACE_BENCH   (1u << 3)
#define TR_PROG_M_STONE_20      (1u << 4)
#define TR_PROG_M_MINE_ORE      (1u << 5)
#define TR_PROG_M_CRAFT_TORCH   (1u << 6)
#define TR_PROG_M_CRAFT_FURNACE (1u << 7)
#define TR_PROG_M_CRAFT_SWORD    (1u << 8)
#define TR_PROG_M_KILL_HOSTILE   (1u << 9)
#define TR_PROG_M_PLACE_FURNACE  (1u << 10)
#define TR_PROG_M_METAL_BAR      (1u << 11)
#define TR_PROG_M_CRAFT_ANVIL    (1u << 12)
#define TR_PROG_M_PLACE_ANVIL    (1u << 13)
#define TR_PROG_M_METAL_PICK     (1u << 14)
#define TR_PROG_M_CRAFT_BOW      (1u << 15)
#define TR_PROG_M_ARMOR_PIECE    (1u << 16)
#define TR_PROG_M_LIFE_CRYSTAL   (1u << 17)
#define TR_PROG_M_BOSS_SUMMON    (1u << 18)
#define TR_PROG_M_KILL_BOSS      (1u << 19)
#endif

#ifdef __cplusplus
extern "C" {
#endif

/* ============================================================================
 * tick_env protocol v2 (hellstone/tests/tick_env.c)
 * ============================================================================ */

#define LUM_TE_MAGIC    0x4c4d4e45 /* "ENML" */
#define LUM_TE_VERSION  2
#define LUM_TE_ACT      6
#define LUM_TE_GRID_W   21
#define LUM_TE_GRID_H   15
#define LUM_TE_GRID_N   (LUM_TE_GRID_W * LUM_TE_GRID_H) /* 315 */
#define LUM_TE_OBS      379
#define LUM_TE_INFO     24
#define LUM_TE_SYNC     64

/* tick_env info fields (envclient.py INFO_NAMES) */
enum {
    LUM_I_X = 0, LUM_I_Y, LUM_I_VX, LUM_I_VY, LUM_I_LIFE, LUM_I_LIFE_MAX, LUM_I_DEAD,
    LUM_I_DEALT, LUM_I_KILLS, LUM_I_TAKEN, LUM_I_COINS, LUM_I_GEL, LUM_I_DIRT,
    LUM_I_STONE, LUM_I_WOOD, LUM_I_ITEMS, LUM_I_HOSTILES, LUM_I_NEAREST, LUM_I_ERR,
    LUM_I_TICKS, LUM_I_TIME, LUM_I_HITS, LUM_I_DAY, LUM_I_SLOT
};

typedef struct {
    int32_t magic, version, n_envs, obs_dim, info_dim, act_dim, frame_skip, max_steps;
    int64_t off_actions, off_seeds, off_obs, off_info, off_done, off_err, off_steps;
    int32_t n_groups;
    int64_t off_sync, off_env_gen, off_env_turn;
} LumTeHeader;

typedef struct {
    uint32_t gen;
    int32_t pending;
    uint32_t fin;
} LumTeSync;

typedef char lum_assert_hdr[sizeof(LumTeHeader) == 120 ? 1 : -1];

/* ============================================================================
 * Policy-facing layout
 * ============================================================================ */

#define LUM_OBS_SIZE    399
#define LUM_GRID_OFF    0    /* [0..314]   tick obs[11..325] */
#define LUM_PLAYER_OFF  315  /* [315..325] tick obs[0..10] */
#define LUM_REST_OFF    326  /* [326..378] tick obs[326..378] */
#define LUM_PREV_OFF    379  /* [379..398] previous-action one-hot */
#define LUM_PREV_N      20
#define LUM_NUM_ATNS    5
#define LUM_MAX_ATNS    6
#define LUM_ACT_N       20   /* 3 + 2 + 2 + 8 + 5 */

#define LUM_PROG_OBS_SIZE        TR_PROG_OBS        /* 458: env_mode 1 actor obs */
#define LUM_BOSS_OBS_SIZE        TR_MT_BOSS_OBS     /* 415: env_mode 2 actor obs */
#define LUM_PROG_CRITIC_OBS_SIZE TR_PROG_CRITIC_OBS /* 32 */
#define LUM_PROG_NUM_ATNS        TR_PROG_ACT        /* 6 */

static const int LUM_ACT_SIZES[LUM_NUM_ATNS] = {3, 2, 2, 8, 5};
static const int LUM_ACT_OFFS[LUM_NUM_ATNS] = {0, 3, 5, 7, 15};
/* act[5]: none + 12 recipes (prog_env.h TR_PROG_CRAFT_*, armor 11, summon 12). */
static const int LUM_PROG_ACT_SIZES[LUM_PROG_NUM_ATNS] = {3, 3, 3, 16, 10, 13};

/* env_mode == 2 (TR_MT_MODE_BOSS): 415 actor + the same critic obs as progression,
 * 6 heads {move 3, vert 3, fire 2, manual aim 16, hotbar 4, utility 3 =
 * none / QuickHeal / QuickGrapple}. Needs libhellstone_env.so with
 * TR_MT_HAS_BOSS (fails closed otherwise). */
#define LUM_BOSS_NUM_ATNS 6
static const int LUM_BOSS_ACT_SIZES[LUM_BOSS_NUM_ATNS] = {3, 3, 2, 16, 4, 3};
#define LUM_BOSS_I_KILL     10 /* 1 on the step the boss dies */
#define LUM_BOSS_I_HP_FRAC  11 /* boss life / life_max */
#define LUM_BOSS_I_DMG      12 /* episode damage dealt to the boss */
#define LUM_BOSS_I_GRAPPLE  19 /* episode QuickGrapple uses */
#define LUM_BOSS_I_HEAL     20 /* episode QuickHeal uses */

/* Milestone bits that count as tech progress for Go-Explore (a slime kill or a
 * crafted sword alone never opens a new frontier cell). */
#define LUM_TECH_MASK (~(TR_PROG_M_KILL_HOSTILE | TR_PROG_M_CRAFT_SWORD))

#define LUM_NOV_BITS    (1 << 17)
#define LUM_NOV_BYTES   (LUM_NOV_BITS / 8)
#define LUM_MAX_GROUPS  64

#ifndef LUM_TICK_ENV
#define LUM_TICK_ENV "out/hellstone/tick_env"
#endif
#ifndef LUM_SCENARIO
#define LUM_SCENARIO "out/golden/golden/scen/base-v2/scenario"
#endif

/* ============================================================================
 * PufferLib Log / State / Env structs
 * ============================================================================ */

typedef struct {
    float perf;
    float score;
    float episode_return;
    float episode_length;
    float kills;
    float dealt;
    float hits;
    float taken;
    float death_rate;
    float err_rate;
    float cells;
    float ep_nov;
    float milestones;
    float max_milestones;
    float wood;
    float stone;
    float ore;
    float bars;
    float m_wood1;
    float m_wood10;
    float m_craft_wb;
    float m_place_wb;
    float m_stone20;
    float m_ore;
    float m_torch;
    float m_furnace;
    float m_sword;
    float m_kill;
    float m_bar;
    float m_anvil;
    float m_pick;
    float m_place_furn;
    float m_bow;
    float m_armor;
    float ge_cells;
    float ge_max_tier;
    float ge_ram_mb;
    float ge_samples;
    float recycle_eps;
    float recycle_ring;
    /* Fresh t=0 episodes only (start_stage == 0), separate from Go-Explore
     * archive restores: sum of final milestone counts and episode count. */
    float t0_milestones;
    float t0_n;
    /* env_mode == 2 boss gauntlet */
    float boss_kill;
    float boss_hp_frac;
    float boss_dmg;
    float grapple_uses;
    float heal_uses;
    float n;
} Log;

typedef struct {
    int dummy;
} State;

/* One recorded episode (advance-only recycle ring entry or eval best trace). */
typedef struct {
    int env_idx;
    int start_stage;
    int end_stage;
    int frames;
    int scen_slot;
    uint32_t milestones;
    int64_t seed;
    float ret;
    uint64_t seq;
    int refs;              /* writer-thread references (recycle) */
    int evicted;           /* dropped from the ring while referenced */
    float* obs;            /* [frames, LUM_PROG_OBS_SIZE] actor obs the policy saw */
    uint8_t* act;          /* [frames, LUM_PROG_NUM_ATNS] actions taken on that obs */
    float* info;           /* trace only: [frames, LUM_TE_INFO] step info after the action */
    uint32_t* ms;          /* trace only: [frames] milestone bitmask after the action */
} LumRecEp;

/* LBC1 trajectory file header (same layout as src/bc.cu and luminite.c --record). */
typedef struct {
    char magic[4];
    uint32_t version;
    uint32_t num_eps;
    uint32_t obs_dim;
    uint32_t num_atns;
    uint32_t act_sizes[8];
    uint32_t reserved;
    uint64_t total_frames;
} LumLbcHeader;
typedef char lum_assert_lbc_hdr[sizeof(LumLbcHeader) == 64 ? 1 : -1];

/* LTR1 replay trace header: one full episode (obs, actions, info, milestones). */
typedef struct {
    char magic[4];         /* "LTR1" */
    uint32_t version;      /* 1 */
    uint32_t obs_dim;
    uint32_t num_atns;
    uint32_t info_dim;
    uint32_t frames;
    int64_t seed;          /* episode reset seed (0 = image RNG first episode) */
    int32_t scen_slot;     /* scenario index in the scenarios list */
    uint32_t milestones;   /* final milestone bitmask */
    int32_t start_stage;
    int32_t end_stage;
    float ret;
    int32_t env_idx;
    uint32_t act_sizes[8];
    char scenario[1024];
} LumTrHeader;
typedef char lum_assert_tr_hdr[sizeof(LumTrHeader) == 1112 ? 1 : -1];

typedef struct {
    /* Config */
    int n_envs;
    int n_groups;
    int frame_skip;
    int max_steps;
    int client_mode;
    int tile_updates;
    int arena;
    int spin_us;
    int lock_slot0;
    int cell_tiles;
    int timeout_ms;
    char tick_env[1024];
    char scenario[1024];
    char shm_path[256];

    float r_dealt, r_kill, r_taken, r_dead, r_approach, r_err, r_hit;
    float r_gel, r_coins, r_cell;

    /* Backend: 1 = in-process libhellstone_env.so, 0 = forked tick_env */
    int sim_backend;
    int n_threads;         /* backend 1: threads per group, 0 = auto */
    int passthrough;       /* backend 1: 1 = tick_env pass-through step, 0 = immediate reset */
    int immediate;         /* sim_backend == 1 && !passthrough */
    int eval_mode;         /* backend 1: 0 = training (refuses holdout), 1 = eval */
    int liquid_radius;     /* backend 1: 0 = full liquid, >0 = radial, -1 = skip */
    int skip_dust;         /* backend 1: 1 = skip dust update/emit */
    int skip_dirty;        /* backend 1: 1 = skip tile dirty-light marking */
    int critic_obs_size;   /* 0 = legacy 399-float obs; >0 = append privileged critic tail */
    int env_mode;          /* 0 = combat (399+critic, 5 heads), 1 = progression (415+critic, 6 heads),
                              2 = boss gauntlet (415+critic, 6 heads, TR_MT_HAS_BOSS) */
    int boss_type;         /* env_mode 2: NPC type (50 King Slime, 4 EoC, 222 Queen Bee, 113 WoF) */
    int boss_hp_pct;       /* env_mode 2: boss starting HP percent (eval forces 100) */
    int zero_obs;          /* eval sanity: 1 = policy sees an all-zero observation row */
    int stall_steps;       /* env_mode 1 stall horizon (tr_mt_cfg_t.stall_steps), 0 = off */
    int te_obs_dim;        /* 379 (combat) or 415 (progression) */
    int actor_obs_size;    /* 399 (combat) or 415 (progression) */
    int num_atns;          /* 5 (combat) or 6 (progression) */
    char scenarios_file[1024];
    tr_mt_pool_t* mt;
    uint8_t* mt_buf;       /* backend 1: storage behind the te_* arrays */

    /* Go-Explore archive (env_mode == 1 && goexplore_p > 0) */
    float goexplore_p;
    float goexplore_decay;
    int goexplore_max_cells;
    int goexplore_max_ram_mb;
    lum_ge_archive_t* ge;
    pthread_mutex_t ge_mu;
    int ge_mu_init;
    int* ge_best_tier;
    int* ge_start_stage;   /* stage of the snapshot armed for the NEXT reset */
    uint32_t* ge_seen_ms;  /* tech milestones (LUM_TECH_MASK) already seen this episode */
    int* ge_cur_stage;     /* start stage of the running episode (0 = fresh t=0) */
    int* ge_ended_stage;   /* start stage of the episode that ended on this step */

    /* skip_light fast path (libhellstone_env.so with TR_MT_HAS_SKIP_LIGHT) */
    int skip_light;

    /* Episode recorder: 1 = advance-only LBC1 recycler (training), 2 = eval best trace */
    int rec_mode;
    char recycle_path[1024];
    int recycle_min_stage;
    int recycle_max_eps;
    int recycle_flush_every;
    char trace_path[1024];
    int rec_cap;           /* frames per env buffer (max_steps + 8) */
    float* rec_obs;        /* [n, cap, 415] */
    uint8_t* rec_act;      /* [n, cap, 6] */
    float* rec_info;       /* trace only [n, cap, 24] */
    uint32_t* rec_ms;      /* trace only [n, cap] */
    int32_t* rec_len;
    int32_t* rec_start_stage;
    int32_t* rec_slot;
    int64_t* rec_seed;
    uint8_t* rec_bad;      /* overflow or step error: never accept */
    pthread_mutex_t rec_mu;
    pthread_cond_t rec_cv;
    int rec_sync_init;
    pthread_t rec_thread;
    int rec_thread_on;
    int rec_stop;
    LumRecEp** rec_ring;
    int rec_count;
    uint64_t rec_accepted;   /* episodes that passed lum_ge_should_recycle */
    uint64_t rec_seq;        /* ring inserts */
    uint64_t rec_flushed_seq;
    uint64_t rec_flushes;
    LumRecEp* rec_best;      /* trace mode */
    char (*scen_names)[1024];
    int n_scen;

    /* Online DAgger collector (env_mode 1, eval_mode 0, dagger_path set) */
    int dg_on;
    int dg_full;             /* dagger_max_eps reached: collection stopped */
    char dagger_path[1024];
    float dagger_beta;       /* per-step probability of executing the teacher action */
    int dagger_max_eps;
    int dagger_wood_target;
    int dg_cap;              /* frames per env buffer (max_steps + 8) */
    pt_teacher_t* dg_tc;     /* [n] scripted teacher state per env */
    int32_t* dg_ticks;       /* [n] episode ticks (steps * frame_skip) */
    int32_t* dg_t;           /* [n] steps taken in the running episode (0 = needs reset) */
    int32_t* dg_len;         /* [n] frames buffered */
    uint8_t* dg_elig;        /* [n] running episode is a fresh t=0 start */
    uint8_t* dg_bad;         /* [n] overflow or step error: drop */
    int32_t* dg_slot;
    int64_t* dg_seed;
    uint64_t* dg_rng;
    float* dg_obs;           /* [n, cap, 458] obs the student saw */
    uint8_t* dg_act;         /* [n, cap, 6] clean teacher labels */
    LumRecEp** dg_eps;       /* [dagger_max_eps] append-only, freed on close */
    int dg_count;
    int dg_flushed;
    uint64_t dg_drop_err, dg_drop_restore, dg_teacher_steps, dg_steps;
    pthread_mutex_t dg_mu;       /* dg_eps / dg_count / counters */
    pthread_mutex_t dg_flush_mu; /* one writer at a time */
    int dg_sync_init;

    /* tick_env process + mapping (backend 1: te_* point into mt_buf) */
    pid_t pid;
    int stdout_fd;
    uint8_t* base;
    size_t map_bytes;
    LumTeHeader* hdr;
    int32_t* te_actions;   /* [n, 6] */
    int32_t* te_seeds;     /* [n] */
    float* te_obs;         /* [n, te_obs_dim] */
    float* te_critic_obs;  /* [n, 32] when env_mode == 1, else NULL */
    float* te_info;        /* [n, 24] */
    int32_t* te_done;      /* [n] */
    int32_t* te_err;       /* [n] */
    int32_t* te_steps;     /* [n] */
    LumTeSync* sync[LUM_MAX_GROUPS];
    int group_start[LUM_MAX_GROUPS + 1];

    /* Per-env state */
    float* prev_info;      /* [n, 24] */
    uint8_t* pending;      /* [n] last valid step ended the episode */
    uint64_t* seed_rng;    /* [n] per-env seed stream */
    uint8_t* bits;         /* [n, NOV_BYTES] per-episode visited cells */
    int32_t* counts;       /* [NOV_BITS] persistent visit counts */
    double* ep_ret;
    double* ep_nov;
    int32_t* ep_len;
    float* ep_kills;
    float* ep_dealt;
    float* ep_hits;
    float* ep_taken;
    int32_t* ep_cells;
    float* ep_max_milestones;
    /* Last step's raw outcome (parity / debug) */
    uint8_t* last_valid;
    uint8_t* last_done;
    uint8_t* last_term;

    /* Phase timers (ns, atomics) */
    uint64_t t_kick_ns, t_wait_ns, t_rew_ns, t_feat_ns, t_batch_ns;
    uint64_t n_batches, total_steps, total_episodes, hung;
    uint64_t* wait_samples;
    uint64_t wait_samples_cap;
    uint64_t wait_samples_idx;
    int closed;
} LumPool;

typedef struct Luminite {
    Log log;
    State state;
    float* observations;
    float* actions;
    float* rewards;
    float* terminals;
    int num_agents;
    int slot_id;
    LumPool* pool;
} Luminite;

static inline void puffer_state_refresh(Luminite* env) { (void)env; }

/* Progression and boss modes share the 415 + critic obs layout and 6 raw heads. */
static inline int lum_prog_layout(const LumPool* p) {
    return p->env_mode == 1 || p->env_mode == 2;
}

static inline const int* lum_act_sizes(const LumPool* p) {
    if (p->env_mode == 2) return LUM_BOSS_ACT_SIZES;
    if (p->env_mode == 1) return LUM_PROG_ACT_SIZES;
    return LUM_ACT_SIZES;
}

/* ============================================================================
 * Helpers
 * ============================================================================ */

static inline uint64_t lum_now_ns(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ull + (uint64_t)ts.tv_nsec;
}

static inline uint64_t lum_rng_next(uint64_t* s) {
    uint64_t z = (*s += 0x9E3779B97F4A7C15ull);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    return z ^ (z >> 31);
}

static inline float lum_clampf(float v, float lo, float hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

/* Product rounded to float32 on its own (blocks FMA contraction so the reward
 * matches numpy's separate multiply and add bit for bit). */
static inline float lum_mul(float a, float b) {
    volatile float p = a * b;
    return p;
}

static inline long lum_futex(uint32_t* addr, int op, uint32_t val, const struct timespec* ts) {
    return syscall(SYS_futex, addr, op, val, ts, NULL, 0);
}

static inline int lum_group_of(const LumPool* p, int i) {
    return (int)((int64_t)i * p->n_groups / p->n_envs);
}

/* ============================================================================
 * Process lifecycle + reaper
 * ============================================================================ */

#define LUM_MAX_POOLS 16
static LumPool* g_lum_pools[LUM_MAX_POOLS];
static volatile sig_atomic_t g_lum_handlers_installed = 0;
static struct sigaction g_lum_old_term, g_lum_old_hup;

static void lum_kill_tree(LumPool* p, int sig) {
    if (p && p->pid > 0) {
        kill(-p->pid, sig); /* whole process group: master, holders, episodes */
        kill(p->pid, sig);
    }
}

static void lum_signal_reaper(int sig) {
    for (int i = 0; i < LUM_MAX_POOLS; i++) {
        if (g_lum_pools[i]) lum_kill_tree(g_lum_pools[i], SIGKILL);
    }
    struct sigaction* old = (sig == SIGTERM) ? &g_lum_old_term : &g_lum_old_hup;
    sigaction(sig, old, NULL);
    raise(sig);
}

static void lum_pool_close(LumPool* p);
static void lum_rec_shutdown(LumPool* p);
static void lum_dg_shutdown(LumPool* p);

/* Only forked tick_env pools need reaping at exit. An in-process pool owns no
 * external process, and other threads may still be stepping it during exit. */
static void lum_atexit_reaper(void) {
    for (int i = 0; i < LUM_MAX_POOLS; i++) {
        if (g_lum_pools[i] && g_lum_pools[i]->sim_backend == 0) lum_pool_close(g_lum_pools[i]);
    }
}

__attribute__((destructor)) static void lum_destructor_reaper(void) {
    lum_atexit_reaper();
}

static void lum_register_pool(LumPool* p) {
    static int atexit_done = 0;
    for (int i = 0; i < LUM_MAX_POOLS; i++) {
        if (!g_lum_pools[i]) { g_lum_pools[i] = p; break; }
    }
    if (!atexit_done) {
        atexit(lum_atexit_reaper);
        atexit_done = 1;
    }
    if (!g_lum_handlers_installed) {
        struct sigaction cur;
        struct sigaction sa;
        memset(&sa, 0, sizeof(sa));
        sa.sa_handler = lum_signal_reaper;
        sigemptyset(&sa.sa_mask);
        /* Only take over signals nobody else handles (keeps Python's own handlers). */
        if (sigaction(SIGTERM, NULL, &cur) == 0 && cur.sa_handler == SIG_DFL) {
            sigaction(SIGTERM, &sa, &g_lum_old_term);
        }
        if (sigaction(SIGHUP, NULL, &cur) == 0 && cur.sa_handler == SIG_DFL) {
            sigaction(SIGHUP, &sa, &g_lum_old_hup);
        }
        g_lum_handlers_installed = 1;
    }
}

static void lum_unregister_pool(LumPool* p) {
    for (int i = 0; i < LUM_MAX_POOLS; i++) {
        if (g_lum_pools[i] == p) g_lum_pools[i] = NULL;
    }
}

static int lum_read_ready(LumPool* p, int timeout_ms) {
    char line[256];
    size_t n = 0;
    uint64_t t0 = lum_now_ns();
    while (n + 1 < sizeof(line)) {
        int left = timeout_ms - (int)((lum_now_ns() - t0) / 1000000ull);
        if (left <= 0) return -1;
        struct pollfd pfd = {p->stdout_fd, POLLIN, 0};
        int rc = poll(&pfd, 1, left);
        if (rc < 0 && errno == EINTR) continue;
        if (rc <= 0) return -1;
        ssize_t r = read(p->stdout_fd, line + n, 1);
        if (r <= 0) return -1;
        if (line[n] == '\n') break;
        n++;
    }
    line[n] = 0;
    if (strncmp(line, "READY", 5) != 0) {
        fprintf(stderr, "[luminite] tick_env did not start: '%s'\n", line);
        return -1;
    }
    return 0;
}

static void lum_pool_free_arrays(LumPool* p) {
    free(p->prev_info); free(p->pending); free(p->seed_rng); free(p->bits);
    free(p->counts); free(p->ep_ret); free(p->ep_nov); free(p->ep_len);
    free(p->ep_kills); free(p->ep_dealt); free(p->ep_hits); free(p->ep_taken);
    free(p->ep_cells); free(p->ep_max_milestones);
    free(p->last_valid); free(p->last_done); free(p->last_term);
    free(p->wait_samples);
    free(p->ge_best_tier); free(p->ge_start_stage);
    free(p->ge_seen_ms); free(p->ge_cur_stage); free(p->ge_ended_stage);
    p->ge_best_tier = NULL; p->ge_start_stage = NULL;
    p->ge_seen_ms = NULL; p->ge_cur_stage = NULL; p->ge_ended_stage = NULL;
    free(p->rec_obs); free(p->rec_act); free(p->rec_info); free(p->rec_ms);
    free(p->rec_len); free(p->rec_start_stage); free(p->rec_slot); free(p->rec_seed);
    free(p->rec_bad); free(p->rec_ring); free(p->scen_names);
    p->rec_obs = NULL; p->rec_act = NULL; p->rec_info = NULL; p->rec_ms = NULL;
    p->rec_len = NULL; p->rec_start_stage = NULL; p->rec_slot = NULL; p->rec_seed = NULL;
    p->rec_bad = NULL; p->rec_ring = NULL; p->scen_names = NULL;
}

static void lum_pool_close(LumPool* p) {
    if (!p || p->closed) return;
    p->closed = 1;
    lum_rec_shutdown(p);
    lum_dg_shutdown(p);
    lum_unregister_pool(p);
    if (p->mt) {
        tr_mt_destroy(p->mt);
        p->mt = NULL;
    }
#ifdef TR_MT_HAS_SNAPSHOT
    if (p->ge) {
        lum_ge_destroy(p->ge);
        p->ge = NULL;
    }
    if (p->ge_mu_init) {
        pthread_mutex_destroy(&p->ge_mu);
        p->ge_mu_init = 0;
    }
#endif
    if (p->mt_buf) {
        free(p->mt_buf);
        p->mt_buf = NULL;
    }
    if (p->pid > 0) {
        lum_kill_tree(p, SIGTERM);
        uint64_t t0 = lum_now_ns();
        int st;
        while (waitpid(p->pid, &st, WNOHANG) == 0) {
            if (lum_now_ns() - t0 > 2000000000ull) {
                lum_kill_tree(p, SIGKILL);
                waitpid(p->pid, &st, 0);
                break;
            }
            usleep(2000);
        }
        /* Holders and episode children die by PDEATHSIG / group kill; sweep the
         * group and wait (up to 5 s) until no process is left in it. */
        kill(-p->pid, SIGKILL);
        uint64_t t1 = lum_now_ns();
        while (kill(-p->pid, 0) == 0 && lum_now_ns() - t1 < 5000000000ull) {
            kill(-p->pid, SIGKILL);
            usleep(5000);
        }
        p->pid = -1;
    }
    if (p->base && p->base != MAP_FAILED) munmap(p->base, p->map_bytes);
    p->base = NULL;
    if (p->stdout_fd >= 0) close(p->stdout_fd);
    p->stdout_fd = -1;
    if (p->shm_path[0]) {
        unlink(p->shm_path);
        char logp[300];
        snprintf(logp, sizeof(logp), "%s.log", p->shm_path);
        unlink(logp);
    }
    lum_pool_free_arrays(p);
}

/* ============================================================================
 * Featurization
 * ============================================================================ */

static inline void lum_featurize(const LumPool* p, int env_idx, const float* te_obs,
                                 const int* prev_act, float* out) {
    if (p->zero_obs) {
        /* Blind-policy sanity: the policy sees nothing (actor and critic slices). */
        memset(out, 0, (size_t)(p->actor_obs_size + p->critic_obs_size) * sizeof(float));
        return;
    }
    if (lum_prog_layout(p)) {
        memcpy(out, te_obs, (size_t)p->actor_obs_size * sizeof(float));
        if (p->critic_obs_size > 0) {
            float* c_out = out + p->actor_obs_size;
            int c_n = p->critic_obs_size;
            memset(c_out, 0, (size_t)c_n * sizeof(float));
            if (p->te_critic_obs) {
                int copy_n = c_n < LUM_PROG_CRITIC_OBS_SIZE ? c_n : LUM_PROG_CRITIC_OBS_SIZE;
                memcpy(c_out, p->te_critic_obs + (size_t)env_idx * LUM_PROG_CRITIC_OBS_SIZE,
                       (size_t)copy_n * sizeof(float));
            }
        }
        return;
    }
    memcpy(out + LUM_GRID_OFF, te_obs + 11, LUM_TE_GRID_N * sizeof(float));
    memcpy(out + LUM_PLAYER_OFF, te_obs, 11 * sizeof(float));
    memcpy(out + LUM_REST_OFF, te_obs + 326, (LUM_TE_OBS - 326) * sizeof(float));
    memset(out + LUM_PREV_OFF, 0, LUM_PREV_N * sizeof(float));
    if (prev_act) {
        for (int h = 0; h < LUM_NUM_ATNS; h++) {
            out[LUM_PREV_OFF + LUM_ACT_OFFS[h] + prev_act[h]] = 1.0f;
        }
    }
    if (p->critic_obs_size > 0) {
        float* c_out = out + LUM_OBS_SIZE;
        int c_n = p->critic_obs_size;
        memset(c_out, 0, (size_t)c_n * sizeof(float));
        const float* info = p->te_info + (size_t)env_idx * LUM_TE_INFO;
        float lm = info[LUM_I_LIFE_MAX] > 0.0f ? info[LUM_I_LIFE_MAX] : 100.0f;
        float priv[32] = {
            info[LUM_I_X] / 1600.0f,
            info[LUM_I_Y] / 1600.0f,
            info[LUM_I_VX] / 20.0f,
            info[LUM_I_VY] / 20.0f,
            info[LUM_I_LIFE] / lm,
            lm / 500.0f,
            info[LUM_I_DEAD],
            info[LUM_I_DEALT] / 100.0f,
            info[LUM_I_KILLS],
            info[LUM_I_TAKEN] / 100.0f,
            info[LUM_I_COINS] / 100.0f,
            info[LUM_I_GEL] / 100.0f,
            info[LUM_I_DIRT] / 100.0f,
            info[LUM_I_STONE] / 100.0f,
            info[LUM_I_WOOD] / 100.0f,
            info[LUM_I_ITEMS] / 50.0f,
            info[LUM_I_HOSTILES] / 20.0f,
            info[LUM_I_NEAREST] / 1600.0f,
            info[LUM_I_ERR],
            info[LUM_I_TICKS] / 4000.0f,
            info[LUM_I_TIME] / 54000.0f,
            info[LUM_I_HITS],
            info[LUM_I_DAY],
            info[LUM_I_SLOT] / 10.0f,
            (float)p->ep_ret[env_idx] / 10.0f,
            (float)p->ep_len[env_idx] / 1000.0f,
            p->ep_kills[env_idx] / 10.0f,
            p->ep_dealt[env_idx] / 100.0f,
            p->ep_hits[env_idx] / 10.0f,
            p->ep_taken[env_idx] / 100.0f,
            (float)p->ep_cells[env_idx] / 100.0f,
            (float)p->ep_nov[env_idx] / 10.0f,
        };
        int copy_n = c_n < 32 ? c_n : 32;
        memcpy(c_out, priv, (size_t)copy_n * sizeof(float));
    }
}

/* ============================================================================
 * Reward: bit-exact stardust/train/rewards.py::hunt_v5 + composable shaping
 * ============================================================================ */

static inline float lum_hunt_v5(const LumPool* p, const float* info, const float* prev) {
    /* combat_v1: 0.1*dealt + 1.0*kills - 0.05*taken - 2.0*dead (left to right) */
    float r = lum_mul(p->r_dealt, info[LUM_I_DEALT]) + lum_mul(p->r_kill, info[LUM_I_KILLS]);
    r = r - lum_mul(p->r_taken, info[LUM_I_TAKEN]);
    r = r - lum_mul(p->r_dead, info[LUM_I_DEAD]);
    /* hunt_v3: potential shaping toward the nearest monster, clip [-3, 3] */
    float d_now = info[LUM_I_NEAREST], d_prev = prev[LUM_I_NEAREST];
    float approach = 0.0f;
    if (d_now >= 0.0f && d_prev >= 0.0f) approach = lum_clampf(d_prev - d_now, -3.0f, 3.0f);
    r = r + lum_mul(p->r_approach, approach);
    /* hunt_v4: unported-path penalty */
    r = r - lum_mul(p->r_err, info[LUM_I_ERR]);
    /* hunt_v5: landed hits */
    r = r + lum_mul(p->r_hit, info[LUM_I_HITS]);
    return r;
}

static inline uint32_t lum_cell_hash(const LumPool* p, const float* info, float ep_kills) {
    int ct = p->cell_tiles > 0 ? p->cell_tiles : 8;
    int64_t cx = (int64_t)floorf(info[LUM_I_X] / (float)ct);
    int64_t cy = (int64_t)floorf(info[LUM_I_Y] / (float)ct);
    float lm = info[LUM_I_LIFE_MAX];
    int hp_q = lm > 0.0f ? (int)(4.0f * info[LUM_I_LIFE] / lm) : 0;
    if (hp_q < 0) hp_q = 0;
    if (hp_q > 4) hp_q = 4;
    int kc = (int)ep_kills;
    if (kc > 3) kc = 3;
    uint64_t h = (uint64_t)cx * 0x9E3779B97F4A7C15ull;
    h ^= (uint64_t)cy * 0xC2B2AE3D27D4EB4Full + (h << 6) + (h >> 2);
    h ^= (uint64_t)(hp_q * 4 + kc) * 0x165667B19E3779F9ull;
    h ^= h >> 31;
    h *= 0xD6E8FEB86659FD93ull;
    h ^= h >> 32;
    return (uint32_t)(h & (uint64_t)(LUM_NOV_BITS - 1));
}

/* ============================================================================
 * Pool create / reset / step
 * ============================================================================ */

static int lum_load_scenarios(const char* path, char bufs[TR_MT_MAX_SCENARIOS][1024],
                              const char* ptrs[TR_MT_MAX_SCENARIOS]) {
    FILE* f = fopen(path, "r");
    if (!f) {
        fprintf(stderr, "[luminite] failed to open scenarios_file '%s': %s\n", path, strerror(errno));
        return -1;
    }
    int count = 0;
    char line[1024];
    while (fgets(line, sizeof(line), f)) {
        char* s = line;
        while (*s == ' ' || *s == '\t' || *s == '\r' || *s == '\n') s++;
        size_t len = strlen(s);
        while (len > 0 && (s[len - 1] == ' ' || s[len - 1] == '\t' || s[len - 1] == '\r' || s[len - 1] == '\n')) {
            s[--len] = 0;
        }
        if (len == 0 || s[0] == '#') continue;
        if (count >= TR_MT_MAX_SCENARIOS) {
            fprintf(stderr, "[luminite] scenarios_file '%s' exceeds TR_MT_MAX_SCENARIOS=%d\n",
                    path, TR_MT_MAX_SCENARIOS);
            fclose(f);
            return -1;
        }
        snprintf(bufs[count], 1024, "%s", s);
        ptrs[count] = bufs[count];
        count++;
    }
    fclose(f);
    if (count == 0) {
        fprintf(stderr, "[luminite] scenarios_file '%s' has no valid scenario paths\n", path);
        return -1;
    }
    return count;
}

#ifdef TR_MT_HAS_SNAPSHOT
static void* lum_ge_cap_cb(void* ctx, int env_idx, size_t* bytes_out) {
    LumPool* p = (LumPool*)ctx;
    tr_mt_snap_t* snap = tr_mt_snapshot_capture(p->mt, env_idx);
    if (!snap) {
        if (bytes_out) *bytes_out = 0;
        return NULL;
    }
    if (bytes_out) *bytes_out = tr_mt_snapshot_bytes(snap);
    return snap;
}

static void lum_ge_free_cb(void* ctx, void* snap) {
    (void)ctx;
    tr_mt_snapshot_free((tr_mt_snap_t*)snap);
}
#endif

/* ============================================================================
 * Episode recorder (env_mode == 1, immediate reset only)
 *
 * rec_mode 1, advance-only recycler (eval_mode == 0, recycle_path set): every
 * env records the actor obs it was shown and the action it took. When an
 * episode ends cleanly (done, no step error) with
 * lum_ge_should_recycle(start_stage, end_stage, recycle_min_stage), where
 * start_stage is the Go-Explore snapshot stage it was restored from (0 for a
 * t=0 reset) and end_stage = lum_ge_stage(final milestones), the episode
 * joins a top-K ring of recycle_max_eps episodes: once full, a new episode
 * enters only if its (end_stage, return) strictly beats the lowest-ranked
 * entry, which it evicts (oldest first on full ties), so shallow episodes
 * never displace deeper ones. With a multi-world scenarios list, each world is
 * capped at ceil(recycle_max_eps / n_scen) (>= 2) entries and a world with no
 * entries yet can claim a slot from a world holding >= 2 (lum_rec_pick_slot),
 * so one easy world cannot fill the ring. A writer thread rewrites recycle_path as a valid
 * LBC1 file (tmp + rename, episodes sorted by end_stage desc) every
 * recycle_flush_every ring inserts and once more on close, so src/bc.cu can
 * read it at any time.
 *
 * rec_mode 2, eval best trace (trace_path set): keeps the single episode with
 * the highest (end_stage, milestone popcount, return) and rewrites trace_path
 * as an LTR1 file whenever the best improves.
 * ============================================================================ */

static inline int lum_popcount32(uint32_t v) { return __builtin_popcount(v); }

static void lum_rec_ep_free(LumRecEp* e) {
    if (!e) return;
    free(e->obs); free(e->act); free(e->info); free(e->ms);
    free(e);
}

static int lum_rec_write_all(FILE* f, const void* buf, size_t sz, size_t n) {
    return n == 0 || fwrite(buf, sz, n, f) == n;
}

static int lum_rec_cmp_stage_desc(const void* a, const void* b) {
    const LumRecEp* x = *(const LumRecEp* const*)a;
    const LumRecEp* y = *(const LumRecEp* const*)b;
    int x_t0 = x->start_stage == 0;
    int y_t0 = y->start_stage == 0;
    if (x_t0 != y_t0) return y_t0 - x_t0; /* t=0 episodes first */
    if (x->end_stage != y->end_stage) return y->end_stage - x->end_stage;
    return (x->seq < y->seq) - (x->seq > y->seq);
}

/* Writes eps[0..n) as an LBC1 file at path via path.tmp + rename. 0 on success. */
static int lum_rec_write_lbc1(const char* path, LumRecEp** eps, int n, uint64_t* frames_out) {
    char tmp[1100];
    snprintf(tmp, sizeof(tmp), "%s.tmp.%d", path, (int)getpid());
    FILE* f = fopen(tmp, "wb");
    if (!f) {
        fprintf(stderr, "[luminite] recycle: cannot open %s: %s\n", tmp, strerror(errno));
        return -1;
    }
    LumLbcHeader hdr;
    memset(&hdr, 0, sizeof(hdr));
    memcpy(hdr.magic, "LBC1", 4);
    hdr.version = 1;
    hdr.num_eps = (uint32_t)n;
    hdr.obs_dim = LUM_PROG_OBS_SIZE;
    hdr.num_atns = LUM_PROG_NUM_ATNS;
    for (int h = 0; h < LUM_PROG_NUM_ATNS; h++) hdr.act_sizes[h] = (uint32_t)LUM_PROG_ACT_SIZES[h];
    int64_t* offs = (int64_t*)calloc((size_t)n + 1, sizeof(int64_t));
    for (int e = 0; e < n; e++) offs[e + 1] = offs[e] + eps[e]->frames;
    hdr.total_frames = (uint64_t)offs[n];
    int ok = lum_rec_write_all(f, &hdr, sizeof(hdr), 1)
          && lum_rec_write_all(f, offs, sizeof(int64_t), (size_t)n + 1);
    for (int e = 0; e < n && ok; e++)
        ok = lum_rec_write_all(f, eps[e]->obs, sizeof(float), (size_t)eps[e]->frames * LUM_PROG_OBS_SIZE);
    for (int e = 0; e < n && ok; e++)
        ok = lum_rec_write_all(f, eps[e]->act, 1, (size_t)eps[e]->frames * LUM_PROG_NUM_ATNS);
    if (fclose(f) != 0) ok = 0;
    if (frames_out) *frames_out = (uint64_t)offs[n];
    free(offs);
    if (!ok || rename(tmp, path) != 0) {
        fprintf(stderr, "[luminite] recycle: write %s failed: %s\n", path, strerror(errno));
        unlink(tmp);
        return -1;
    }
    /* Sidecar: one JSON line per episode, same order as the LBC1 offsets. */
    char meta[1100], meta_tmp[1200];
    snprintf(meta, sizeof(meta), "%s.meta.jsonl", path);
    snprintf(meta_tmp, sizeof(meta_tmp), "%s.tmp.%d", meta, (int)getpid());
    FILE* mf = fopen(meta_tmp, "w");
    if (mf) {
        for (int e = 0; e < n; e++) {
            fprintf(mf, "{\"ep\": %d, \"frames\": %d, \"start_stage\": %d, \"end_stage\": %d, "
                    "\"milestones\": %u, \"ret\": %.4f, \"seed\": %lld, \"scen_slot\": %d, \"seq\": %llu}\n",
                    e, eps[e]->frames, eps[e]->start_stage, eps[e]->end_stage, eps[e]->milestones,
                    (double)eps[e]->ret, (long long)eps[e]->seed, eps[e]->scen_slot,
                    (unsigned long long)eps[e]->seq);
        }
        if (fclose(mf) == 0) rename(meta_tmp, meta);
        else unlink(meta_tmp);
    }
    return 0;
}

static int lum_rec_write_trace(const LumPool* p, const LumRecEp* e) {
    char tmp[1100];
    snprintf(tmp, sizeof(tmp), "%s.tmp.%d", p->trace_path, (int)getpid());
    FILE* f = fopen(tmp, "wb");
    if (!f) {
        fprintf(stderr, "[luminite] trace: cannot open %s: %s\n", tmp, strerror(errno));
        return -1;
    }
    LumTrHeader hdr;
    memset(&hdr, 0, sizeof(hdr));
    memcpy(hdr.magic, "LTR1", 4);
    hdr.version = 1;
    hdr.obs_dim = (uint32_t)p->te_obs_dim;
    hdr.num_atns = LUM_PROG_NUM_ATNS;
    hdr.info_dim = LUM_TE_INFO;
    hdr.frames = (uint32_t)e->frames;
    hdr.seed = e->seed;
    hdr.scen_slot = e->scen_slot;
    hdr.milestones = e->milestones;
    hdr.start_stage = e->start_stage;
    hdr.end_stage = e->end_stage;
    hdr.ret = e->ret;
    hdr.env_idx = e->env_idx;
    const int* trace_sizes = lum_act_sizes(p);
    for (int h = 0; h < LUM_PROG_NUM_ATNS; h++) hdr.act_sizes[h] = (uint32_t)trace_sizes[h];
    const char* scen = p->scenario;
    if (p->scen_names && e->scen_slot >= 0 && e->scen_slot < p->n_scen) scen = p->scen_names[e->scen_slot];
    snprintf(hdr.scenario, sizeof(hdr.scenario), "%s", scen);
    size_t fr = (size_t)e->frames;
    int ok = lum_rec_write_all(f, &hdr, sizeof(hdr), 1)
          && lum_rec_write_all(f, e->obs, sizeof(float), fr * (size_t)p->te_obs_dim)
          && lum_rec_write_all(f, e->act, 1, fr * LUM_PROG_NUM_ATNS)
          && lum_rec_write_all(f, e->info, sizeof(float), fr * LUM_TE_INFO)
          && lum_rec_write_all(f, e->ms, sizeof(uint32_t), fr);
    if (fclose(f) != 0) ok = 0;
    if (!ok || rename(tmp, p->trace_path) != 0) {
        fprintf(stderr, "[luminite] trace: write %s failed: %s\n", p->trace_path, strerror(errno));
        unlink(tmp);
        return -1;
    }
    return 0;
}

/* One flush: snapshot the ring under the lock, write without it. Caller holds no lock. */
static void lum_rec_flush(LumPool* p) {
    pthread_mutex_lock(&p->rec_mu);
    int n = p->rec_count;
    uint64_t seq = p->rec_seq;
    if (n == 0 || seq == p->rec_flushed_seq) {
        pthread_mutex_unlock(&p->rec_mu);
        return;
    }
    LumRecEp** eps = (LumRecEp**)malloc((size_t)n * sizeof(LumRecEp*));
    for (int k = 0; k < n; k++) {
        eps[k] = p->rec_ring[k];
        eps[k]->refs++;
    }
    pthread_mutex_unlock(&p->rec_mu);

    qsort(eps, (size_t)n, sizeof(LumRecEp*), lum_rec_cmp_stage_desc);
    uint64_t frames = 0;
    int rc = lum_rec_write_lbc1(p->recycle_path, eps, n, &frames);
    /* Sorted t=0 first, so end_stage is not monotone across the whole array. */
    int max_stage = eps[0]->end_stage;
    int min_stage = eps[0]->end_stage;
    int t0_eps = 0;
    int unique_scens = 0;
    for (int k = 0; k < n; k++) {
        if (eps[k]->end_stage > max_stage) max_stage = eps[k]->end_stage;
        if (eps[k]->end_stage < min_stage) min_stage = eps[k]->end_stage;
        t0_eps += eps[k]->start_stage == 0;
        int seen = 0;
        for (int j = 0; j < k && !seen; j++) seen = eps[j]->scen_slot == eps[k]->scen_slot;
        unique_scens += !seen;
    }

    pthread_mutex_lock(&p->rec_mu);
    for (int k = 0; k < n; k++) {
        if (--eps[k]->refs == 0 && eps[k]->evicted) lum_rec_ep_free(eps[k]);
    }
    if (rc == 0) {
        p->rec_flushed_seq = seq;
        p->rec_flushes++;
    }
    uint64_t accepted = p->rec_accepted;
    pthread_mutex_unlock(&p->rec_mu);
    free(eps);
    if (rc == 0) {
        fprintf(stderr, "[luminite] recycle flush path=%s eps=%d t0_eps=%d frames=%llu "
                "min_end_stage=%d max_end_stage=%d unique_scens=%d accepted=%llu\n",
                p->recycle_path, n, t0_eps, (unsigned long long)frames, min_stage, max_stage,
                unique_scens, (unsigned long long)accepted);
    }
}

static void* lum_rec_writer_main(void* arg) {
    LumPool* p = (LumPool*)arg;
    for (;;) {
        pthread_mutex_lock(&p->rec_mu);
        while (!p->rec_stop && p->rec_seq - p->rec_flushed_seq < (uint64_t)p->recycle_flush_every) {
            pthread_cond_wait(&p->rec_cv, &p->rec_mu);
        }
        int stop = p->rec_stop;
        pthread_mutex_unlock(&p->rec_mu);
        lum_rec_flush(p);
        if (stop) break;
    }
    return NULL;
}

/* Allocates the recorder. Returns 0 on success (or when disabled), -1 on error. */
static int lum_rec_init(LumPool* p, const char* recycle_path, int recycle_min_stage, int recycle_max_eps,
                        int recycle_flush_every, const char* trace_path,
                        char scen_bufs[][1024], int n_scen) {
    int want_recycle = recycle_path && recycle_path[0];
    int want_trace = trace_path && trace_path[0];
    if (!want_recycle && !want_trace) return 0;
    if (want_recycle && want_trace) {
        fprintf(stderr, "[luminite] FATAL: recycle_path and trace_path are mutually exclusive\n");
        return -1;
    }
    if (!lum_prog_layout(p) || !p->immediate || (want_recycle && p->env_mode != 1)) {
        fprintf(stderr, "[luminite] FATAL: recycle_path needs env_mode=1 and trace_path env_mode=1|2, "
                "with sim_backend=1, passthrough_reset=0 (env_mode=%d immediate=%d)\n",
                p->env_mode, p->immediate);
        return -1;
    }
    if (want_recycle && p->eval_mode != 0) {
        fprintf(stderr, "[luminite] FATAL: eval_mode != 0 forbids recycle_path (training-only recycler)\n");
        return -1;
    }
    p->rec_mode = want_recycle ? 1 : 2;
    if (want_recycle) snprintf(p->recycle_path, sizeof(p->recycle_path), "%s", recycle_path);
    if (want_trace) snprintf(p->trace_path, sizeof(p->trace_path), "%s", trace_path);
    p->recycle_min_stage = recycle_min_stage;
    p->recycle_max_eps = recycle_max_eps > 0 ? recycle_max_eps : 256;
    p->recycle_flush_every = recycle_flush_every > 0 ? recycle_flush_every : 8;
    p->rec_cap = (p->max_steps > 0 ? p->max_steps : 1000) + 8;
    size_t n = (size_t)p->n_envs, cap = (size_t)p->rec_cap;
    p->rec_obs = (float*)malloc(n * cap * (size_t)p->te_obs_dim * sizeof(float));
    p->rec_act = (uint8_t*)malloc(n * cap * LUM_PROG_NUM_ATNS);
    if (p->rec_mode == 2) {
        p->rec_info = (float*)malloc(n * cap * LUM_TE_INFO * sizeof(float));
        p->rec_ms = (uint32_t*)malloc(n * cap * sizeof(uint32_t));
    }
    p->rec_len = (int32_t*)calloc(n, sizeof(int32_t));
    p->rec_start_stage = (int32_t*)calloc(n, sizeof(int32_t));
    p->rec_slot = (int32_t*)calloc(n, sizeof(int32_t));
    p->rec_seed = (int64_t*)calloc(n, sizeof(int64_t));
    p->rec_bad = (uint8_t*)calloc(n, 1);
    p->rec_ring = (LumRecEp**)calloc((size_t)p->recycle_max_eps, sizeof(LumRecEp*));
    if (!p->rec_obs || !p->rec_act || (p->rec_mode == 2 && (!p->rec_info || !p->rec_ms))) {
        fprintf(stderr, "[luminite] FATAL: recorder alloc failed (%zu MB)\n",
                n * cap * (LUM_PROG_OBS_SIZE * 4 + LUM_PROG_NUM_ATNS) >> 20);
        return -1;
    }
    if (n_scen > 0) {
        p->scen_names = (char(*)[1024])calloc((size_t)n_scen, 1024);
        for (int k = 0; k < n_scen; k++) snprintf(p->scen_names[k], 1024, "%s", scen_bufs[k]);
        p->n_scen = n_scen;
    }
    pthread_mutex_init(&p->rec_mu, NULL);
    pthread_cond_init(&p->rec_cv, NULL);
    p->rec_sync_init = 1;
    if (p->rec_mode == 1) {
        if (pthread_create(&p->rec_thread, NULL, lum_rec_writer_main, p) != 0) {
            fprintf(stderr, "[luminite] FATAL: recycle writer thread failed\n");
            return -1;
        }
        p->rec_thread_on = 1;
    }
    fprintf(stderr, "[luminite] recorder mode=%s path=%s min_stage=%d max_eps=%d flush_every=%d "
            "buf_mb=%zu\n", p->rec_mode == 1 ? "recycle" : "trace",
            p->rec_mode == 1 ? p->recycle_path : p->trace_path, p->recycle_min_stage,
            p->recycle_max_eps, p->recycle_flush_every,
            n * cap * (LUM_PROG_OBS_SIZE * 4 + LUM_PROG_NUM_ATNS) >> 20);
    return 0;
}

static void lum_rec_shutdown(LumPool* p) {
    if (!p || !p->rec_sync_init) return;
    if (p->rec_thread_on) {
        pthread_mutex_lock(&p->rec_mu);
        p->rec_stop = 1;
        pthread_cond_broadcast(&p->rec_cv);
        pthread_mutex_unlock(&p->rec_mu);
        pthread_join(p->rec_thread, NULL);
        p->rec_thread_on = 0;
    }
    for (int k = 0; k < p->rec_count; k++) lum_rec_ep_free(p->rec_ring[k]);
    p->rec_count = 0;
    lum_rec_ep_free(p->rec_best);
    p->rec_best = NULL;
    pthread_mutex_destroy(&p->rec_mu);
    pthread_cond_destroy(&p->rec_cv);
    p->rec_sync_init = 0;
}

/* Pre-step: env i is about to act on te_obs[i] with action a. */
static inline void lum_rec_pre(LumPool* p, int i, const int* a) {
    int t = p->rec_len[i];
    if (t == 0) {
        /* rec_start_stage[i] holds the armed snapshot's stage for this episode
         * (0 for a t=0 reset); the live milestones cover any restored state. */
        int start = lum_ge_stage(tr_mt_env_milestones(p->mt, i));
        if (p->rec_start_stage[i] > start) start = p->rec_start_stage[i];
        p->rec_start_stage[i] = start;
        p->rec_slot[i] = tr_mt_env_img_slot(p->mt, i);
    }
    if (t >= p->rec_cap) {
        p->rec_bad[i] = 1;
        return;
    }
    size_t row = (size_t)i * (size_t)p->rec_cap + (size_t)t;
    memcpy(p->rec_obs + row * (size_t)p->te_obs_dim, p->te_obs + (size_t)i * p->te_obs_dim,
           (size_t)p->te_obs_dim * sizeof(float));
    uint8_t* da = p->rec_act + row * LUM_PROG_NUM_ATNS;
    for (int h = 0; h < LUM_PROG_NUM_ATNS; h++) da[h] = (uint8_t)a[h];
    p->rec_len[i] = t + 1;
}

static LumRecEp* lum_rec_copy_ep(const LumPool* p, int i, int frames, uint32_t mm, int end_stage, float ret) {
    LumRecEp* e = (LumRecEp*)calloc(1, sizeof(LumRecEp));
    if (!e) return NULL;
    size_t base = (size_t)i * (size_t)p->rec_cap;
    size_t fr = (size_t)frames;
    e->env_idx = i;
    e->start_stage = p->rec_start_stage[i];
    e->end_stage = end_stage;
    e->frames = frames;
    e->scen_slot = p->rec_slot[i];
    e->milestones = mm;
    e->seed = p->rec_seed[i];
    e->ret = ret;
    size_t od = (size_t)p->te_obs_dim;
    e->obs = (float*)malloc(fr * od * sizeof(float));
    e->act = (uint8_t*)malloc(fr * LUM_PROG_NUM_ATNS);
    if (!e->obs || !e->act) { lum_rec_ep_free(e); return NULL; }
    memcpy(e->obs, p->rec_obs + base * od, fr * od * sizeof(float));
    memcpy(e->act, p->rec_act + base * LUM_PROG_NUM_ATNS, fr * LUM_PROG_NUM_ATNS);
    if (p->rec_mode == 2) {
        e->info = (float*)malloc(fr * LUM_TE_INFO * sizeof(float));
        e->ms = (uint32_t*)malloc(fr * sizeof(uint32_t));
        if (!e->info || !e->ms) { lum_rec_ep_free(e); return NULL; }
        memcpy(e->info, p->rec_info + base * LUM_TE_INFO, fr * LUM_TE_INFO * sizeof(float));
        memcpy(e->ms, p->rec_ms + base, fr * sizeof(uint32_t));
    }
    return e;
}

/* Top-K priority ring: an entry ranks by (t=0 start, end_stage, return), so a
 * fresh t=0 episode (start_stage == 0) outranks every Go-Explore restored
 * snippet (start_stage > 0) and full t=0 bridges survive to distill. The
 * worst is the lowest rank, the oldest (smallest seq) on a full tie. Caller
 * holds rec_mu. */
static int lum_rec_worst(const LumPool* p) {
    int victim = 0;
    for (int k = 1; k < p->rec_count; k++) {
        const LumRecEp* c = p->rec_ring[k];
        const LumRecEp* v = p->rec_ring[victim];
        int c_t0 = c->start_stage == 0;
        int v_t0 = v->start_stage == 0;
        if (c_t0 != v_t0) {
            if (c_t0 < v_t0) victim = k;
        } else if (c->end_stage != v->end_stage) {
            if (c->end_stage < v->end_stage) victim = k;
        } else if (c->ret != v->ret) {
            if (c->ret < v->ret) victim = k;
        } else if (c->seq < v->seq) {
            victim = k;
        }
    }
    return victim;
}

/* 1 when an episode (start_stage, end_stage, ret) strictly outranks ring entry w. */
static inline int lum_rec_beats(int start_stage, int end_stage, float ret, const LumRecEp* w) {
    int a_t0 = start_stage == 0;
    int b_t0 = w->start_stage == 0;
    if (a_t0 != b_t0) return a_t0 > b_t0;
    if (end_stage != w->end_stage) return end_stage > w->end_stage;
    return ret > w->ret;
}

/* Entries in the ring with scen_slot == slot. Caller holds rec_mu. */
static int lum_rec_scen_count(const LumPool* p, int slot) {
    int n = 0;
    for (int k = 0; k < p->rec_count; k++) n += p->rec_ring[k]->scen_slot == slot;
    return n;
}

/* Lowest-ranked entry (lum_rec_worst order) restricted to world only_slot when
 * only_slot >= 0, else to entries whose world holds >= min_cnt ring entries.
 * -1 when none qualifies. Caller holds rec_mu. */
static int lum_rec_worst_where(const LumPool* p, int only_slot, int min_cnt) {
    int victim = -1;
    for (int k = 0; k < p->rec_count; k++) {
        const LumRecEp* c = p->rec_ring[k];
        if (only_slot >= 0 ? c->scen_slot != only_slot : lum_rec_scen_count(p, c->scen_slot) < min_cnt)
            continue;
        if (victim < 0) { victim = k; continue; }
        const LumRecEp* v = p->rec_ring[victim];
        int c_t0 = c->start_stage == 0;
        int v_t0 = v->start_stage == 0;
        if (c_t0 != v_t0) {
            if (c_t0 < v_t0) victim = k;
        } else if (c->end_stage != v->end_stage) {
            if (c->end_stage < v->end_stage) victim = k;
        } else if (c->ret != v->ret) {
            if (c->ret < v->ret) victim = k;
        } else if (c->seq < v->seq) {
            victim = k;
        }
    }
    return victim;
}

#define LUM_REC_REJECT (-1)
#define LUM_REC_APPEND (-2)

/* Where a recycle-eligible episode (start_stage, end_stage, ret, slot) goes:
 * LUM_REC_APPEND (free ring space), a ring index to evict, or LUM_REC_REJECT.
 * With one scenario this is the plain top-K ring. With n_scen > 1 each world
 * holds at most max_per_scen = ceil(recycle_max_eps / n_scen) (>= 2) entries,
 * so one easy world cannot fill the ring:
 *   A. world at quota: only its own worst entry can be replaced (if beaten).
 *   B. ring full, world under quota:
 *      1. evict the worst entry of any over-quota world, else
 *      2. a world with no entries yet evicts the worst entry among worlds with
 *         >= 2 entries (unconditionally for a t=0 candidate, which already
 *         passed recycle_min_stage; a restored snippet must beat it, so it can
 *         never displace a t=0 entry), else
 *      3. the global worst, if beaten.
 * Called both before the episode copy and again under the lock after it.
 * Caller holds rec_mu. */
static int lum_rec_pick_slot(const LumPool* p, int start_stage, int end_stage, float ret, int slot) {
    if (p->n_scen <= 1) {
        if (p->rec_count < p->recycle_max_eps) return LUM_REC_APPEND;
        int w = lum_rec_worst(p);
        return lum_rec_beats(start_stage, end_stage, ret, p->rec_ring[w]) ? w : LUM_REC_REJECT;
    }
    int max_per_scen = (p->recycle_max_eps + p->n_scen - 1) / p->n_scen;
    if (max_per_scen < 2) max_per_scen = 2;
    int scen_cnt = lum_rec_scen_count(p, slot);
    if (scen_cnt >= max_per_scen) {
        int w = lum_rec_worst_where(p, slot, 0);
        return lum_rec_beats(start_stage, end_stage, ret, p->rec_ring[w]) ? w : LUM_REC_REJECT;
    }
    if (p->rec_count < p->recycle_max_eps) return LUM_REC_APPEND;
    int w = lum_rec_worst_where(p, -1, max_per_scen + 1);
    if (w >= 0) return w;
    if (scen_cnt == 0) {
        w = lum_rec_worst_where(p, -1, 2);
        if (w >= 0) {
            if (start_stage == 0) return w;
            return lum_rec_beats(start_stage, end_stage, ret, p->rec_ring[w]) ? w : LUM_REC_REJECT;
        }
    }
    w = lum_rec_worst(p);
    return lum_rec_beats(start_stage, end_stage, ret, p->rec_ring[w]) ? w : LUM_REC_REJECT;
}

static void lum_rec_finish(LumPool* p, int i) {
    int frames = p->rec_len[i];
    const float* info = p->te_info + (size_t)i * LUM_TE_INFO;
    uint32_t mm = (uint32_t)info[1];
    int end_stage = lum_ge_stage(mm);
    if (p->env_mode == 2) {
        /* Boss trace: rank by kill (100) else percent of boss HP removed, then return. */
        mm = 0u;
        end_stage = info[LUM_BOSS_I_KILL] > 0.0f
                        ? 100
                        : (int)(100.0f * (1.0f - lum_clampf(info[LUM_BOSS_I_HP_FRAC], 0.0f, 1.0f)));
        if (end_stage > 99 && info[LUM_BOSS_I_KILL] <= 0.0f) end_stage = 99;
    }
    float ret = (float)(p->ep_ret[i] + (double)info[0]);
    if (p->rec_mode == 1) {
        if (!lum_ge_should_recycle(p->rec_start_stage[i], end_stage, p->recycle_min_stage)) return;
        pthread_mutex_lock(&p->rec_mu);
        p->rec_accepted++;
        if (lum_rec_pick_slot(p, p->rec_start_stage[i], end_stage, ret, p->rec_slot[i]) == LUM_REC_REJECT) {
            pthread_mutex_unlock(&p->rec_mu);
            return; /* full ring (or full world quota) of episodes at least this good */
        }
        pthread_mutex_unlock(&p->rec_mu);
        LumRecEp* e = lum_rec_copy_ep(p, i, frames, mm, end_stage, ret);
        if (!e) return;
        pthread_mutex_lock(&p->rec_mu);
        /* Re-pick: another thread may have changed the ring meanwhile. */
        int victim = lum_rec_pick_slot(p, e->start_stage, end_stage, ret, e->scen_slot);
        if (victim == LUM_REC_REJECT) {
            pthread_mutex_unlock(&p->rec_mu);
            lum_rec_ep_free(e);
            return;
        }
        if (victim >= 0) {
            LumRecEp* old = p->rec_ring[victim];
            if (old->refs > 0) old->evicted = 1;
            else lum_rec_ep_free(old);
            p->rec_ring[victim] = p->rec_ring[--p->rec_count];
        }
        e->seq = ++p->rec_seq;
        p->rec_ring[p->rec_count++] = e;
        if (p->rec_seq - p->rec_flushed_seq >= (uint64_t)p->recycle_flush_every) {
            pthread_cond_signal(&p->rec_cv);
        }
        pthread_mutex_unlock(&p->rec_mu);
        return;
    }
    /* Trace mode: keep the best episode by (end_stage, popcount, return). */
    pthread_mutex_lock(&p->rec_mu);
    LumRecEp* b = p->rec_best;
    int better = !b || end_stage > b->end_stage ||
                 (end_stage == b->end_stage && (lum_popcount32(mm) > lum_popcount32(b->milestones) ||
                  (lum_popcount32(mm) == lum_popcount32(b->milestones) && ret > b->ret)));
    if (better) {
        LumRecEp* e = lum_rec_copy_ep(p, i, frames, mm, end_stage, ret);
        if (e) {
            e->seq = ++p->rec_seq;
            lum_rec_ep_free(p->rec_best);
            p->rec_best = e;
            lum_rec_write_trace(p, e);
        }
    }
    p->rec_accepted++;
    pthread_mutex_unlock(&p->rec_mu);
}

/* Post-step, before the Go-Explore block and lum_eval_env: te_info / te_done /
 * te_err / te_seeds hold this step's outcome and the seed the done step's
 * reset consumed, and ge_start_stage[i] still names the snapshot that reset
 * restored (the Go-Explore block re-arms it for the episode after). */
static inline void lum_rec_post(LumPool* p, int i) {
    int t = p->rec_len[i];
    if (p->rec_mode == 2 && t > 0 && t <= p->rec_cap && !p->rec_bad[i]) {
        size_t row = (size_t)i * (size_t)p->rec_cap + (size_t)(t - 1);
        const float* info = p->te_info + (size_t)i * LUM_TE_INFO;
        memcpy(p->rec_info + row * LUM_TE_INFO, info, LUM_TE_INFO * sizeof(float));
        p->rec_ms[row] = (uint32_t)info[1];
    }
    if (p->te_err[i] != 0) p->rec_bad[i] = 1;
    if (p->te_done[i] != 0) {
        if (!p->rec_bad[i] && t > 0) lum_rec_finish(p, i);
        p->rec_len[i] = 0;
        p->rec_bad[i] = 0;
        p->rec_seed[i] = (int64_t)p->te_seeds[i];
        int next_start = 0;
#ifdef TR_MT_HAS_SNAPSHOT
        if (p->ge && p->ge_start_stage) next_start = p->ge_start_stage[i];
#endif
        p->rec_start_stage[i] = next_start;
    }
}

/* ============================================================================
 * Online DAgger collector (env_mode == 1, eval_mode == 0, dagger_path set)
 *
 * Before every step, the scripted teacher (prog_teacher.h pt_act) labels the
 * 458-float actor obs the student is about to act on. The label is always the
 * clean teacher action; the env executes the student action, or with
 * probability dagger_beta the teacher action. Fresh t=0 episodes (not
 * Go-Explore restores) that end without a step error are appended, in
 * completion order, until dagger_max_eps; dagger_path is rewritten as a
 * complete LBC1 file (same header/layout as prog_record.c and recycle_path)
 * every LUM_DG_FLUSH_EVERY episodes, when the cap is hit, and on close.
 * ============================================================================ */

#define LUM_DG_FLUSH_EVERY 16

static inline float lum_dg_f01(uint64_t* s) {
    return (float)(lum_rng_next(s) >> 40) * (1.0f / 16777216.0f);
}

static int lum_dg_init(LumPool* p, const char* dagger_path, float dagger_beta, int dagger_max_eps,
                       int dagger_wood_target) {
    if (!dagger_path || !dagger_path[0]) return 0;
    /* lum_pool_create already refused eval_mode / env_mode / backend / beta. */
    if (TR_PROG_CRAFT_COUNT + 1 != LUM_PROG_ACT_SIZES[5] || TR_PROG_ACT != LUM_PROG_NUM_ATNS ||
        TR_PROG_OBS != LUM_PROG_OBS_SIZE || p->te_obs_dim != LUM_PROG_OBS_SIZE) {
        fprintf(stderr, "[luminite] FATAL: dagger_path: prog_teacher.h layout (obs %d, heads %d, craft %d) "
                "!= env (obs %d, heads %d, craft %d)\n", (int)TR_PROG_OBS, (int)TR_PROG_ACT,
                (int)TR_PROG_CRAFT_COUNT + 1, p->te_obs_dim, LUM_PROG_NUM_ATNS, LUM_PROG_ACT_SIZES[5]);
        return -1;
    }
    snprintf(p->dagger_path, sizeof(p->dagger_path), "%s", dagger_path);
    p->dagger_beta = dagger_beta;
    p->dagger_max_eps = dagger_max_eps > 0 ? dagger_max_eps : 256;
    p->dagger_wood_target = dagger_wood_target > 0 ? dagger_wood_target : 48;
    p->dg_cap = (p->max_steps > 0 ? p->max_steps : 1000) + 8;
    size_t n = (size_t)p->n_envs, cap = (size_t)p->dg_cap;
    p->dg_tc = (pt_teacher_t*)calloc(n, sizeof(pt_teacher_t));
    p->dg_ticks = (int32_t*)calloc(n, sizeof(int32_t));
    p->dg_t = (int32_t*)calloc(n, sizeof(int32_t));
    p->dg_len = (int32_t*)calloc(n, sizeof(int32_t));
    p->dg_elig = (uint8_t*)calloc(n, 1);
    p->dg_bad = (uint8_t*)calloc(n, 1);
    p->dg_slot = (int32_t*)calloc(n, sizeof(int32_t));
    p->dg_seed = (int64_t*)calloc(n, sizeof(int64_t));
    p->dg_rng = (uint64_t*)calloc(n, sizeof(uint64_t));
    p->dg_obs = (float*)malloc(n * cap * LUM_PROG_OBS_SIZE * sizeof(float));
    p->dg_act = (uint8_t*)malloc(n * cap * LUM_PROG_NUM_ATNS);
    p->dg_eps = (LumRecEp**)calloc((size_t)p->dagger_max_eps, sizeof(LumRecEp*));
    if (!p->dg_tc || !p->dg_ticks || !p->dg_t || !p->dg_len || !p->dg_elig || !p->dg_bad ||
        !p->dg_slot || !p->dg_seed || !p->dg_rng || !p->dg_obs || !p->dg_act || !p->dg_eps) {
        fprintf(stderr, "[luminite] FATAL: dagger alloc failed (%zu MB)\n",
                n * cap * (LUM_PROG_OBS_SIZE * 4 + LUM_PROG_NUM_ATNS) >> 20);
        return -1;
    }
    for (size_t i = 0; i < n; i++) {
        /* Independent of seed_rng so the env's reset seeds are unchanged. */
        p->dg_rng[i] = (p->seed_rng[i] ^ 0xD1B54A32D192ED03ull) * 0x9E3779B97F4A7C15ull + 7;
    }
    pthread_mutex_init(&p->dg_mu, NULL);
    pthread_mutex_init(&p->dg_flush_mu, NULL);
    p->dg_sync_init = 1;
    p->dg_on = 1;
    fprintf(stderr, "[luminite] dagger collector path=%s beta=%.3f max_eps=%d wood_target=%d..%d "
            "flush_every=%d buf_mb=%zu\n", p->dagger_path, (double)p->dagger_beta, p->dagger_max_eps,
            p->dagger_wood_target, p->dagger_wood_target + 12, LUM_DG_FLUSH_EVERY,
            n * cap * (LUM_PROG_OBS_SIZE * 4 + LUM_PROG_NUM_ATNS) >> 20);
    return 0;
}

/* Rewrites dagger_path with every recorded episode (no-op when nothing new). */
static void lum_dg_flush(LumPool* p) {
    if (!p->dg_sync_init) return;
    pthread_mutex_lock(&p->dg_flush_mu);
    pthread_mutex_lock(&p->dg_mu);
    int n = p->dg_count;
    uint64_t drop_err = p->dg_drop_err, drop_restore = p->dg_drop_restore;
    uint64_t t_steps = p->dg_teacher_steps, steps = p->dg_steps;
    pthread_mutex_unlock(&p->dg_mu);
    if (n == 0 || n == p->dg_flushed) {
        pthread_mutex_unlock(&p->dg_flush_mu);
        return;
    }
    /* Entries [0, n) are immutable and live until shutdown: no lock needed. */
    uint64_t frames = 0;
    int rc = lum_rec_write_lbc1(p->dagger_path, p->dg_eps, n, &frames);
    double ms_sum = 0.0;
    int unique_scens = 0;
    for (int k = 0; k < n; k++) {
        ms_sum += (double)lum_popcount32(p->dg_eps[k]->milestones);
        int seen = 0;
        for (int j = 0; j < k && !seen; j++) seen = p->dg_eps[j]->scen_slot == p->dg_eps[k]->scen_slot;
        unique_scens += !seen;
    }
    if (rc == 0) {
        p->dg_flushed = n;
        fprintf(stderr, "[luminite] dagger flush path=%s eps=%d frames=%llu mean_ms=%.3f unique_scens=%d "
                "beta=%.3f teacher_exec_frac=%.4f dropped_err=%llu skipped_restore=%llu\n",
                p->dagger_path, n, (unsigned long long)frames, ms_sum / (double)n, unique_scens,
                (double)p->dagger_beta, steps ? (double)t_steps / (double)steps : 0.0,
                (unsigned long long)drop_err, (unsigned long long)drop_restore);
    }
    pthread_mutex_unlock(&p->dg_flush_mu);
}

static void lum_dg_shutdown(LumPool* p) {
    if (!p || !p->dg_sync_init) return;
    lum_dg_flush(p);
    for (int k = 0; k < p->dg_count; k++) lum_rec_ep_free(p->dg_eps[k]);
    p->dg_count = 0;
    pthread_mutex_destroy(&p->dg_mu);
    pthread_mutex_destroy(&p->dg_flush_mu);
    p->dg_sync_init = 0;
    p->dg_on = 0;
    free(p->dg_tc); free(p->dg_ticks); free(p->dg_t); free(p->dg_len); free(p->dg_elig);
    free(p->dg_bad); free(p->dg_slot); free(p->dg_seed); free(p->dg_rng);
    free(p->dg_obs); free(p->dg_act); free(p->dg_eps);
    p->dg_tc = NULL; p->dg_ticks = NULL; p->dg_t = NULL; p->dg_len = NULL; p->dg_elig = NULL;
    p->dg_bad = NULL; p->dg_slot = NULL; p->dg_seed = NULL; p->dg_rng = NULL;
    p->dg_obs = NULL; p->dg_act = NULL; p->dg_eps = NULL;
}

/* Pre-step for envs [lo, hi): label te_obs[i] with the teacher, buffer
 * (obs, clean label), and with probability dagger_beta overwrite the student
 * action acts[i] with the teacher action. */
static void lum_dg_pre(LumPool* p, int lo, int hi, int* acts) {
    if (!p->dg_on || __atomic_load_n(&p->dg_full, __ATOMIC_ACQUIRE)) return;
    int max_ticks = p->max_steps * p->frame_skip;
    int stall_ticks = p->stall_steps * p->frame_skip;
    uint64_t teacher_steps = 0;
    for (int i = lo; i < hi; i++) {
        pt_teacher_t* tc = &p->dg_tc[i];
        int t = p->dg_t[i];
        const float* info = t == 0 ? tr_mt_env_info(p->mt, i) : p->te_info + (size_t)i * LUM_TE_INFO;
        if (t == 0) {
            /* prog_record.c teacher_reset variants: random walk direction and
             * wood target. pt_reset floors wood_target at 48, so set it after. */
            int dir = (lum_rng_next(&p->dg_rng[i]) & 1u) ? 1 : -1;
            int wood = p->dagger_wood_target + (int)(lum_rng_next(&p->dg_rng[i]) % 13u);
            pt_reset(tc, dir, wood);
            tc->wood_target = wood;
            p->dg_ticks[i] = 0;
            p->dg_len[i] = 0;
            p->dg_bad[i] = 0;
            int elig = 1;
#ifdef TR_MT_HAS_SNAPSHOT
            if (p->ge && p->ge_cur_stage) elig = p->ge_cur_stage[i] == 0;
#endif
            p->dg_elig[i] = (uint8_t)elig;
            p->dg_slot[i] = tr_mt_env_img_slot(p->mt, i);
        }
        const float* obs_i = p->te_obs + (size_t)i * LUM_PROG_OBS_SIZE;
        pt_view_t v;
        v.milestones = (uint32_t)info[1];
        v.cx = info[2] * 16.0f;
        v.cy = info[3] * 16.0f;
        v.ticks = p->dg_ticks[i];
        v.max_ticks = max_ticks;
        v.stall_ticks = stall_ticks;
        int32_t clean[TR_PROG_ACT];
        pt_act(tc, obs_i, &v, clean);
        for (int h = 0; h < LUM_PROG_NUM_ATNS; h++) {
            if (clean[h] < 0) clean[h] = 0;
            if (clean[h] >= LUM_PROG_ACT_SIZES[h]) clean[h] = LUM_PROG_ACT_SIZES[h] - 1;
        }
        if (p->dg_elig[i] && !p->dg_bad[i]) {
            int k = p->dg_len[i];
            if (k < p->dg_cap) {
                size_t row = (size_t)i * (size_t)p->dg_cap + (size_t)k;
                memcpy(p->dg_obs + row * LUM_PROG_OBS_SIZE, obs_i, LUM_PROG_OBS_SIZE * sizeof(float));
                uint8_t* da = p->dg_act + row * LUM_PROG_NUM_ATNS;
                for (int h = 0; h < LUM_PROG_NUM_ATNS; h++) da[h] = (uint8_t)clean[h];
                p->dg_len[i] = k + 1;
            } else {
                p->dg_bad[i] = 1;
            }
        }
        if (p->dagger_beta > 0.0f && lum_dg_f01(&p->dg_rng[i]) < p->dagger_beta) {
            int* a = acts + (size_t)i * p->num_atns;
            for (int h = 0; h < LUM_PROG_NUM_ATNS; h++) a[h] = clean[h];
            teacher_steps++;
        }
        p->dg_t[i] = t + 1;
        p->dg_ticks[i] += p->frame_skip;
    }
    pthread_mutex_lock(&p->dg_mu);
    p->dg_teacher_steps += teacher_steps;
    p->dg_steps += (uint64_t)(hi - lo);
    pthread_mutex_unlock(&p->dg_mu);
}

/* Post-step (same point as lum_rec_post): close out env i's episode on done. */
static void lum_dg_post(LumPool* p, int i) {
    if (!p->dg_on) return;
    if (p->te_err[i] != 0) p->dg_bad[i] = 1;
    if (p->te_done[i] == 0) return;
    int frames = p->dg_len[i];
    int full = __atomic_load_n(&p->dg_full, __ATOMIC_ACQUIRE);
    int keep = !full && p->dg_t[i] > 0 && frames == p->dg_t[i];
    if (!full && p->dg_t[i] > 0) {
        pthread_mutex_lock(&p->dg_mu);
        if (!p->dg_elig[i]) { p->dg_drop_restore++; keep = 0; }
        else if (p->dg_bad[i]) { p->dg_drop_err++; keep = 0; }
        pthread_mutex_unlock(&p->dg_mu);
    }
    LumRecEp* e = NULL;
    if (keep && frames > 0) {
        const float* info = p->te_info + (size_t)i * LUM_TE_INFO;
        uint32_t mm = (uint32_t)info[1];
        e = (LumRecEp*)calloc(1, sizeof(LumRecEp));
        if (e) {
            size_t base = (size_t)i * (size_t)p->dg_cap, fr = (size_t)frames;
            e->env_idx = i;
            e->start_stage = 0;
            e->end_stage = lum_ge_stage(mm);
            e->frames = frames;
            e->scen_slot = p->dg_slot[i];
            e->milestones = mm;
            e->seed = p->dg_seed[i];
            e->ret = (float)(p->ep_ret[i] + (double)info[0]);
            e->obs = (float*)malloc(fr * LUM_PROG_OBS_SIZE * sizeof(float));
            e->act = (uint8_t*)malloc(fr * LUM_PROG_NUM_ATNS);
            if (!e->obs || !e->act) {
                lum_rec_ep_free(e);
                e = NULL;
            } else {
                memcpy(e->obs, p->dg_obs + base * LUM_PROG_OBS_SIZE, fr * LUM_PROG_OBS_SIZE * sizeof(float));
                memcpy(e->act, p->dg_act + base * LUM_PROG_NUM_ATNS, fr * LUM_PROG_NUM_ATNS);
            }
        }
    }
    /* The done step's immediate reset consumed te_seeds[i] for the next episode. */
    p->dg_seed[i] = (int64_t)p->te_seeds[i];
    p->dg_t[i] = 0;
    p->dg_len[i] = 0;
    p->dg_bad[i] = 0;
    if (!e) return;
    int n = 0, now_full = 0;
    pthread_mutex_lock(&p->dg_mu);
    if (p->dg_count < p->dagger_max_eps) {
        e->seq = (uint64_t)(p->dg_count + 1);
        p->dg_eps[p->dg_count++] = e;
        n = p->dg_count;
        if (n >= p->dagger_max_eps && !p->dg_full) {
            __atomic_store_n(&p->dg_full, 1, __ATOMIC_RELEASE);
            now_full = 1;
        }
        e = NULL;
    }
    pthread_mutex_unlock(&p->dg_mu);
    if (e) {
        lum_rec_ep_free(e);
        return;
    }
    if (now_full) {
        fprintf(stderr, "[luminite] dagger collection complete: %d episodes, envs now run the "
                "student policy only\n", n);
    }
    if (now_full || n % LUM_DG_FLUSH_EVERY == 0) lum_dg_flush(p);
}

/* Optional pool settings beyond the positional lum_pool_create arguments
 * (NULL = all defaults: skip_light 0, recorder off). */
typedef struct {
    int skip_light;            /* 1 = skip lighting (needs TR_MT_HAS_SKIP_LIGHT, eval_mode 0) */
    const char* recycle_path;  /* "" = off; LBC1 advance-only recycler output (training) */
    int recycle_min_stage;     /* default 2 */
    int recycle_max_eps;       /* default 256 */
    int recycle_flush_every;   /* default 8 ring inserts per LBC1 rewrite */
    const char* trace_path;    /* "" = off; LTR1 best-episode trace (eval) */
    int boss_type;             /* env_mode 2: boss NPC type, default 50 (King Slime) */
    int boss_hp_pct;           /* env_mode 2: starting boss HP percent, default 100 */
    int zero_obs;              /* eval only: 1 = zero every observation row (blind-policy sanity) */
    int stall_steps;           /* env_mode 1: end after this many steps without a new milestone
                                  (0 = off, fixed max_steps); eval_mode 1 allows it */
    /* Online DAgger collector (env_mode 1, training only; zero-init = off) */
    const char* dagger_path;   /* NULL / "" = off; LBC1 output of student-visited states */
    float dagger_beta;         /* P(execute teacher action) per step, default 0 = pure student */
    int dagger_max_eps;        /* episodes to record, <= 0 -> 256 */
    int dagger_wood_target;    /* teacher wood target base, randomized in [w, w+12]; <= 0 -> 48 */
} LumExtraCfg;

static LumPool* lum_pool_create(int n_envs, int n_groups, int frame_skip, int max_steps,
                                 int client_mode, int tile_updates, int arena, int spin_us,
                                 int lock_slot0, const char* tick_env, const char* scenario,
                                 uint64_t seed, int sim_backend, int n_threads, int passthrough,
                                 const char* scenarios_file, int eval_mode, int critic_obs_size,
                                 int liquid_radius, int skip_dust, int skip_dirty, int env_mode,
                                 float goexplore_p, float goexplore_decay,
                                 int goexplore_max_cells, int goexplore_max_ram_mb,
                                 const LumExtraCfg* xc) {
    LumExtraCfg xdef = {0, "", 2, 256, 8, "", 50, 100, 0, 0, "", 0.0f, 0, 0};
    if (!xc) xc = &xdef;
    int skip_light = xc->skip_light ? 1 : 0;
    int boss_type = xc->boss_type > 0 ? xc->boss_type : 50;
    int boss_hp_pct = xc->boss_hp_pct > 0 ? xc->boss_hp_pct : 100;
    if (n_envs < 1 || n_groups < 1 || n_groups > n_envs || n_groups > LUM_MAX_GROUPS) {
        fprintf(stderr, "[luminite] bad n_envs=%d n_groups=%d\n", n_envs, n_groups);
        return NULL;
    }
    if (env_mode != 0 && env_mode != 1 && env_mode != 2) {
        fprintf(stderr, "[luminite] bad env_mode=%d (must be 0, 1 or 2)\n", env_mode);
        return NULL;
    }
    if (env_mode != 0 && !sim_backend) {
        fprintf(stderr, "[luminite] FATAL: env_mode=%d requires sim_backend=1 (libhellstone_env.so)\n",
                env_mode);
        return NULL;
    }
    if (env_mode == 2) {
#ifndef TR_MT_HAS_BOSS
        fprintf(stderr, "[luminite] FATAL: env_mode=2 (boss) but libhellstone_env.so mt_env.h lacks "
                "TR_MT_HAS_BOSS\n");
        return NULL;
#endif
        if (eval_mode && boss_hp_pct != 100) {
            fprintf(stderr, "[luminite] FATAL: eval_mode != 0 requires boss_hp_pct=100 (got %d)\n",
                    boss_hp_pct);
            return NULL;
        }
        if (boss_hp_pct < 1 || boss_hp_pct > 100) {
            fprintf(stderr, "[luminite] FATAL: boss_hp_pct=%d out of [1, 100]\n", boss_hp_pct);
            return NULL;
        }
        if (goexplore_p > 0.0f) {
            fprintf(stderr, "[luminite] FATAL: goexplore_p > 0 is progression-only (env_mode=2)\n");
            return NULL;
        }
    }
    if (eval_mode && (liquid_radius || skip_dust || skip_dirty || skip_light)) {
        fprintf(stderr, "[luminite] FATAL: eval_mode != 0 forbids fast-path flags "
                "(liquid_radius=%d, skip_dust=%d, skip_dirty=%d, skip_light=%d)\n",
                liquid_radius, skip_dust, skip_dirty, skip_light);
        return NULL;
    }
    if (eval_mode != 0 && goexplore_p > 0.0f) {
        fprintf(stderr, "[luminite] FATAL: eval_mode != 0 forbids goexplore_p > 0 (goexplore_p=%.4f)\n",
                goexplore_p);
        return NULL;
    }
    if (xc->zero_obs && !eval_mode) {
        fprintf(stderr, "[luminite] FATAL: zero_obs=1 is an eval-only sanity check (eval_mode=0)\n");
        return NULL;
    }
    if (xc->dagger_path && xc->dagger_path[0]) {
        if (eval_mode != 0) {
            fprintf(stderr, "[luminite] FATAL: eval_mode != 0 forbids dagger_path (training-only DAgger collector)\n");
            return NULL;
        }
        if (env_mode != 1 || !sim_backend || passthrough) {
            fprintf(stderr, "[luminite] FATAL: dagger_path needs env_mode=1, sim_backend=1, passthrough_reset=0 "
                    "(env_mode=%d sim_backend=%d passthrough_reset=%d)\n", env_mode, sim_backend, passthrough);
            return NULL;
        }
        if (!(xc->dagger_beta >= 0.0f && xc->dagger_beta <= 1.0f)) {
            fprintf(stderr, "[luminite] FATAL: dagger_beta=%.4f must be in [0, 1]\n", (double)xc->dagger_beta);
            return NULL;
        }
    }
    LumPool* p = (LumPool*)calloc(1, sizeof(LumPool));
    p->n_envs = n_envs;
    p->n_groups = n_groups;
    p->frame_skip = frame_skip;
    p->max_steps = max_steps;
    p->client_mode = client_mode;
    p->tile_updates = tile_updates;
    p->arena = arena;
    p->spin_us = spin_us;
    p->lock_slot0 = lock_slot0;
    p->cell_tiles = 8;
    p->timeout_ms = 60000;
    p->pid = -1;
    p->stdout_fd = -1;
    snprintf(p->tick_env, sizeof(p->tick_env), "%s", tick_env && tick_env[0] ? tick_env : LUM_TICK_ENV);
    snprintf(p->scenario, sizeof(p->scenario), "%s", scenario && scenario[0] ? scenario : LUM_SCENARIO);
    static int pool_seq = 0;
    snprintf(p->shm_path, sizeof(p->shm_path), "/dev/shm/puf6-lum-%d-%d", (int)getpid(),
             __atomic_fetch_add(&pool_seq, 1, __ATOMIC_RELAXED));
    /* hunt_v5 defaults */
    p->r_dealt = 0.1f; p->r_kill = 1.0f; p->r_taken = 0.05f; p->r_dead = 2.0f;
    p->r_approach = 0.1f; p->r_err = 1.0f; p->r_hit = 0.3f;
    p->r_gel = 0.0f; p->r_coins = 0.0f; p->r_cell = 0.0f;

    size_t n = (size_t)n_envs;
    p->prev_info  = (float*)calloc(n * LUM_TE_INFO, sizeof(float));
    p->pending    = (uint8_t*)calloc(n, 1);
    p->seed_rng   = (uint64_t*)calloc(n, sizeof(uint64_t));
    p->bits       = (uint8_t*)calloc(n * LUM_NOV_BYTES, 1);
    p->counts     = (int32_t*)calloc(LUM_NOV_BITS, sizeof(int32_t));
    p->ep_ret     = (double*)calloc(n, sizeof(double));
    p->ep_nov     = (double*)calloc(n, sizeof(double));
    p->ep_len     = (int32_t*)calloc(n, sizeof(int32_t));
    p->ep_kills   = (float*)calloc(n, sizeof(float));
    p->ep_dealt   = (float*)calloc(n, sizeof(float));
    p->ep_hits    = (float*)calloc(n, sizeof(float));
    p->ep_taken   = (float*)calloc(n, sizeof(float));
    p->ep_cells   = (int32_t*)calloc(n, sizeof(int32_t));
    p->ep_max_milestones = (float*)calloc(n, sizeof(float));
    p->last_valid = (uint8_t*)calloc(n, 1);
    p->last_done  = (uint8_t*)calloc(n, 1);
    p->last_term  = (uint8_t*)calloc(n, 1);
    for (size_t i = 0; i < n; i++) {
        p->seed_rng[i] = seed * 0x2545F4914F6CDD1Dull + (uint64_t)i * 0x9E3779B97F4A7C15ull + 1;
    }
    p->sim_backend = sim_backend ? 1 : 0;
    p->n_threads = n_threads;
    p->passthrough = passthrough ? 1 : 0;
    p->immediate = p->sim_backend && !p->passthrough;
    p->eval_mode = eval_mode ? 1 : 0;
    p->liquid_radius = liquid_radius;
    p->skip_dust = skip_dust ? 1 : 0;
    p->skip_dirty = skip_dirty ? 1 : 0;
    p->skip_light = skip_light;
    p->critic_obs_size = critic_obs_size > 0 ? critic_obs_size : 0;
    p->env_mode = env_mode;
    p->boss_type = boss_type;
    p->boss_hp_pct = boss_hp_pct;
    p->zero_obs = xc->zero_obs ? 1 : 0;
    p->te_obs_dim = env_mode == 1 ? LUM_PROG_OBS_SIZE : env_mode == 2 ? LUM_BOSS_OBS_SIZE : LUM_TE_OBS;
    p->actor_obs_size = env_mode == 1 ? LUM_PROG_OBS_SIZE : env_mode == 2 ? LUM_BOSS_OBS_SIZE : LUM_OBS_SIZE;
    p->stall_steps = xc->stall_steps > 0 ? xc->stall_steps : 0;
    p->num_atns = (env_mode == 2) ? LUM_BOSS_NUM_ATNS : (env_mode == 1) ? LUM_PROG_NUM_ATNS : LUM_NUM_ATNS;
    p->goexplore_p = goexplore_p;
    p->goexplore_decay = goexplore_decay > 0.0f ? goexplore_decay : 0.65f;
    p->goexplore_max_cells = goexplore_max_cells > 0 ? goexplore_max_cells : 256;
    p->goexplore_max_ram_mb = goexplore_max_ram_mb > 0 ? goexplore_max_ram_mb : 2048;
    if (scenarios_file && scenarios_file[0]) {
        snprintf(p->scenarios_file, sizeof(p->scenarios_file), "%s", scenarios_file);
    }
    {
        int g_prev = -1;
        for (int i = 0; i < n_envs; i++) {
            int g = lum_group_of(p, i);
            if (g != g_prev) { p->group_start[g] = i; g_prev = g; }
        }
        p->group_start[n_groups] = n_envs;
    }

    if (p->sim_backend) {
        /* In-process: the te_* arrays live in one host buffer with
         * tick_env's layout, so reward, featurize and seeding are shared. */
        p->shm_path[0] = 0;
        size_t critic_bytes = lum_prog_layout(p) ? n * LUM_PROG_CRITIC_OBS_SIZE * sizeof(float) : 0;
        size_t bytes = n * LUM_TE_ACT * 4 + n * 4 + n * (size_t)p->te_obs_dim * 4 + critic_bytes
                     + n * LUM_TE_INFO * 4 + n * 4 * 3;
        p->mt_buf = (uint8_t*)calloc(1, bytes);
        uint8_t* q = p->mt_buf;
        p->te_actions = (int32_t*)q; q += n * LUM_TE_ACT * 4;
        p->te_seeds   = (int32_t*)q; q += n * 4;
        p->te_obs     = (float*)q;   q += n * (size_t)p->te_obs_dim * 4;
        if (lum_prog_layout(p)) {
            p->te_critic_obs = (float*)q; q += n * LUM_PROG_CRITIC_OBS_SIZE * 4;
        }
        p->te_info    = (float*)q;   q += n * LUM_TE_INFO * 4;
        p->te_done    = (int32_t*)q; q += n * 4;
        p->te_err     = (int32_t*)q; q += n * 4;
        p->te_steps   = (int32_t*)q;
        tr_mt_cfg_t mc;
        tr_mt_cfg_default(&mc);
        char scen_bufs[TR_MT_MAX_SCENARIOS][1024];
        const char* scen_ptrs[TR_MT_MAX_SCENARIOS];
        if (p->scenarios_file[0]) {
            int n_scen = lum_load_scenarios(p->scenarios_file, scen_bufs, scen_ptrs);
            if (n_scen <= 0) {
                free(p->mt_buf);
                lum_pool_free_arrays(p);
                free(p);
                return NULL;
            }
            mc.scenarios = scen_ptrs;
            mc.n_scenarios = n_scen;
        } else {
            scen_ptrs[0] = p->scenario;
            mc.scenarios = scen_ptrs;
            mc.n_scenarios = 1;
        }
        mc.eval_mode = p->eval_mode;
        mc.env_mode = (p->env_mode == 1) ? TR_MT_MODE_PROGRESSION : TR_MT_MODE_COMBAT;
#ifdef TR_MT_HAS_BOSS
        if (p->env_mode == 2) mc.env_mode = TR_MT_MODE_BOSS;
        mc.boss_type = p->boss_type;
        mc.boss_hp_pct = p->eval_mode ? 100 : p->boss_hp_pct;
#endif
        mc.n_envs = n_envs;
        mc.n_groups = n_groups;
        mc.n_threads = n_threads;
        mc.frame_skip = frame_skip;
        mc.max_steps = max_steps;
        /* Episode-end rule only (no sim fast path): eval_mode 1 allows it. */
        mc.stall_steps = p->env_mode == 1 ? p->stall_steps : 0;
        mc.client = client_mode;
        mc.tile_updates = tile_updates;
        mc.arena = arena;
        mc.player_full = 1;
        mc.seed = 0; /* first episodes keep the image RNG, as tick_env's do */
        mc.passthrough_reset = p->passthrough;
        mc.spin_us = spin_us; /* worker / caller spin before a futex sleep */
#ifdef TR_MT_HAS_FASTPATH
        mc.liquid_radius = p->liquid_radius;
        mc.skip_dust = p->skip_dust;
        mc.skip_dirty = p->skip_dirty;
#else
        if (p->liquid_radius || p->skip_dust || p->skip_dirty) {
            fprintf(stderr, "luminite: libhellstone_env.so built without TR_MT_HAS_FASTPATH\n");
            free(p->mt_buf);
            lum_pool_free_arrays(p);
            free(p);
            return NULL;
        }
#endif
#ifdef TR_MT_HAS_SKIP_LIGHT
        mc.skip_light = p->skip_light;
#else
        if (p->skip_light) {
            fprintf(stderr, "[luminite] FATAL: skip_light=1 but libhellstone_env.so mt_env.h lacks "
                    "TR_MT_HAS_SKIP_LIGHT\n");
            free(p->mt_buf);
            lum_pool_free_arrays(p);
            free(p);
            return NULL;
        }
#endif
        p->mt = tr_mt_create(&mc);
        if (!p->mt) {
            fprintf(stderr, "[luminite] tr_mt_create failed: %s\n", tr_mt_last_error());
            free(p->mt_buf);
            lum_pool_free_arrays(p);
            free(p);
            return NULL;
        }
        if (lum_prog_layout(p) && (tr_mt_obs_dim(p->mt) != p->te_obs_dim ||
                                   tr_mt_critic_dim(p->mt) != LUM_PROG_CRITIC_OBS_SIZE)) {
            fprintf(stderr, "[luminite] FATAL: env_mode %d pool obs/critic dims %d/%d != %d/%d\n",
                    p->env_mode, tr_mt_obs_dim(p->mt), tr_mt_critic_dim(p->mt),
                    p->te_obs_dim, LUM_PROG_CRITIC_OBS_SIZE);
            lum_pool_close(p);
            free(p);
            return NULL;
        }
        /* Immediate reset consumes env i's next seed in the done step itself:
         * draw it ahead (the k-th reset of env i still gets the k-th draw). */
        if (p->immediate) {
            for (int i = 0; i < n_envs; i++) {
                uint64_t r = lum_rng_next(&p->seed_rng[i]);
                p->te_seeds[i] = (int32_t)(1 + (r % 2147483646ull));
            }
        }
#ifdef TR_MT_HAS_SNAPSHOT
        if (p->env_mode == 1 && p->goexplore_p > 0.0f && p->eval_mode == 0) {
            lum_ge_cfg_t gcfg = lum_ge_cfg_default();
            gcfg.p_archive = p->goexplore_p;
            gcfg.decay = p->goexplore_decay;
            gcfg.max_cells = p->goexplore_max_cells;
            gcfg.max_ram_bytes = (size_t)p->goexplore_max_ram_mb * 1024ULL * 1024ULL;
            gcfg.rng_seed = seed ? seed : 1ULL;
            pthread_mutex_init(&p->ge_mu, NULL);
            p->ge_mu_init = 1;
            p->ge = lum_ge_create(&gcfg, lum_ge_cap_cb, lum_ge_free_cb, p);
            if (!p->ge) {
                fprintf(stderr, "[luminite] FATAL: lum_ge_create failed\n");
                lum_pool_close(p);
                free(p);
                return NULL;
            }
            p->ge_best_tier = (int*)calloc(n, sizeof(int));
            p->ge_start_stage = (int*)calloc(n, sizeof(int));
            p->ge_seen_ms = (uint32_t*)calloc(n, sizeof(uint32_t));
            p->ge_cur_stage = (int*)calloc(n, sizeof(int));
            p->ge_ended_stage = (int*)calloc(n, sizeof(int));
        }
#endif
        if (lum_rec_init(p, xc->recycle_path, xc->recycle_min_stage, xc->recycle_max_eps,
                         xc->recycle_flush_every, xc->trace_path, scen_bufs,
                         p->scenarios_file[0] ? mc.n_scenarios : 0) != 0) {
            lum_pool_close(p);
            free(p);
            return NULL;
        }
        if (lum_dg_init(p, xc->dagger_path, xc->dagger_beta, xc->dagger_max_eps, xc->dagger_wood_target) != 0) {
            lum_pool_close(p);
            free(p);
            return NULL;
        }
        lum_register_pool(p);
        return p;
    }

    if (xc->skip_light || (xc->recycle_path && xc->recycle_path[0]) || (xc->trace_path && xc->trace_path[0])) {
        fprintf(stderr, "[luminite] FATAL: skip_light / recycle_path / trace_path require sim_backend=1\n");
        lum_pool_free_arrays(p);
        free(p);
        return NULL;
    }

    if (p->liquid_radius || p->skip_dust || p->skip_dirty) {
        fprintf(stderr, "[luminite] FATAL: fast-path flags require sim_backend=1 "
                "(liquid_radius=%d, skip_dust=%d, skip_dirty=%d)\n",
                p->liquid_radius, p->skip_dust, p->skip_dirty);
        lum_pool_free_arrays(p);
        free(p);
        return NULL;
    }

    unlink(p->shm_path);
    char args_buf[16][1100];
    char* argv[40];
    int ac = 0;
#define LUM_ARG(...) do { snprintf(args_buf[ac], sizeof(args_buf[ac]), __VA_ARGS__); } while (0)
    const char* keys[] = {"--shm", "--envs", "--groups", "--frame-skip", "--max-steps",
                          "--input", "--client", "--tile-updates", "--arena"};
    int nk = 0;
    argv[nk++] = p->tick_env;
    LUM_ARG("%s", p->shm_path); argv[nk++] = (char*)keys[0]; argv[nk++] = args_buf[ac++];
    LUM_ARG("%d", n_envs);      argv[nk++] = (char*)keys[1]; argv[nk++] = args_buf[ac++];
    LUM_ARG("%d", n_groups);    argv[nk++] = (char*)keys[2]; argv[nk++] = args_buf[ac++];
    LUM_ARG("%d", frame_skip);  argv[nk++] = (char*)keys[3]; argv[nk++] = args_buf[ac++];
    LUM_ARG("%d", max_steps);   argv[nk++] = (char*)keys[4]; argv[nk++] = args_buf[ac++];
    LUM_ARG("%s", p->scenario); argv[nk++] = (char*)keys[5]; argv[nk++] = args_buf[ac++];
    LUM_ARG("%d", client_mode); argv[nk++] = (char*)keys[6]; argv[nk++] = args_buf[ac++];
    LUM_ARG("%d", tile_updates);argv[nk++] = (char*)keys[7]; argv[nk++] = args_buf[ac++];
    LUM_ARG("%d", arena);       argv[nk++] = (char*)keys[8]; argv[nk++] = args_buf[ac++];
    argv[nk] = NULL;
#undef LUM_ARG

    char logp[300];
    snprintf(logp, sizeof(logp), "%s.log", p->shm_path);
    int pipefd[2];
    if (pipe(pipefd) != 0) { lum_pool_free_arrays(p); free(p); return NULL; }
    pid_t parent = getpid();
    pid_t pid = fork();
    if (pid < 0) { lum_pool_free_arrays(p); free(p); return NULL; }
    if (pid == 0) {
        setpgid(0, 0);
        prctl(PR_SET_PDEATHSIG, SIGKILL);
        if (getppid() != parent) _exit(1);
        dup2(pipefd[1], STDOUT_FILENO);
        close(pipefd[0]);
        close(pipefd[1]);
        int lfd = open(logp, O_WRONLY | O_CREAT | O_TRUNC, 0644);
        if (lfd >= 0) { dup2(lfd, STDERR_FILENO); close(lfd); }
        execv(p->tick_env, argv);
        _exit(127);
    }
    setpgid(pid, pid);
    close(pipefd[1]);
    p->pid = pid;
    p->stdout_fd = pipefd[0];
    lum_register_pool(p);

    if (lum_read_ready(p, p->timeout_ms) != 0) {
        fprintf(stderr, "[luminite] tick_env failed to report READY (see %s)\n", logp);
        lum_pool_close(p);
        free(p);
        return NULL;
    }
    int fd = open(p->shm_path, O_RDWR);
    struct stat st;
    if (fd < 0 || fstat(fd, &st) != 0) {
        fprintf(stderr, "[luminite] open %s: %s\n", p->shm_path, strerror(errno));
        if (fd >= 0) close(fd);
        lum_pool_close(p); free(p); return NULL;
    }
    p->map_bytes = (size_t)st.st_size;
    p->base = (uint8_t*)mmap(NULL, p->map_bytes, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    close(fd);
    if (p->base == MAP_FAILED) { p->base = NULL; lum_pool_close(p); free(p); return NULL; }
    p->hdr = (LumTeHeader*)p->base;
    LumTeHeader* h = p->hdr;
    if (__atomic_load_n(&h->magic, __ATOMIC_ACQUIRE) != LUM_TE_MAGIC || h->version != LUM_TE_VERSION ||
        h->n_envs != n_envs || h->obs_dim != LUM_TE_OBS || h->info_dim != LUM_TE_INFO ||
        h->act_dim != LUM_TE_ACT || h->n_groups != n_groups) {
        fprintf(stderr, "[luminite] tick_env header mismatch (magic=%x version=%d envs=%d obs=%d groups=%d)\n",
                h->magic, h->version, h->n_envs, h->obs_dim, h->n_groups);
        lum_pool_close(p); free(p); return NULL;
    }
    p->te_actions = (int32_t*)(p->base + h->off_actions);
    p->te_seeds   = (int32_t*)(p->base + h->off_seeds);
    p->te_obs     = (float*)(p->base + h->off_obs);
    p->te_info    = (float*)(p->base + h->off_info);
    p->te_done    = (int32_t*)(p->base + h->off_done);
    p->te_err     = (int32_t*)(p->base + h->off_err);
    p->te_steps   = (int32_t*)(p->base + h->off_steps);
    for (int g = 0; g < n_groups; g++) {
        p->sync[g] = (LumTeSync*)(p->base + h->off_sync + (int64_t)g * LUM_TE_SYNC);
    }
    int g_prev = -1;
    for (int i = 0; i < n_envs; i++) {
        int g = lum_group_of(p, i);
        if (g != g_prev) { p->group_start[g] = i; g_prev = g; }
    }
    p->group_start[n_groups] = n_envs;
    return p;
}

/* Wait until group g has reported generation gen. Returns 0, or -1 if tick_env died. */
static int lum_wait_group(LumPool* p, int g) {
    LumTeSync* s = p->sync[g];
    uint32_t want = __atomic_load_n(&s->gen, __ATOMIC_ACQUIRE);
    if (__atomic_load_n(&s->fin, __ATOMIC_ACQUIRE) == want) return 0;
    if (p->spin_us > 0) {
        uint64_t until = lum_now_ns() + (uint64_t)p->spin_us * 1000ull;
        while (lum_now_ns() < until) {
            if (__atomic_load_n(&s->fin, __ATOMIC_ACQUIRE) == want) return 0;
            __builtin_ia32_pause();
        }
    }
    uint64_t t0 = lum_now_ns();
    for (;;) {
        uint32_t f = __atomic_load_n(&s->fin, __ATOMIC_ACQUIRE);
        if (f == want) return 0;
        struct timespec ts = {0, 200000000};
        lum_futex(&s->fin, FUTEX_WAIT, f, &ts);
        if (__atomic_load_n(&s->fin, __ATOMIC_ACQUIRE) == want) return 0;
        int st;
        if (p->pid > 0 && waitpid(p->pid, &st, WNOHANG) == p->pid) {
            fprintf(stderr, "[luminite] tick_env exited during step (group %d)\n", g);
            p->pid = -1;
            return -1;
        }
        if (lum_now_ns() - t0 > (uint64_t)p->timeout_ms * 1000000ull) {
            fprintf(stderr, "[luminite] group %d step timed out\n", g);
            __atomic_fetch_add(&p->hung, 1, __ATOMIC_RELAXED);
            return -1;
        }
    }
}

/* Featurize every env (after spawn or as a no-op re-reset) and seed prev_info. */
static void lum_pool_reset_all(LumPool* p, float* obs_all) {
    if (p->sim_backend) {
        /* Fresh episodes for any env that has stepped (none right after create). */
        if (tr_mt_reset_all_ex(p->mt, p->te_obs, p->te_critic_obs, p->te_info) != 0) {
            fprintf(stderr, "[luminite] FATAL: tr_mt_reset_all_ex failed: %s\n", tr_mt_last_error());
            exit(1);
        }
        for (int i = 0; i < p->n_envs; i++) {
            p->te_done[i] = 0;
            p->te_err[i] = 0;
            p->te_steps[i] = 0;
            memset(p->bits + (size_t)i * LUM_NOV_BYTES, 0, LUM_NOV_BYTES);
            p->ep_ret[i] = 0.0; p->ep_nov[i] = 0.0; p->ep_len[i] = 0; p->ep_cells[i] = 0;
            p->ep_kills[i] = 0.0f; p->ep_dealt[i] = 0.0f; p->ep_hits[i] = 0.0f; p->ep_taken[i] = 0.0f;
        }
#ifdef TR_MT_HAS_SNAPSHOT
        if (p->ge) {
            for (int i = 0; i < p->n_envs; i++) {
                p->ge_best_tier[i] = 0;
                /* Fresh t=0 episodes everywhere (armed snapshots apply from the next reset). */
                p->ge_seen_ms[i] = 0u;
                p->ge_cur_stage[i] = 0;
                p->ge_ended_stage[i] = 0;
                int start_stage = 0;
                pthread_mutex_lock(&p->ge_mu);
                void* snap = lum_ge_sample(p->ge, NULL, &start_stage);
                pthread_mutex_unlock(&p->ge_mu);
                p->ge_start_stage[i] = start_stage;
                tr_mt_snapshot_arm(p->mt, i, (tr_mt_snap_t*)snap);
            }
        }
#endif
        if (p->dg_on) {
            /* Fresh t=0 episodes everywhere: drop partial buffers, reset teachers next step. */
            for (int i = 0; i < p->n_envs; i++) {
                p->dg_t[i] = 0;
                p->dg_len[i] = 0;
                p->dg_bad[i] = 0;
                p->dg_seed[i] = 0;
            }
        }
        if (p->rec_mode) {
            /* Fresh t=0 episodes everywhere; the armed snapshots apply from the next reset. */
            for (int i = 0; i < p->n_envs; i++) {
                p->rec_len[i] = 0;
                p->rec_bad[i] = 0;
                p->rec_start_stage[i] = 0;
                p->rec_seed[i] = 0;
            }
        }
    }
    for (int g = 0; g < p->n_groups && !p->sim_backend; g++) {
        if (lum_wait_group(p, g) != 0) {
            fprintf(stderr, "[luminite] FATAL: initial observation wait failed\n");
            exit(1);
        }
    }
    int obs_stride = p->actor_obs_size + p->critic_obs_size;
    for (int i = 0; i < p->n_envs; i++) {
        memcpy(p->prev_info + (size_t)i * LUM_TE_INFO, p->te_info + (size_t)i * LUM_TE_INFO,
               LUM_TE_INFO * sizeof(float));
        p->pending[i] = (uint8_t)(p->te_done[i] != 0);
        if (obs_all) lum_featurize(p, i, p->te_obs + (size_t)i * p->te_obs_dim, NULL, obs_all + (size_t)i * obs_stride);
    }
}

/* Write one env's actions (already decoded) into tick_env's action slot. */
static inline void lum_write_action(LumPool* p, int i, const int* a) {
    int32_t* dst = p->te_actions + (size_t)i * LUM_TE_ACT;
    if (lum_prog_layout(p)) {
        for (int h = 0; h < LUM_PROG_NUM_ATNS; h++) dst[h] = a[h];
        return;
    }
    dst[0] = a[0];
    dst[1] = a[1];
    dst[2] = a[2];
    dst[3] = a[3];
    dst[4] = p->lock_slot0 ? 0 : a[4];
    dst[5] = 0;
}

static inline void lum_decode_action(const LumPool* p, const float* src, int* a) {
    int n_heads = p->num_atns;
    const int* sizes = lum_act_sizes(p);
    for (int h = 0; h < n_heads; h++) {
        int v = (int)src[h];
        if (v < 0) v = 0;
        if (v >= sizes[h]) v = sizes[h] - 1;
        a[h] = v;
    }
}

/* Kick groups [g0, g1): seeds for pending envs, pending count, gen++, wake. */
static void lum_kick_groups(LumPool* p, int g0, int g1) {
    for (int g = g0; g < g1; g++) {
        for (int i = p->group_start[g]; i < p->group_start[g + 1]; i++) {
            if (p->te_done[i]) {
                uint64_t r = lum_rng_next(&p->seed_rng[i]);
                p->te_seeds[i] = (int32_t)(1 + (r % 2147483646ull));
            }
        }
        LumTeSync* s = p->sync[g];
        __atomic_store_n(&s->pending, p->group_start[g + 1] - p->group_start[g], __ATOMIC_RELEASE);
        __atomic_add_fetch(&s->gen, 1, __ATOMIC_ACQ_REL);
        lum_futex(&s->gen, FUTEX_WAKE, 0x7fffffff, NULL);
    }
}

/* Env i's last observation starts an episode (prev-action one-hot zero):
 * the pass-through step, or an immediate-reset done step. */
static inline int lum_obs_fresh(const LumPool* p, int i) {
    return p->immediate ? p->last_done[i] : !p->last_valid[i];
}

/* Reward, terminal, novelty, logging and featurization for env i after a step. */
static inline void lum_eval_env(LumPool* p, Luminite* envs, int i, const int* a,
                                float* obs_out, float* rew_out, float* term_out) {
    const float* info = p->te_info + (size_t)i * LUM_TE_INFO;
    float* prev = p->prev_info + (size_t)i * LUM_TE_INFO;
    int valid = !p->pending[i];
    int done = p->te_done[i] != 0;
    float rew = 0.0f;
    int term = 0;
    if (valid) {
        if (lum_prog_layout(p)) {
            rew = info[0];
            term = info[6] > 0.0f;
            p->ep_ret[i] += (double)rew;
            p->ep_len[i] += 1;
            if (done && envs && p->env_mode == 2) {
                Log* lg = &envs[i].log;
                lg->perf += info[LUM_BOSS_I_KILL] > 0.0f ? 1.0f : 0.0f;
                lg->score += (float)p->ep_ret[i];
                lg->episode_return += (float)p->ep_ret[i];
                lg->episode_length += (float)p->ep_len[i];
                lg->death_rate += term ? 1.0f : 0.0f;
                lg->err_rate += (p->te_err[i] != 0) ? 1.0f : 0.0f;
                lg->boss_kill += info[LUM_BOSS_I_KILL] > 0.0f ? 1.0f : 0.0f;
                lg->boss_hp_frac += info[LUM_BOSS_I_HP_FRAC];
                lg->boss_dmg += info[LUM_BOSS_I_DMG];
                lg->grapple_uses += info[LUM_BOSS_I_GRAPPLE];
                lg->heal_uses += info[LUM_BOSS_I_HEAL];
                lg->n += 1.0f;
            } else if (done && envs) {
                Log* lg = &envs[i].log;
                float ms = info[23];
                if (ms > p->ep_max_milestones[i]) p->ep_max_milestones[i] = ms;
                lg->perf += ms;
                lg->score += (float)p->ep_ret[i];
                lg->episode_return += (float)p->ep_ret[i];
                lg->episode_length += (float)p->ep_len[i];
                lg->kills += info[12];
                lg->death_rate += term ? 1.0f : 0.0f;
                lg->err_rate += (info[13] > 0.0f || p->te_err[i] != 0) ? 1.0f : 0.0f;
                lg->milestones += ms;
                lg->max_milestones += p->ep_max_milestones[i];
                lg->wood += info[7];
                lg->stone += info[8];
                lg->ore += info[9];
                lg->bars += info[22];
                uint32_t mm = (uint32_t)info[1];
                lg->m_wood1 += (mm & TR_PROG_M_WOOD_1) ? 1.0f : 0.0f;
                lg->m_wood10 += (mm & TR_PROG_M_WOOD_10) ? 1.0f : 0.0f;
                lg->m_craft_wb += (mm & TR_PROG_M_CRAFT_BENCH) ? 1.0f : 0.0f;
                lg->m_place_wb += (mm & TR_PROG_M_PLACE_BENCH) ? 1.0f : 0.0f;
                lg->m_stone20 += (mm & TR_PROG_M_STONE_20) ? 1.0f : 0.0f;
                lg->m_ore += (mm & TR_PROG_M_MINE_ORE) ? 1.0f : 0.0f;
                lg->m_torch += (mm & TR_PROG_M_CRAFT_TORCH) ? 1.0f : 0.0f;
                lg->m_furnace += (mm & TR_PROG_M_CRAFT_FURNACE) ? 1.0f : 0.0f;
                lg->m_sword += (mm & TR_PROG_M_CRAFT_SWORD) ? 1.0f : 0.0f;
                lg->m_kill += (mm & TR_PROG_M_KILL_HOSTILE) ? 1.0f : 0.0f;
                lg->m_bar += (mm & TR_PROG_M_METAL_BAR) ? 1.0f : 0.0f;
                lg->m_anvil += (mm & TR_PROG_M_CRAFT_ANVIL) ? 1.0f : 0.0f;
                lg->m_pick += (mm & TR_PROG_M_METAL_PICK) ? 1.0f : 0.0f;
                lg->m_place_furn += (mm & TR_PROG_M_PLACE_FURNACE) ? 1.0f : 0.0f;
                lg->m_bow += (mm & TR_PROG_M_CRAFT_BOW) ? 1.0f : 0.0f;
                lg->m_armor += (mm & TR_PROG_M_ARMOR_PIECE) ? 1.0f : 0.0f;
                {
                    /* Episodes restored from a Go-Explore snapshot start at stage > 0;
                     * the rest are fresh t=0 starts (the transfer metric). */
                    int ep_start = 0;
#ifdef TR_MT_HAS_SNAPSHOT
                    if (p->ge && p->ge_ended_stage) ep_start = p->ge_ended_stage[i];
#endif
                    if (ep_start == 0) {
                        lg->t0_milestones += ms;
                        lg->t0_n += 1.0f;
                    }
                }
#ifdef TR_MT_HAS_SNAPSHOT
                if (p->ge) {
                    lum_ge_stats_t gs;
                    pthread_mutex_lock(&p->ge_mu);
                    lum_ge_stats(p->ge, &gs);
                    pthread_mutex_unlock(&p->ge_mu);
                    lg->ge_cells += (float)gs.cells;
                    lg->ge_max_tier += (float)gs.max_tier;
                    lg->ge_ram_mb += (float)((double)gs.ram_bytes / (1024.0 * 1024.0));
                    lg->ge_samples += (float)gs.samples;
                }
#endif
                if (p->rec_mode) {
                    pthread_mutex_lock(&p->rec_mu);
                    lg->recycle_eps += (float)p->rec_accepted;
                    lg->recycle_ring += (float)(p->rec_mode == 1 ? p->rec_count : (p->rec_best ? 1 : 0));
                    pthread_mutex_unlock(&p->rec_mu);
                }
                lg->n += 1.0f;
            }
            if (done) __atomic_fetch_add(&p->total_episodes, 1, __ATOMIC_RELAXED);
            if (done && p->immediate) {
                p->ep_ret[i] = 0.0; p->ep_len[i] = 0;
            }
        } else {
        rew = lum_hunt_v5(p, info, prev);
        term = info[LUM_I_DEAD] > 0.0f;
        if (p->r_gel != 0.0f) {
            rew = rew + lum_mul(p->r_gel, lum_clampf(info[LUM_I_GEL] - prev[LUM_I_GEL], 0.0f, 5.0f));
        }
        if (p->r_coins != 0.0f) {
            rew = rew + lum_mul(p->r_coins, lum_clampf(info[LUM_I_COINS] - prev[LUM_I_COINS], 0.0f, 50.0f));
        }
        p->ep_kills[i] += info[LUM_I_KILLS];
        p->ep_dealt[i] += info[LUM_I_DEALT];
        p->ep_hits[i] += info[LUM_I_HITS];
        p->ep_taken[i] += info[LUM_I_TAKEN];
        /* Cell novelty: first visit per episode, 1/sqrt(n) over the pool's lifetime. */
        uint32_t hc = lum_cell_hash(p, info, p->ep_kills[i]);
        uint8_t* row = p->bits + (size_t)i * LUM_NOV_BYTES;
        uint8_t mask = (uint8_t)(1u << (hc & 7u));
        if (!(row[hc >> 3] & mask)) {
            row[hc >> 3] |= mask;
            int32_t cnt = __atomic_add_fetch(&p->counts[hc], 1, __ATOMIC_RELAXED);
            double nov = 1.0 / sqrt((double)(cnt > 0 ? cnt : 1));
            p->ep_cells[i] += 1;
            p->ep_nov[i] += nov;
            if (p->r_cell != 0.0f) rew = rew + (float)((double)p->r_cell * nov);
        }
        p->ep_ret[i] += (double)rew;
        p->ep_len[i] += 1;
        if (done && envs) {
            Log* lg = &envs[i].log;
            lg->perf += p->ep_kills[i];
            lg->score += (float)p->ep_ret[i];
            lg->episode_return += (float)p->ep_ret[i];
            lg->episode_length += (float)p->ep_len[i];
            lg->kills += p->ep_kills[i];
            lg->dealt += p->ep_dealt[i];
            lg->hits += p->ep_hits[i];
            lg->taken += p->ep_taken[i];
            lg->death_rate += term ? 1.0f : 0.0f;
            lg->err_rate += (p->te_err[i] != 0) ? 1.0f : 0.0f;
            lg->cells += (float)p->ep_cells[i];
            lg->ep_nov += (float)p->ep_nov[i];
            lg->n += 1.0f;
        }
        if (done) __atomic_fetch_add(&p->total_episodes, 1, __ATOMIC_RELAXED);
        if (done && p->immediate) {
            /* The done step already started the next episode: te_obs is its
             * first observation, tr_mt_env_info its first info. */
            memset(p->bits + (size_t)i * LUM_NOV_BYTES, 0, LUM_NOV_BYTES);
            p->ep_ret[i] = 0.0; p->ep_nov[i] = 0.0; p->ep_len[i] = 0; p->ep_cells[i] = 0;
            p->ep_kills[i] = 0.0f; p->ep_dealt[i] = 0.0f; p->ep_hits[i] = 0.0f; p->ep_taken[i] = 0.0f;
        }
        }
    } else {
        /* Pass-through step: tick_env started a fresh episode and ignored the action. */
        memset(p->bits + (size_t)i * LUM_NOV_BYTES, 0, LUM_NOV_BYTES);
        p->ep_ret[i] = 0.0; p->ep_nov[i] = 0.0; p->ep_len[i] = 0; p->ep_cells[i] = 0;
        p->ep_kills[i] = 0.0f; p->ep_dealt[i] = 0.0f; p->ep_hits[i] = 0.0f; p->ep_taken[i] = 0.0f;
    }
    p->last_valid[i] = (uint8_t)valid;
    p->last_done[i] = (uint8_t)(done && valid);
    p->last_term[i] = (uint8_t)(term && valid);
    if (rew_out) rew_out[i] = rew;
    if (term_out) term_out[i] = (done || !valid) ? 1.0f : 0.0f;
    if (p->immediate) {
        if (done) {
            memcpy(prev, tr_mt_env_info(p->mt, i), LUM_TE_INFO * sizeof(float));
            /* The k-th reset of env i used the k-th draw; draw the next. */
            uint64_t r = lum_rng_next(&p->seed_rng[i]);
            p->te_seeds[i] = (int32_t)(1 + (r % 2147483646ull));
        } else {
            memcpy(prev, info, LUM_TE_INFO * sizeof(float));
        }
        p->pending[i] = 0;
    } else {
        memcpy(prev, info, LUM_TE_INFO * sizeof(float));
        p->pending[i] = (uint8_t)(done && valid);
    }
    if (obs_out) {
        int obs_stride = p->actor_obs_size + p->critic_obs_size;
        lum_featurize(p, i, p->te_obs + (size_t)i * p->te_obs_dim, lum_obs_fresh(p, i) ? NULL : a,
                      obs_out + (size_t)i * obs_stride);
    }
}

/* Step envs [lo, hi) (must be whole groups) with integer actions [n, num_atns]. */
static int lum_pool_step_int(LumPool* p, Luminite* envs, int lo, int hi, const int* acts,
                             float* obs_all, float* rew_all, float* term_all) {
    uint64_t t0 = lum_now_ns();
    int g0 = lum_group_of(p, lo);
    int g1 = lum_group_of(p, hi - 1) + 1;
    if (p->group_start[g0] != lo || p->group_start[g1] != hi) {
        fprintf(stderr, "[luminite] step range [%d,%d) is not whole groups\n", lo, hi);
        return -1;
    }
    for (int i = lo; i < hi; i++) lum_write_action(p, i, acts + (size_t)i * p->num_atns);
    if (p->rec_mode) {
        for (int i = lo; i < hi; i++) lum_rec_pre(p, i, acts + (size_t)i * p->num_atns);
    }
    uint64_t t1, t2;
    if (p->sim_backend) {
        if (p->passthrough) {
            /* tick_env's seeding: a fresh seed for every env whose last step was done. */
            for (int i = lo; i < hi; i++) {
                if (p->te_done[i]) {
                    uint64_t r = lum_rng_next(&p->seed_rng[i]);
                    p->te_seeds[i] = (int32_t)(1 + (r % 2147483646ull));
                }
            }
        }
        t1 = lum_now_ns();
        if (p->n_groups > 1 || lum_prog_layout(p)) {
            for (int g = g0; g < g1; g++) {
                int gs = p->group_start[g];
                int gc = p->group_start[g + 1] - gs;
                if (tr_mt_submit_range(p->mt, g, gs, gc, p->te_actions, p->te_seeds) != 0) {
                    fprintf(stderr, "[luminite] FATAL: tr_mt_submit_range failed: %s\n", tr_mt_last_error());
                    exit(1);
                }
            }
            for (int g = g0; g < g1; g++) {
                if (tr_mt_wait_group_ex(p->mt, g, p->te_obs, p->te_critic_obs, p->te_info,
                                        p->te_done, p->te_err, p->te_steps) != 0) {
                    fprintf(stderr, "[luminite] FATAL: tr_mt_wait_group_ex failed: %s\n", tr_mt_last_error());
                    exit(1);
                }
            }
        } else {
            if (tr_mt_step_range(p->mt, lo, hi - lo, p->te_actions, p->te_seeds, p->te_obs, p->te_info,
                                 p->te_done, p->te_err, p->te_steps) != 0) {
                fprintf(stderr, "[luminite] FATAL: tr_mt_step_range failed: %s\n", tr_mt_last_error());
                exit(1);
            }
        }
        t2 = lum_now_ns();
        if (p->rec_mode) {
            for (int i = lo; i < hi; i++) lum_rec_post(p, i);
        }
        if (p->dg_on) {
            for (int i = lo; i < hi; i++) lum_dg_post(p, i);
        }
#ifdef TR_MT_HAS_SNAPSHOT
        if (p->ge) {
            for (int i = lo; i < hi; i++) {
                const float* info = p->te_info + (size_t)i * LUM_TE_INFO;
                if (p->te_done[i] == 0 && p->te_err[i] == 0) {
                    uint32_t m = tr_mt_env_milestones(p->mt, i);
                    uint32_t tech_m = m & LUM_TECH_MASK;
                    if (tech_m != 0u) {
                        float wood = info[7], stone = info[8], ore = info[9];
                        float workbench = info[10], furnace = info[11], bars = info[22];
                        int32_t sub_bucket = (bars >= 3.0f) ? 3
                                           : ((stone >= 20.0f && ore >= 3.0f) || (furnace >= 1.0f && ore >= 1.0f)) ? 2
                                           : (workbench >= 1.0f || (wood >= 10.0f && stone >= 10.0f)) ? 1
                                           : 0;
                        int tier = lum_ge_eff_tier(m, sub_bucket);
                        /* New cell on any newly set tech bit (a different tech
                         * path at the same stage) or a higher effective tier. */
                        if ((tech_m & ~p->ge_seen_ms[i]) != 0u || tier > p->ge_best_tier[i]) {
                            lum_ge_key_t key = { tr_mt_env_img_slot(p->mt, i), m, sub_bucket };
                            float score = (float)(p->ep_ret[i] + (double)info[0]);
                            pthread_mutex_lock(&p->ge_mu);
                            lum_ge_maybe_add(p->ge, i, key, score);
                            pthread_mutex_unlock(&p->ge_mu);
                            p->ge_seen_ms[i] |= tech_m;
                            if (tier > p->ge_best_tier[i]) p->ge_best_tier[i] = tier;
                        }
                    }
                } else if (p->te_done[i] != 0) {
                    /* The done step's reset restored the snapshot armed earlier
                     * (stage ge_start_stage[i]); remember the stage the finished
                     * episode started from for t=0 vs archive logging. */
                    p->ge_ended_stage[i] = p->ge_cur_stage[i];
                    p->ge_cur_stage[i] = p->ge_start_stage[i];
                    p->ge_best_tier[i] = p->ge_start_stage[i] * 4;
                    /* Immediate reset: live milestones already describe the restored
                     * episode. Pass-through: the reset happens next step, start empty. */
                    p->ge_seen_ms[i] = p->immediate ? (tr_mt_env_milestones(p->mt, i) & LUM_TECH_MASK) : 0u;
                    int next_stage = 0;
                    pthread_mutex_lock(&p->ge_mu);
                    void* snap = lum_ge_sample(p->ge, NULL, &next_stage);
                    pthread_mutex_unlock(&p->ge_mu);
                    p->ge_start_stage[i] = next_stage;
                    tr_mt_snapshot_arm(p->mt, i, (tr_mt_snap_t*)snap);
                }
            }
        }
#endif
    } else {
        lum_kick_groups(p, g0, g1);
        t1 = lum_now_ns();
        for (int g = g0; g < g1; g++) {
            if (lum_wait_group(p, g) != 0) {
                fprintf(stderr, "[luminite] FATAL: tick_env step failed\n");
                lum_pool_close(p);
                exit(1);
            }
        }
        t2 = lum_now_ns();
    }
    for (int i = lo; i < hi; i++) {
        lum_eval_env(p, envs, i, acts + (size_t)i * p->num_atns, NULL, rew_all, term_all);
    }
    uint64_t t3 = lum_now_ns();
    if (obs_all) {
        int obs_stride = p->actor_obs_size + p->critic_obs_size;
        for (int i = lo; i < hi; i++) {
            lum_featurize(p, i, p->te_obs + (size_t)i * p->te_obs_dim,
                          lum_obs_fresh(p, i) ? NULL : acts + (size_t)i * p->num_atns,
                          obs_all + (size_t)i * obs_stride);
        }
    }
    uint64_t t4 = lum_now_ns();
    __atomic_fetch_add(&p->t_kick_ns, t1 - t0, __ATOMIC_RELAXED);
    __atomic_fetch_add(&p->t_wait_ns, t2 - t1, __ATOMIC_RELAXED);
    if (p->wait_samples) {
        uint64_t idx = __atomic_fetch_add(&p->wait_samples_idx, 1, __ATOMIC_RELAXED);
        if (idx < p->wait_samples_cap) p->wait_samples[idx] = t2 - t1;
    }
    __atomic_fetch_add(&p->t_rew_ns, t3 - t2, __ATOMIC_RELAXED);
    __atomic_fetch_add(&p->t_feat_ns, t4 - t3, __ATOMIC_RELAXED);
    __atomic_fetch_add(&p->t_batch_ns, t4 - t0, __ATOMIC_RELAXED);
    __atomic_fetch_add(&p->total_steps, (uint64_t)(hi - lo), __ATOMIC_RELAXED);
    __atomic_fetch_add(&p->n_batches, 1, __ATOMIC_RELAXED);
    return 0;
}

/* PufferLib float-action entry point. */
static inline void lum_pool_step_range(LumPool* p, Luminite* envs, int lo, int hi,
                                const float* actions_all, float* obs_all,
                                float* rew_all, float* term_all) {
    int stack_acts[1024 * LUM_MAX_ATNS];
    int* acts = stack_acts;
    int* heap = NULL;
    if (p->n_envs > 1024) {
        heap = (int*)malloc((size_t)p->n_envs * (size_t)p->num_atns * sizeof(int));
        acts = heap;
    }
    for (int i = lo; i < hi; i++) {
        lum_decode_action(p, actions_all + (size_t)i * p->num_atns, acts + (size_t)i * p->num_atns);
    }
    /* DAgger: label the student's obs and maybe swap in the teacher action
     * before the recorder / featurizer see the executed action. */
    if (p->dg_on) lum_dg_pre(p, lo, hi, acts);
    lum_pool_step_int(p, envs, lo, hi, acts, obs_all, rew_all, term_all);
    free(heap);
}

/* Runtime knob update on every live pool (e.g. goexplore_p annealing from
 * Python via _C.set_env_param). Returns the number of pools updated, -1 for
 * an unknown key. */
__attribute__((unused)) static int lum_set_param_all(const char* key, double v) {
    if (!key) return -1;
    if (strcmp(key, "goexplore_p") == 0) {
        int n = 0;
        for (int k = 0; k < LUM_MAX_POOLS; k++) {
            LumPool* p = g_lum_pools[k];
            if (!p || p->closed) continue;
            p->goexplore_p = (float)v;
#ifdef TR_MT_HAS_SNAPSHOT
            if (p->ge) {
                pthread_mutex_lock(&p->ge_mu);
                lum_ge_set_p_archive(p->ge, (float)v);
                pthread_mutex_unlock(&p->ge_mu);
                n++;
            }
#endif
        }
        return n;
    }
    return -1;
}

/* Standard PufferLib per-env stubs (batched paths override these via MY_VEC_*) */
static inline void c_reset(Luminite* env) { (void)env; }
static inline void c_step(Luminite* env) { (void)env; }
static inline void c_render(Luminite* env) { (void)env; }
static inline void c_close(Luminite* env) { (void)env; }

#ifdef __cplusplus
}
#endif

#endif /* PUFFER_OCEAN_LUMINITE_H */
