/* Player.statDefense reads (DefenseStat, Player.TML.Hurt.cs 264-288).
 * Header-only so world and NPC code can read defense without linking the
 * player objects; writes are in src/player/defense.c. */

#ifndef TERRARIA_PLAYER_DEFENSE_H
#define TERRARIA_PLAYER_DEFENSE_H

#include "terraria/tick_sim.h"

#include <math.h>

static inline int32_t tr_player_stat_defense(const tr_tick_sim_t *sim, const tr_tick_player_t *p)
{
    /* implicit operator int Player.TML.Hurt.cs 285: Math.Max((int)
     * Math.Round((Positive * (1 + AdditiveBonus) - Negative) *
     * FinalMultiplier), 0). Math.Round(double) rounds half to even. */
    int32_t w = p->who_am_i & (TR_TICK_SIM_PLAYER_CAP - 1);
    float v = ((float)sim->player_defense[w].positive
               * (1.0f + sim->player_defense[w].additive_bonus)
               - (float)sim->player_defense[w].negative)
        * sim->player_defense[w].final_multiplier;
    int32_t out = (int32_t)nearbyint((double)v);
    return out < 0 ? 0 : out;
}

static inline float tr_player_defense_effectiveness(const tr_tick_sim_t *sim,
                                                    const tr_tick_player_t *p)
{
    return sim->player_defense[p->who_am_i & (TR_TICK_SIM_PLAYER_CAP - 1)].effectiveness;
}

#endif
