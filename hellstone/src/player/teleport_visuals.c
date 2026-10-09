/* Player.UpdateTeleportVisuals. Called every Player.Update tick while
 * teleportTime > 0 after Player.Teleport (style 0 teleporter / default,
 * style 1 Rod of Discord, style 2/3 potion arms). Oracle: Player.cs 13869.
 *
 * Dust goes through the shared Dust.NewDust port (tr_npc_dust_new); a
 * culled dust returns 6000 and the writes land on Main.dust[6000].
 * SoundEngine is skipped under dedServ. Styles 4 and 9 stay fail-closed.
 */

#include "terraria/player/player.h"

#include "terraria/npc/combat.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"

#include <string.h>

static int teleport_dust(tr_tick_sim_t *sim, const tr_tick_player_t *p, int32_t type,
                         float scale)
{
    /* Dust.NewDust(getRect() position, width, height, type) then scale,
     * noGravity and velocity *= 1.1f. Player.cs 13876-13879 / 13884-13887. */
    int32_t ds = 6000;
    int rc = tr_npc_dust_new(sim, (float)tr_f32_to_i32(p->position.x),
                             (float)tr_f32_to_i32(p->position.y), p->width, p->height, type,
                             0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
    if (rc != TR_TICK_OK)
        return rc;
    TR_TRY(tr_npc_dust_set_f32(sim, ds, "scale", scale));
    TR_TRY(tr_npc_dust_set_bool(sim, ds, "noGravity", 1));
    return tr_npc_dust_scale_velocity(sim, ds, 1.1f, 1.1f);
}

int tr_player_update_teleport_visuals(tr_tick_sim_t *sim, tr_tick_player_t *p)
{
    int rc;
    int32_t roll;

    /* Player.UpdateTeleportVisuals Player.cs:13869. */
    if (!(p->teleport_time > 0.0f))
        return TR_TICK_OK;

    if (p->teleport_style == 0) {
        /* Player.cs:13875. Next(100) always; Dust only when the roll hits. */
        roll = tr_rng_next_max(&sim->main_rand, 100, 13875u);
        if ((float)roll <= 100.0f * p->teleport_time * 2.0f) {
            rc = teleport_dust(sim, p, 159, p->teleport_time * 1.5f);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (p->teleport_style == 1) {
        /* Player.cs:13883. */
        roll = tr_rng_next_max(&sim->main_rand, 100, 13883u);
        if ((float)roll <= 100.0f * p->teleport_time) {
            rc = teleport_dust(sim, p, 164, p->teleport_time * 1.5f);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (p->teleport_style == 2) {
        /* Player.cs:13891. */
        p->teleport_time = 0.005f;
    } else if (p->teleport_style == 3) {
        /* Player.cs:13894. */
        p->teleport_time = 0.005f;
    } else if (p->teleport_style == 4) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED UpdateTeleportVisuals teleportStyle 4 Player.cs:13896");
    } else if (p->teleport_style == 9) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED UpdateTeleportVisuals teleportStyle 9 Player.cs:13907");
    }

    p->teleport_time -= 0.005f;
    return TR_TICK_OK;
}
