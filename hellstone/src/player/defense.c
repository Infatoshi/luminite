/* Player.statDefense (tModLoader DefenseStat, Player.TML.Hurt.cs 264-288)
 * and DefenseEffectiveness (Player.cs 1292), kept in sim->player_defense
 * because both are schema-skipped value types.
 */

#include "terraria/player/player.h"
#include "terraria/player/defense.h"


#define DEF(sim, p) ((sim)->player_defense[(p)->who_am_i & (TR_TICK_SIM_PLAYER_CAP - 1)])

void tr_player_defense_reset(tr_tick_sim_t *sim, const tr_tick_player_t *p)
{
    /* ResetEffects Player.cs 15552-15553: statDefense = DefenseStat.Default;
     * DefenseEffectiveness = One * VanillaBaseDefenseEffectiveness()
     * (Player.cs 31411; GameModeData is unbound, standard world). */
    float eff = 0.5f;

    if (sim->world.override_for_master_mode)
        eff = 1.0f;
    else if (sim->world.override_for_expert_mode || sim->world.get_good_world)
        eff = 0.75f;
    DEF(sim, p).positive = 0;
    DEF(sim, p).negative = 0;
    DEF(sim, p).additive_bonus = 0.0f;
    DEF(sim, p).final_multiplier = 1.0f;
    DEF(sim, p).effectiveness = 1.0f * eff;
}

void tr_player_defense_add(tr_tick_sim_t *sim, const tr_tick_player_t *p, int32_t add)
{
    /* DefenseStat operator + / - Player.TML.Hurt.cs 276-277. */
    if (add < 0)
        DEF(sim, p).negative += -add;
    else
        DEF(sim, p).positive += add;
}

void tr_player_defense_div(tr_tick_sim_t *sim, const tr_tick_player_t *p, float div)
{
    /* DefenseStat operator / Player.TML.Hurt.cs 283. */
    DEF(sim, p).final_multiplier /= div;
}
