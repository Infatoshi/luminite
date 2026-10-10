/* Exact port of Projectile.VanillaAI aiStyle 184 (ProjAIStyleID.TorchGod).
 * Oracle: Projectile.cs 28786-28788 dispatch and AI_184_BadTorchLuck at
 * 30165-30194. Kill visuals at Projectile.cs 50785-50801. Census
 * ai_styles.json projectile style=184 type 949 (Torch God flame). Unknown
 * types fail closed.
 *
 * Dust.NewDust screen-culls before RNG (Dust.cs 161-165). Writes after a
 * culled NewDust still land on Main.dust[6000]. Main.rand.Next(3) runs
 * after NewDust. PlaySound is skipped under Main.dedServ. Rainbow dust
 * type 66 (Disco color) stays fail-closed until a fixture reaches it.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/npc/combat.h"
#include "terraria/player/player.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

static const int32_t k_style184_types[] = { 949 };

int tr_projectile_style184_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style184_types) / sizeof(k_style184_types[0]); i++) {
        if (k_style184_types[i] == type)
            return 1;
    }
    return 0;
}

static float vel_len(tr_tick_vec2_t v)
{
    /* Vector2.Length. FNA Math.Sqrt of X*X+Y*Y. */
    return (float)sqrt((double)(v.x * v.x + v.y * v.y));
}

static int style184_one_dust(tr_tick_sim_t *sim, tr_tick_vec2_t dust_pos,
                             float vel_mul, int32_t dust_type, uint32_t site)
{
    /* Dust.NewDust(pos, 4, 4, type, 0, 0, 100) (culled to the dummy slot
     * 6000 by tr_npc_dust_new), then Main.rand.Next(3) != 0 sets noGravity
     * and velocity *= vel_mul. */
    int32_t slot = 6000;
    TR_TRY(tr_npc_dust_new(sim, dust_pos.x, dust_pos.y, 4, 4, dust_type, 0.0f, 0.0f, 100,
                           0, 0, 0, 0, 1.0f, &slot));
    if (tr_rng_next_max(&sim->main_rand, 3, site) != 0)
        TR_TRY(tr_npc_dust_set_bool(sim, slot, "noGravity", 1));
    TR_TRY(tr_npc_dust_scale_velocity(sim, slot, vel_mul, vel_mul));
    if (dust_type == 66) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_184 rainbow dust 66 Projectile.cs %u",
                                (unsigned)site);
    }
    return TR_TICK_OK;
}

static int style184_dust_loop(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                              int times, float step, float vel_mul,
                              uint32_t site)
{
    int32_t dust_type;
    int i;
    int rc;
    tr_tick_vec2_t dust_pos;

    dust_type = tr_f32_to_i32(proj->ai[0]);
    for (i = 0; i < times; i++) {
        /* Projectile.cs 30183: position + velocity / num2 * num3.
         * Kill 50789-50790 uses position with no velocity offset (step=0). */
        dust_pos.x = proj->position.x + proj->velocity.x / 4.0f * (float)i * step;
        dust_pos.y = proj->position.y + proj->velocity.y / 4.0f * (float)i * step;
        rc = style184_one_dust(sim, dust_pos, vel_mul, dust_type, site);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_184_kill_visuals(tr_tick_sim_t *sim,
                                            tr_tick_projectile_t *proj)
{
    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 184 Kill has no sim");
    if (!tr_projectile_style184_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Kill aiStyle 184 type=%d Projectile.cs 50785",
                                (int)proj->type);
    }

    /* Projectile.cs 50785-50801. PlaySound skipped under dedServ.
     * 20 NewDust calls at position; off-screen culls before RNG.
     * Dummy slot: Next(3) may set noGravity, then velocity *= 0.8. */
    return style184_dust_loop(sim, proj, 20, 0.0f, 0.8f, 50792u);
}

int tr_projectile_ai_style_184(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int32_t my;
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 184 has no sim");
    if (!tr_projectile_style184_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 184 type=%d Projectile.cs 30165",
                                (int)proj->type);
    }

    /* Projectile.cs 30167. */
    proj->owner = 255;

    /* Projectile.cs 30168-30169. */
    my = sim->world.my_player;
    if (my < 0 || my >= TR_TICK_SIM_PLAYER_CAP) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_184 myPlayer=%d Projectile.cs 30168",
                                (int)my);
    }
    if (sim->players[my].unlocked_biome_torches)
        proj->damage = 0;

    /* Projectile.cs 30171-30174. PlaySound skipped under Main.dedServ. */
    if (proj->local_ai[0] == 0.0f)
        proj->local_ai[0] = 1.0f;

    /* Projectile.cs 30176-30179. */
    if (proj->ai[1] > 0.0f)
        proj->ai[1] -= vel_len(proj->velocity);
    else
        proj->tile_collide = 1;

    /* Projectile.cs 30181-30193. Four NewDust steps along velocity. */
    rc = style184_dust_loop(sim, proj, 4, 1.0f, 0.3f, 30186u);
    if (rc != TR_TICK_OK)
        return rc;
    return TR_TICK_OK;
}
