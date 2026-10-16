/* fg_env.h: the full GPU tick as a training env (fg_env.cu), for a trainer
 * that does not include hellstone's headers (stardust/puffer/hellstone).
 *
 * The world batch lives on the device for the whole run. fg_step reads one
 * action per world from a device buffer, runs frame_skip ticks of the
 * whole hellstone tick (the same calls as full_gpu's k_run), and writes
 * the reward, the done flag and the next observation to device buffers;
 * a world that is done is reset on the device (fg_reset_launch in
 * full_gpu.cu) and its observation is the new episode's first. All work
 * is kernels on the given stream, so a CUDA graph can capture fg_step.
 *
 * Observation and actions are hellstone/tests/tick_env.c's (the slim
 * arena's PufferLib env, stardust/puffer/terraria, uses the same):
 * FG_OBS floats; actions multidiscrete {3, 2, 2, 9}: move (none, left,
 * right), jump, use, aim (8 directions at 3 tiles, or 8: the nearest
 * monster), hotbar slot 0. Reward: tick_env's tracker (kills, damage
 * dealt, hits, approach to the nearest monster), the arena env's weights.
 *
 * Starts: cfg.starts adds other saves of the same world (boss arenas,
 * night): worlds of every start share the batch, and each reset from a
 * save picks one. Cells and the state archive: after every step a world's state is keyed
 * to a coarse cell (fg_env.cu fg_cell_key); the run counts every cell's
 * visits. With arch_slots > 0 a world that reaches a new cell is saved to
 * the archive (full_gpu.cu k_arch_save; FP_SNAPTEST checks a restore
 * against the CPU), and arch_p of resets restore an archived state
 * instead of the save (Go-Explore's selection, 1/sqrt(visits + 1)).
 *
 * A world that reaches code the GPU does not run (a cold site: the thread
 * exits mid-tick) or a fail-closed site ends its episode as an error
 * (reward -r_err) and is reset; cold worlds are counted by site.
 */
#ifndef FG_ENV_H
#define FG_ENV_H

#include <cuda_runtime.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

/* tick_env TE_OBS: head 11, 21 x 15 tile grid, 6 NPCs x 5, 4 items x 3,
 * time 3, inventory 5, nearest monster 3. */
enum { FG_OBS = 11 + 21 * 15 + 6 * 5 + 4 * 3 + 3 + 5 + 3, FG_ATNS = 4 };

/* Per world, summed over finished episodes (the trainer divides by n). */
typedef struct {
    float score;          /* kills per episode */
    float perf;           /* kills per 1000 steps */
    float episode_return;
    float episode_length;
    float hits;
    float dealt;
    float err_rate;       /* episodes that ended on a cold or fail-closed site */
    float cold_rate;      /* of those, cold sites */
    float died;           /* episodes that ended with the player dead */
    float spawns;         /* monsters spawned per episode */
    float new_cells;      /* cells no world had reached before, found this episode */
    float from_arch;      /* episodes that started from an archived state */
    float n;
} fg_log_t;

typedef struct {
    int32_t max_steps;    /* steps per episode */
    int32_t frame_skip;   /* ticks per step */
    uint32_t seed;        /* main_rand seed per episode: hash(seed, world, episode) */
    int32_t random_actions; /* 1: ignore the actions, draw uniform ones (a baseline) */
    float r_kill, r_dealt, r_hit, r_approach, r_err, r_taken;
    float r_cell;         /* reward for reaching a cell no world had reached */
    int32_t arch_slots;   /* state archive size; 0: every episode starts from the save */
    float arch_p;         /* share of episodes that start from an archived state */
    int32_t cell_tiles;   /* cell edge in tiles (the position part of a cell) */
    int32_t arch_any;     /* 1: archive any world; 0: only worlds still on the
                           * shared liquid reference (a restored world off it
                           * computes liquid itself, about half the tick) */
    int32_t liquid_off;   /* fidelity: 1 freezes liquids (sim->arena_liquid_off,
                           * the oracle's arena.liquid = 0); 0 vanilla */
    const char *starts;   /* other saves of the same world (comma separated
                           * blobs): each reset from a save picks the blob or
                           * one of these uniformly; null or "": the blob only */
} fg_cfg_t;

/* Load the blob, build n worlds (host upload once, then the device
 * templates). Per world log at log_base + i * log_stride. Returns 0. */
int fg_create(const char *blob, int n, const fg_cfg_t *cfg, char *log_base, size_t log_stride);
/* Reset every world (device reset path); writes obs, zero rewards and terminals. */
void fg_reset(cudaStream_t st, float *obs, float *rewards, float *terminals);
/* One step of every world. actions: FG_ATNS floats per world. */
void fg_step(cudaStream_t st, const float *actions, float *obs, float *rewards, float *terminals);
/* Totals since create: steps, episodes, error episodes, cold worlds by
 * site, cells reached, archive use. */
void fg_report(FILE *f);
void fg_close(void);

#endif
