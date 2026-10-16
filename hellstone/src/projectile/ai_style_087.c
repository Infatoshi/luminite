/* Exact port of Projectile.VanillaAI aiStyle 87 (ProjAIStyleID.CursedFlameWall).
 * Oracle: Projectile.cs 24438-24467 inline body. Kill has no type-482 visual
 * arm (Projectile.cs 50708-57404). Census ai_styles.json projectile style=87
 * type 482 (Clinger Staff wall). Other style-87 types fail closed.
 *
 * Dust.NewDust is real. Sound and lighting
 * are not in this body. Duplicate-wall Kill runs only when owner is
 * Main.myPlayer.
 */

#include "terraria/npc/combat.h"
#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/tick_checkpoint.h"

#include <string.h>

static const int32_t k_style87_types[] = { 482 };

int tr_projectile_style87_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style87_types) / sizeof(k_style87_types[0]); i++) {
        if (k_style87_types[i] == type)
            return 1;
    }
    return 0;
}

static int wall_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj, float num755)
{
    int32_t num756;
    int rc;

    /* Projectile.cs 24456-24466. */
    for (num756 = 0; (float)num756 < num755; num756++) {
        int32_t ds = 6000;

        rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                             proj->height, 75, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.0f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 0.5f, 0.5f);
        if (rc == TR_TICK_OK) {
            float vx;
            float vy;

            rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "velocity", vx, vy - 0.5f);
        }
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "scale", 1.4f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_add_position(sim, ds, 6.0f, -2.0f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_087(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_tick_player_t *pl;
    float wall_cx;
    float player_cx;
    float num755;
    int32_t i;
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 87 has no sim");
    if (!tr_projectile_style87_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 87 type=%d Projectile.cs 24438",
                                (int)proj->type);
    }

    /* Projectile.cs 24439-24440. */
    proj->position.y = proj->ai[0];
    proj->height = tr_f32_to_i32(proj->ai[1]);

    /* Projectile.cs 24441-24446. Entity.Center uses integer half-size. */
    if (proj->owner < 0 || proj->owner >= TR_TICK_SIM_PLAYER_CAP) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 87 owner=%d Projectile.cs 24441",
                                (int)proj->owner);
    }
    pl = &sim->players[proj->owner];
    wall_cx = proj->position.x + (float)(proj->width / 2);
    player_cx = pl->position.x + (float)(pl->width / 2);
    if (wall_cx > player_cx)
        proj->direction = 1;
    else
        proj->direction = -1;

    /* Projectile.cs 24446. */
    proj->velocity.x = (float)proj->direction * 1e-6f;

    /* Projectile.cs 24447-24454. */
    if (proj->owner == sim->world.my_player) {
        for (i = 0; i < TR_TICK_CS_MAX_PROJECTILES; i++) {
            tr_tick_projectile_t *other;
            if (i >= sim->projectile_count)
                break;
            other = &sim->projectiles[i];
            if (other->active && i != proj->who_am_i && other->type == proj->type
                && other->owner == proj->owner
                && other->time_left > proj->time_left) {
                rc = tr_projectile_kill(sim, proj);
                if (rc != TR_TICK_OK)
                    return rc;
                return TR_TICK_OK;
            }
        }
    }

    /* Projectile.cs 24456-24466. */
    num755 = (float)(proj->width * proj->height) * 0.0045f;
    return wall_dust(sim, proj, num755);
}
