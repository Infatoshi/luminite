/* Exact port of Projectile.VanillaAI aiStyle 29 (ProjAIStyleID.GemStaffBolt).
 * Oracle: Projectile.cs 19631-19812 inline body. Census ai_styles.json
 * projectile style=29. Kill visuals at Projectile.cs 54648-54658.
 *
 * Supported types: 121-126 (Amethyst Bolt through Diamond Bolt). Other
 * census types (521, 522, 597, 619, 620, 731) fail closed. Dust.NewDust
 * screen-culls before RNG; PlaySound and Lighting.AddLight are skipped
 * under Main.dedServ / TerraRL_Headless.
 */

#include "terraria/projectile/projectile_ai.h"
#include "terraria/npc/combat.h"

#include "terraria/numeric.h"
#include "terraria/npc/combat.h"
#include "terraria/projectile/projectile.h"
#include "terraria/tick_checkpoint.h"


static const int32_t k_style29_types[] = { 121, 122, 123, 124, 125, 126 };

int tr_projectile_style29_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style29_types) / sizeof(k_style29_types[0]); i++) {
        if (k_style29_types[i] == type)
            return 1;
    }
    return 0;
}

static int style29_dust_loop(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                             int times, float scale_mul, float vel_mul, float sx, float sy)
{
    /* Dust.NewDust(position, width, height, type - 121 + 86, sx, sy, 50,
     * default, 1.2f), noGravity, scale *= scale_mul, velocity *= vel_mul
     * (Projectile.cs 19798-19802 / 54651-54657). */
    int32_t dtype = proj->type == 597 ? 262 : proj->type - 121 + 86;
    int i;
    int rc;

    for (i = 0; i < times; i++) {
        int32_t slot = 6000;
        rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width, proj->height,
                             dtype, sx, sy, 50, 0, 0, 0, 0, 1.2f, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        (void)tr_npc_dust_set_bool(sim, slot, "noGravity", 1);
        if (scale_mul != 1.0f)
            (void)tr_npc_dust_set_f32(sim, slot, "scale",
                                      tr_npc_dust_get_scale(sim, slot) * scale_mul);
        (void)tr_npc_dust_scale_velocity(sim, slot, vel_mul, vel_mul);
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_029_kill_visuals(tr_tick_sim_t *sim,
                                            tr_tick_projectile_t *proj)
{
    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 29 Kill has no sim");
    if (!tr_projectile_style29_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Kill aiStyle 29 type=%d Projectile.cs 54648",
                                (int)proj->type);
    }

    /* Projectile.cs 54648-54658. PlaySound skipped under dedServ.
     * 15 NewDust calls with oldVelocity; off-screen culls before RNG.
     * Dummy slot: noGravity, scale *= 1.25, velocity *= 0.5. */
    return style29_dust_loop(sim, proj, 15, 1.25f, 0.5f, proj->old_velocity.x,
                             proj->old_velocity.y);
}

int tr_projectile_ai_style_029(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 29 has no sim");
    if (!tr_projectile_style29_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 29 type=%d Projectile.cs 19632",
                                (int)proj->type);
    }

    /* Projectile.cs 19633-19794: types 619, 620, 521, 522, 731. Types
     * 121-126 take the default arm at 19795. */

    /* Projectile.cs 19795-19810. Dust type is type-121+86; unused after
     * the screen cull. PlaySound skipped under dedServ. */
    rc = style29_dust_loop(sim, proj, 2, 1.0f, 0.3f, proj->velocity.x, proj->velocity.y);
    if (rc != TR_TICK_OK)
        return rc;
    if (proj->ai[1] == 0.0f)
        proj->ai[1] = 1.0f;
    return TR_TICK_OK;
}
