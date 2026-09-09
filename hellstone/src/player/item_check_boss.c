/* Player.ItemCheck_UseBossSpawners for Suspicious Looking Eye (43) and
 * Slime Crown (560). Oracle: Player.cs 36429. ItemCheck entry stays in
 * item_check.c; CheckCanUse lives in item_consume.c.
 */

#include "terraria/player/player.h"

#include "terraria/npc/npc.h"

enum {
    TR_ITEM_EYE = 43,
    TR_ITEM_SLIME_CROWN = 560
};

static int is_it_day(const tr_tick_sim_t *sim)
{
    /* Main.IsItDay Main.cs 54525. */
    if (sim->world.remix_world)
        return 0;
    return sim->world.day_time ? 1 : 0;
}

int tr_player_item_check_use_boss_spawners(tr_tick_sim_t *sim, tr_tick_player_t *p,
                                           tr_tick_item_t *it)
{
    int rc;

    /* Player.ItemCheck_UseBossSpawners Player.cs 36429. */
    if (p->item_time != 0 || p->item_animation <= 0)
        return TR_TICK_OK;
    if (it->type != 43 && it->type != 70 && it->type != 544 && it->type != 556
        && it->type != 557 && it->type != 560 && it->type != 1133
        && it->type != 1331 && it->type != 4988 && it->type != 5120
        && it->type != 5334)
        return TR_TICK_OK;
    if (!tr_npc_summon_item_check(sim, it->type))
        return TR_TICK_OK;
    if (it->type == TR_ITEM_SLIME_CROWN) {
        rc = tr_player_item_apply_item_time(it, p);
        if (rc != TR_TICK_OK)
            return rc;
        /* SoundEngine.PlaySound 15 culled on dedServ. Player.cs 36436. */
        if (sim->world.net_mode != 1) {
            rc = tr_npc_spawn_on_player(sim, p->who_am_i, 50);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    if (it->type == TR_ITEM_EYE) {
        if (!is_it_day(sim)) {
            rc = tr_player_item_apply_item_time(it, p);
            if (rc != TR_TICK_OK)
                return rc;
            /* SoundEngine.PlaySound 15 culled on dedServ. Player.cs 36445. */
            if (sim->world.net_mode != 1) {
                rc = tr_npc_spawn_on_player(sim, p->who_am_i, 4);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        return TR_TICK_OK;
    }
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "UNIMPLEMENTED UseBossSpawners type %d Player.cs:36452",
                            (int)it->type);
}
