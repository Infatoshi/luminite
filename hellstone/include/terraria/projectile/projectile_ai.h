#ifndef TERRARIA_PROJECTILE_PROJECTILE_AI_H
#define TERRARIA_PROJECTILE_PROJECTILE_AI_H

#include "terraria/tick_sim.h"

/*
 * VanillaAI dispatch for aiStyle 10 (falling sand / dungeon debris).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=10
 * method=AI_010. Projectile.cs 18120-18122 and body 41243-41434.
 */

int tr_projectile_ai_style_010(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);

/*
 * VanillaAI dispatch for aiStyle 1 (ProjAIStyleID.Arrow).
 * Census: out/cs/tick/census-v1/ai_styles.json projectile style=1
 * method=AI_001. Projectile.cs 16718-16719 and body 38211-41241.
 * This lane names wooden arrow (1) and musket ball (14).
 */
int tr_projectile_ai_style_001(tr_tick_sim_t *sim, tr_tick_projectile_t *proj);

#endif
