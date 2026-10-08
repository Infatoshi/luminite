/* Wiring.UpdateMech / TripWire / HitWire type-B port.
 * Oracle: Wiring.cs. Fail-closed for unreached tile families. */

#ifndef TERRARIA_WORLD_WIRING_H
#define TERRARIA_WORLD_WIRING_H

#include "terraria/tick_sim.h"

int tr_wiring_update_mech(tr_tick_sim_t *sim);

/* Wiring.HitSwitch Wiring.cs:220. Type 135 TripWire(1,1); sound skipped
 * under dedServ. Other switch families stay fail-closed. */
int tr_wiring_hit_switch(tr_tick_sim_t *sim, int32_t i, int32_t j);

/* Wiring.SkipWire Wiring.cs:89, for WorldGen.OpenDoor/CloseDoor while
 * Wiring.running. */
int tr_wiring_skip_wire(tr_tick_sim_t *sim, int32_t x, int32_t y);

#endif
