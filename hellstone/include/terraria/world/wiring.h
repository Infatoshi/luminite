/* Wiring.UpdateMech / TripWire / HitWire type-B port.
 * Oracle: Wiring.cs. Fail-closed for unreached tile families. */

#ifndef TERRARIA_WORLD_WIRING_H
#define TERRARIA_WORLD_WIRING_H

#include "terraria/tick_sim.h"

int tr_wiring_update_mech(tr_tick_sim_t *sim);
int tr_wiring_hit_switch(tr_tick_sim_t *sim, int32_t i, int32_t j);

#endif
