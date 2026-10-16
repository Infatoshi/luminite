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

/* One action-tape line. Matches verify/tick/TAPE.md and LuminiteTickTape.cs. */
typedef struct {
    int32_t tick;
    uint8_t left;
    uint8_t right;
    uint8_t up;
    uint8_t down;
    uint8_t jump;
    uint8_t use;
    uint8_t interact;
    uint8_t grapple;
    /* Strip 0081 quick keys (LuminiteTickTape.cs ActionLine). */
    uint8_t quickheal;
    uint8_t quickmana;
    uint8_t quickbuff;
    uint8_t throw_key;
    uint8_t mount;
    /* Strip 0097: the smart-select key (Player.controlTorch). */
    uint8_t torch;
    uint8_t mouse_left;
    uint8_t mouse_right;
    int32_t mouse_x;
    int32_t mouse_y;
    int32_t selected_item;
    uint8_t hotbar[10];
    /* Oracle 0093: mouse fields "npcN" aim at Main.npc[N].Center each tick;
     * N + 1 here, 0 for a fixed mouse. tick_tape resolves it before
     * tr_tick_apply_action. */
    int32_t aim_npc1;
} tr_tick_action_t;

void tr_tick_action_idle(tr_tick_action_t *a);

/* Write the action onto Main.player[myPlayer] and Main.mouse* the way
 * LuminiteTickTape.ApplyAction does. PlayerInput.Triggers is unbound. */
int tr_tick_apply_action(tr_tick_sim_t *sim, const tr_tick_action_t *action);

/* One Main.DoUpdateInWorld (Main.cs 15222). Named phases in registry order,
 * every slot the oracle walks. Fail-closed bodies stop the tick. */
int tr_tick_run_in_world(tr_tick_sim_t *sim);

int tr_tick_phase_spawn_npc(tr_tick_sim_t *sim, int32_t slot);
int tr_tick_phase_gore(tr_tick_sim_t *sim, int32_t slot);
int tr_tick_phase_dust(tr_tick_sim_t *sim, int32_t slot);
int tr_tick_phase_popup(tr_tick_sim_t *sim, int32_t slot);

#endif
