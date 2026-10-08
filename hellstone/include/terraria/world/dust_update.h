/* Dust.UpdateDust (Dust.cs 406-2016). Body in src/tick/dust_update.c. */

#ifndef TERRARIA_WORLD_DUST_UPDATE_H
#define TERRARIA_WORLD_DUST_UPDATE_H

#include "terraria/tick_sim.h"
#include "terraria/tick_checkpoint.h"

int tr_world_update_dust(tr_tick_sim_t *sim);
/* Main.dust[slot].customData kind, which the state schema skips. Int 0/1
 * drive Dust.cs 544-560; OTHER makes the arms that read it fail closed. */
enum {
    TR_DUST_CUSTOM_NULL = 0,
    TR_DUST_CUSTOM_INT0 = 1,
    TR_DUST_CUSTOM_INT1 = 2,
    TR_DUST_CUSTOM_OTHER = 3,
    TR_DUST_CUSTOM_PLAYER = 4 /* customData = Main.player[n]; n via _set_player */
};
void tr_world_dust_custom_set(int32_t slot, int kind);
void tr_world_dust_custom_set_player(int32_t slot, int32_t who);
void tr_world_dust_custom_set_obj(tr_tick_sim_t *sim, const tr_ck_value_t *obj, int kind);

#endif
