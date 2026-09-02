/* Player.* tick phase shell.
 * Census: out/cs/tick/census-v1/phases.json Player.Update method entries.
 * Bodies live in movement.c. Unknown player.* names fail closed.
 */

#include "terraria/player/player.h"

#include <string.h>

int tr_player_phase(tr_tick_sim_t *sim, const char *name, int32_t slot)
{
    if (!sim)
        return TR_TICK_ERR_ARG;
    if (!name || name[0] == 0)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNKNOWN_PHASE, "unknown phase");
    if (strcmp(name, "player.UpdateState") == 0)
        return tr_player_update_state(sim, slot);
    if (strcmp(name, "player.UpdateHorizontalSpeeds") == 0)
        return tr_player_update_horizontal_speeds(sim, slot);
    if (strcmp(name, "player.UpdatePlayerPosition") == 0)
        return tr_player_update_player_position(sim, slot);
    if (strcmp(name, "player.UpdateSitting") == 0)
        return tr_player_update_sitting(sim, slot);
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "UNIMPLEMENTED phase=%s (Player.cs census player.*)",
                            name);
}

int tr_tick_player_update_state(tr_tick_sim_t *sim, int32_t slot)
{
    return tr_player_phase(sim, "player.UpdateState", slot);
}

int tr_tick_player_update_horizontal_speeds(tr_tick_sim_t *sim, int32_t slot)
{
    return tr_player_phase(sim, "player.UpdateHorizontalSpeeds", slot);
}

int tr_tick_player_update_player_position(tr_tick_sim_t *sim, int32_t slot)
{
    return tr_player_phase(sim, "player.UpdatePlayerPosition", slot);
}

int tr_tick_player_update_sitting(tr_tick_sim_t *sim, int32_t slot)
{
    return tr_player_phase(sim, "player.UpdateSitting", slot);
}
