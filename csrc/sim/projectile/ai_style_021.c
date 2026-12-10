/* Exact port of Projectile.VanillaAI aiStyle 21 (ProjAIStyleID.MusicNote).
 * Oracle: Projectile.cs 19022-19036 inline body, OnTileCollide 14905-14910,
 * Kill dust 54717-54721. Census ai_styles.json projectile style=21.
 *
 * Supported types: 76, 77, 78 (Magical Harp notes). Other style-21 types
 * fail closed. Lighting.AddLight returns under TerraRL_Headless before any
 * work. Dust.NewDust screen-culls before RNG; the Next(3) before NewDust
 * still runs. SoundEngine is skipped under Main.dedServ.
 */

#include "terraria/npc/combat.h"
#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"

#include <string.h>

static const int32_t k_style21_types[] = { 76, 77, 78 };

int tr_projectile_style21_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style21_types) / sizeof(k_style21_types[0]); i++) {
        if (k_style21_types[i] == type)
            return 1;
    }
    return 0;
}

static int note_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int rc;

    /* Projectile.cs 19025-19029. Next(3) always runs. NewDust type 27 is
     * presentation; off-screen culls before RNG. */
    if (tr_rng_next_max(&sim->main_rand, 3, 19025u) != 0)
        return TR_TICK_OK;
    {
        int32_t ds = 6000;

        rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                             proj->height, 27, 0.0f, 0.0f, 80, 0, 0, 0, 0, 1.0f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 0.2f, 0.2f);
    }
    return rc;
}

int tr_projectile_ai_style_021(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 21 has no sim");
    if (!tr_projectile_style21_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 21 type=%d Projectile.cs 19022",
                                (int)proj->type);
    }

    /* Projectile.cs 19023-19024. */
    proj->rotation = proj->velocity.x * 0.1f;
    proj->sprite_direction = -proj->direction;

    rc = note_dust(sim, proj);
    if (rc != TR_TICK_OK)
        return rc;

    /* Projectile.cs 19032-19035. PlaySound skipped under Main.dedServ. */
    if (proj->ai[1] == 1.0f) {
        proj->ai[1] = 0.0f;
        sim->world.music_pitch = proj->ai[0];
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_021_on_tile_collide(tr_tick_sim_t *sim,
                                               tr_tick_projectile_t *proj,
                                               tr_tick_vec2_t last)
{
    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG,
                                "aiStyle 21 collide has no sim");
    if (!tr_projectile_style21_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented OnTileCollide aiStyle 21 type=%d Projectile.cs 14905",
                                (int)proj->type);
    }

    /* Projectile.cs 14905-14910. 0f - v so +0 stays +0. */
    if (proj->velocity.x != last.x)
        proj->velocity.x = 0.0f - last.x;
    if (proj->velocity.y != last.y)
        proj->velocity.y = 0.0f - last.y;
    return TR_TICK_OK;
}

int tr_projectile_style21_kill_visual(tr_tick_sim_t *sim,
                                      tr_tick_projectile_t *proj)
{
    int n;
    int rc;

    /* Projectile.cs 54717-54721. Five NewDust(type 27) then noGravity.
     * Off-screen culls before RNG. */
    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 21 Kill has no sim");
    for (n = 0; n < 5; n++) {
        int32_t ds = 6000;

        rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                             proj->height, 27, 0.0f, 0.0f, 80, 0, 0, 0, 0, 1.5f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}
