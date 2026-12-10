/* Player.UpdateImmunity, Player.UpdateDead, and Player.KillMe as far as
 * type-B fixtures reach them. Oracle: Player.cs. Dedicated-server netMode 0.
 *
 * Named phases: player.UpdateImmunity, player.UpdateDead.
 * Player.Update currently returns inside UpdateBiomes (Player.cs:20516 /
 * ManageSpecialBiomeVisuals NRE), so these methods are not reached from
 * phase "player". KillMe is not called from either named phase; the body
 * stays fail-closed. hellstone/src/player/hurt.c is not present, so this
 * file does not call Player.Hurt.
 */

#include "terraria/player/player.h"

#include "terraria/tables/tile_sets.h"
#include "terraria/world.h"

#include <math.h>
#include <stddef.h>
#include <string.h>

enum {
    TR_PLAYER_MAX_BUFFS = 44,
    TR_PLAYER_HURT_COOLDOWNS = 5,
    TR_PLAYER_NPC_TYPE_NO_AGGRO = 688
};

static int require_slot(tr_tick_sim_t *sim, int32_t slot, tr_tick_player_t **out)
{
    if (!sim || !out)
        return TR_TICK_ERR_ARG;
    if (slot < 0 || slot >= TR_TICK_SIM_PLAYER_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "slot %d is out of range for player", (int)slot);
    *out = &sim->players[slot];
    return TR_TICK_OK;
}

int tr_tick_player_update_immunity(tr_tick_sim_t *sim, int32_t slot)
{
    tr_tick_player_t *p = NULL;
    int32_t i;
    int rc;

    /* Player.UpdateImmunity Player.cs:16041. */
    rc = require_slot(sim, slot, &p);
    if (rc != TR_TICK_OK)
        return rc;

    if (p->immune) {
        p->immune_time--;
        if (p->immune_time <= 0) {
            p->immune = 0;
            p->immune_no_blink = 0;
        }
        if (p->immune_no_blink) {
            p->immune_alpha = 0;
        } else {
            p->immune_alpha += p->immune_alpha_direction * 50;
            if (p->immune_alpha <= 50)
                p->immune_alpha_direction = 1;
            else if (p->immune_alpha >= 205)
                p->immune_alpha_direction = -1;
        }
    } else {
        p->immune_alpha = 0;
    }

    for (i = 0; i < TR_PLAYER_HURT_COOLDOWNS; i++) {
        if (p->hurt_cooldowns[i] > 0)
            p->hurt_cooldowns[i]--;
    }
    return TR_TICK_OK;
}
