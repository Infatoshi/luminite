#ifndef TERRARIA_NPC_NPC_AI_H
#define TERRARIA_NPC_NPC_AI_H

#include "terraria/tick_sim.h"

/*
 * VanillaAI_Inner dispatch for aiStyle 1.
 * Census: out/cs/tick/census-v1/ai_styles.json style=1 method=AI_001_Slimes
 * NPC.cs 13050-13052 and body NPC.cs 45835-46424.
 */

int tr_npc_ai_style_001(tr_tick_sim_t *sim, tr_tick_npc_t *npc);

#endif
