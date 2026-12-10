/* Wiring.UpdateMech / TripWire / HitWire type-B port.
 * Oracle: Wiring.cs. Fail-closed for unreached tile families. */

#ifndef TERRARIA_WORLD_WIRING_H
#define TERRARIA_WORLD_WIRING_H

#include "terraria/tick_sim.h"

int tr_wiring_update_mech(tr_tick_sim_t *sim);

/* Wiring.HitSwitch Wiring.cs:220. Type 135 TripWire(1,1); sound skipped
 * under dedServ. Other switch families stay fail-closed. */
/* Wiring.PokeLogicGate Wiring.cs 317. */
int tr_wiring_poke_logic_gate(tr_tick_sim_t *sim, int32_t x, int32_t y);
/* WorldGen.BunnyCannonCanFire and WorldGen.ShootFromCannon. */
int tr_world_bunny_cannon_can_fire(const tr_tick_sim_t *sim);
int tr_world_shoot_from_cannon(tr_tick_sim_t *sim, int32_t x, int32_t y, int32_t angle,
                               int32_t ammo, int32_t damage, float knock, int32_t owner);
int tr_wiring_hit_switch(tr_tick_sim_t *sim, int32_t i, int32_t j);
/* Clears Wiring's per-call queues and maps (called on sim load). */
void tr_wiring_reset_process_state(void);
/* WorldGen.ToggleGemLock (WorldGen.cs 31576). */
int tr_world_toggle_gem_lock(tr_tick_sim_t *sim, int32_t i, int32_t j, int on);
/* WorldGen.SwitchMB (35/139), SwitchFountain (207), SwitchMonolith (410,
 * 480, 509, 657, 658), WorldGen.cs 36042-36188. */
int tr_world_switch_block(tr_tick_sim_t *sim, int32_t i, int32_t j, uint16_t type);

/* Wiring.SkipWire Wiring.cs:89, for WorldGen.OpenDoor/CloseDoor while
 * Wiring.running. */
int tr_wiring_skip_wire(tr_tick_sim_t *sim, int32_t x, int32_t y);

/* Wiring.MassWireOperation Wiring.cs 347-376 (with MassWireOperationInner
 * and Step 2636-2799) from tile ps to tile pe for master, in tool mode
 * mode (WiresUI.Settings.MultiToolMode bits: Red 1, Green 2, Blue 4,
 * Yellow 8, Actuator 16, Cutter 32). */
int tr_wiring_mass_wire_operation(tr_tick_sim_t *sim, int32_t psx, int32_t psy, int32_t pex,
                                  int32_t pey, tr_tick_player_t *master, int mode);

/* Wiring.Actuate Wiring.cs 325-337: *ok is the C# return (the cell has an
 * actuator); ReActive or DeActive ran when it is 1. */
int tr_wiring_actuate(tr_tick_sim_t *sim, int32_t i, int32_t j, int *ok);

#endif
