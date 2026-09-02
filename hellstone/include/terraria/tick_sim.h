// Per-environment tick simulation state bound to one format-3 checkpoint.
//
// Load aliases the codec's typed pools and decoded packed fields. Store writes
// random state back into the checkpoint value tree. Phase bodies must not
// allocate. One caller-owned arena is used at load.

#ifndef TERRARIA_TICK_SIM_H
#define TERRARIA_TICK_SIM_H

#include <stddef.h>
#include <stdint.h>

#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

enum {
    TR_TICK_ERR_UNKNOWN_PHASE = 20,
    TR_TICK_ERR_UNIMPLEMENTED = 21,
    TR_TICK_ERR_SLOT = 22,
    TR_TICK_ERR_ARG = 23,
    TR_TICK_ERR_STATE = 24
};

enum {
    TR_TICK_DRAW_CAP = 16384,
    TR_TICK_BLOCK_CALLS = 4096,
    TR_TICK_SLOT_NONE = -1,
    TR_TICK_CS_MAX_PLAYERS = 255,
    TR_TICK_CS_MAX_NPCS = 200,
    TR_TICK_CS_MAX_PROJECTILES = 1000,
    TR_TICK_CS_MAX_ITEMS = 400,
    TR_TICK_CS_MAX_GORE = 600
};

typedef struct tr_tick_sim {
    tr_tick_checkpoint_t *ck;
    tr_tick_npc_pool_t npcs;
    tr_tick_player_pool_t players;
    tr_tick_projectile_pool_t projectiles;
    tr_tick_item_pool_t items;
    tr_rng_stream_t main_rand;
    tr_rng_stream_t gen_rand;
    tr_rng_call_t main_draws[TR_TICK_DRAW_CAP];
    tr_rng_call_t gen_draws[TR_TICK_DRAW_CAP];
    tr_rng_block_t main_blocks[8];
    tr_rng_block_t gen_blocks[8];
    int32_t gen_rand_seed;
    int32_t last_seed;
    char err[512];
} tr_tick_sim_t;

void tr_tick_sim_init(tr_tick_sim_t *sim);

int tr_tick_sim_load(tr_tick_sim_t *sim, tr_tick_checkpoint_t *checkpoint);
int tr_tick_sim_store(tr_tick_sim_t *sim, tr_tick_checkpoint_t *checkpoint);

tr_ck_field_t *tr_tick_sim_section_field(tr_tick_sim_t *sim, int section, const char *name);
tr_ck_value_t *tr_tick_sim_field_value(tr_tick_sim_t *sim, int section, const char *name);
tr_ck_value_t *tr_tick_sim_obj_field(tr_ck_value_t *obj, const char *name);

int tr_tick_sim_get_bool(tr_tick_sim_t *sim, int section, const char *name, int *out);
int tr_tick_sim_set_bool(tr_tick_sim_t *sim, int section, const char *name, int v);
int tr_tick_sim_get_i32(tr_tick_sim_t *sim, int section, const char *name, int32_t *out);
int tr_tick_sim_set_i32(tr_tick_sim_t *sim, int section, const char *name, int32_t v);
int tr_tick_sim_get_f32(tr_tick_sim_t *sim, int section, const char *name, float *out);
int tr_tick_sim_set_f32(tr_tick_sim_t *sim, int section, const char *name, float v);
int tr_tick_sim_get_f64(tr_tick_sim_t *sim, int section, const char *name, double *out);
int tr_tick_sim_set_f64(tr_tick_sim_t *sim, int section, const char *name, double v);
int tr_tick_sim_get_number(tr_tick_sim_t *sim, int section, const char *name, double *out);
int tr_tick_sim_set_number(tr_tick_sim_t *sim, int section, const char *name, double v);

int tr_tick_sim_nested_get_i32(tr_tick_sim_t *sim, int section, const char *obj,
                               const char *field, int32_t *out);
int tr_tick_sim_nested_set_i32(tr_tick_sim_t *sim, int section, const char *obj,
                               const char *field, int32_t v);
int tr_tick_sim_nested_get_bool(tr_tick_sim_t *sim, int section, const char *obj,
                                const char *field, int *out);
int tr_tick_sim_nested_get_f64(tr_tick_sim_t *sim, int section, const char *obj,
                               const char *field, double *out);

int tr_tick_sim_fail(tr_tick_sim_t *sim, int code, const char *fmt, ...);

int tr_tick_phase_time(tr_tick_sim_t *sim);

#endif
