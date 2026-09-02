// Tick phase registry. Names match cs/.../LuminiteTickPhases.cs.
// Unknown names fail closed. Registered but unported phases return
// TR_TICK_ERR_UNIMPLEMENTED.

#ifndef TERRARIA_TICK_DRIVER_H
#define TERRARIA_TICK_DRIVER_H

#include "terraria/tick_sim.h"

enum {
    TR_TICK_SLOT_FORBIDDEN = 0,
    TR_TICK_SLOT_REQUIRED = 1,
    TR_TICK_SLOT_OPTIONAL = 2
};

enum {
    TR_TICK_PHASE_STUB = 0,
    TR_TICK_PHASE_NOOP = 1,
    TR_TICK_PHASE_BODY = 2
};

typedef int (*tr_tick_phase_fn)(tr_tick_sim_t *sim, int32_t slot);

typedef struct {
    const char *key;
    const char *registry_name;
    int slot_mode;
    int32_t slot_limit;
    int impl;
    tr_tick_phase_fn fn;
} tr_tick_phase_info_t;

const tr_tick_phase_info_t *tr_tick_phase_table(size_t *count);

int tr_tick_phase_parse(const char *name, char *key, size_t key_cap,
                        int32_t *slot_from_name, int *has_slot);

int tr_tick_phase_resolve(const char *name, int32_t slot_arg,
                          const tr_tick_phase_info_t **info, int32_t *slot_out);

int tr_tick_phase_run(tr_tick_sim_t *sim, const char *name, int32_t slot);

#endif
