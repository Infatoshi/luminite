#ifndef TERRARIA_PROJECTILE_PROJECTILE_AI_H
#define TERRARIA_PROJECTILE_PROJECTILE_AI_H

#include "terraria/tick_sim.h"

/*
 * VanillaAI dispatch for aiStyle 10 (falling sand / dungeon debris).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=10
 * method=AI_010. Projectile.cs 18120-18122 and body 41243-41434.
 */

int tr_projectile_ai_style_010(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);

#endif
