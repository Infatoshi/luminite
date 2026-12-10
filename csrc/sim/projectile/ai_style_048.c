/* Exact port of Projectile.VanillaAI aiStyle 48 (ProjAIStyleID.Ray).
 * Oracle: Projectile.cs 21110-21205 inline body, OnTileCollide 14736-14745
 * (types 290 and 294 bounce; 255, 260, 433 take the default Kill at
 * 15123-15126). Census ai_styles.json projectile style=48.
 *
 * Supported types: 255 (Crystal Vile Shard shard), 260 (Heat Ray), 290
 * (Shadowbeam hostile), 294 (Shadowbeam friendly), 433 (Nebula Arcanum
 * shot). Other style-48 types fail closed. Dust.NewDust screen-culls
 * before its own RNG (Dust.cs 161-165); callers still write Main.dust[6000]
 * and draw Main.rand.Next(70, 110) for scale. PlaySound is skipped under
 * Main.dedServ. Lighting.AddLight is ProjLight in Update, presentation.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/npc/combat.h"
#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tick_checkpoint.h"

#include <string.h>

static const int32_t k_style48_types[] = { 255, 260, 290, 294, 433 };

int tr_projectile_style48_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style48_types) / sizeof(k_style48_types[0]); i++) {
        if (k_style48_types[i] == type)
            return 1;
    }
    return 0;
}

static int style48_one_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                            tr_tick_vec2_t pos, int dust_type, int add_center,
                            int tint, uint32_t site)
{
    /* Dust.NewDust(vector, 1, 1, dust_type) (160 for 255 and 433, 173 for
     * 290 and 294, 162 for 260); position = vector [+ (width / 2,
     * height / 2)]; [Color.LimeGreen / CornflowerBlue]; scale =
     * Next(70, 110) * 0.013; velocity *= 0.2. Projectile.cs 21115-21146. */
    int32_t ds = 6000;
    float px = pos.x, py = pos.y;
    int rc = tr_npc_dust_new(sim, pos.x, pos.y, 1, 1, dust_type, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);

    if (add_center) {
        px += (float)(proj->width / 2);
        py += (float)(proj->height / 2);
    }
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_vec2(sim, ds, "position", px, py);
    if (rc == TR_TICK_OK && tint) {
        if (tr_rng_next_max(&sim->main_rand, 2, site) == 0)
            rc = tr_npc_dust_set_color(sim, ds, "color", 50, 205, 50, 255);
        else
            rc = tr_npc_dust_set_color(sim, ds, "color", 100, 149, 237, 255);
    }
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_f32(sim, ds, "scale",
                                 (float)tr_rng_next_range(&sim->main_rand, 70, 110, site) * 0.013f);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_scale_velocity(sim, ds, 0.2f, 0.2f);
    return rc;
}

static int style48_dust_trail(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                              int times, float step, int dust_type, int add_center,
                              int tint, uint32_t site)
{
    int i;
    int rc;
    tr_tick_vec2_t pos;

    for (i = 0; i < times; i++) {
        pos.x = proj->position.x - proj->velocity.x * ((float)i * step);
        pos.y = proj->position.y - proj->velocity.y * ((float)i * step);
        proj->alpha = 255;
        rc = style48_one_dust(sim, proj, pos, dust_type, add_center, tint, site);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_048_on_tile_collide(tr_tick_sim_t *sim,
                                               tr_tick_projectile_t *proj,
                                               tr_tick_vec2_t last)
{
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 48 OnTileCollide has no sim");
    if (!tr_projectile_style48_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented OnTileCollide aiStyle 48 type=%d Projectile.cs 14736",
                                (int)proj->type);
    }

    if (proj->type == 290 || proj->type == 294) {
        /* Projectile.cs 14736-14745. 0f - v keeps +0. */
        if (proj->velocity.x != last.x) {
            proj->position.x += proj->velocity.x;
            proj->velocity.x = 0.0f - last.x;
        }
        if (proj->velocity.y != last.y) {
            proj->position.y += proj->velocity.y;
            proj->velocity.y = 0.0f - last.y;
        }
        return TR_TICK_OK;
    }

    /* Types 255, 260, 433: default Kill. Projectile.cs 15123-15126. */
    proj->position.x += proj->velocity.x;
    proj->position.y += proj->velocity.y;
    rc = tr_projectile_kill(sim, proj);
    if (rc != TR_TICK_OK)
        return rc;
    return TR_TICK_OK;
}

int tr_projectile_ai_style_048(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 48 has no sim");
    if (!tr_projectile_style48_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 48 type=%d Projectile.cs 21112",
                                (int)proj->type);
    }

    if (proj->type == 255) {
        /* Projectile.cs 21112-21126. Early return from VanillaAI. */
        return style48_dust_trail(sim, proj, 4, 0.25f, 160, 1, 0, 21117u);
    }

    if (proj->type == 433) {
        /* Projectile.cs 21129-21148. Early return from VanillaAI. */
        return style48_dust_trail(sim, proj, 2, 0.25f, 160, 1, 1, 21134u);
    }

    if (proj->type == 290) {
        /* Projectile.cs 21151-21169. PlaySound skipped under dedServ. */
        if (proj->local_ai[0] == 0.0f) {
            /* SoundEngine.PlaySound(SoundID.Item8). SoundEngine.cs 87. */
        }
        proj->local_ai[0] += 1.0f;
        if (proj->local_ai[0] > 3.0f) {
            rc = style48_dust_trail(sim, proj, 3, 0.3334f, 173, 0, 0, 21161u);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }

    if (proj->type == 294) {
        /* Projectile.cs 21172-21187. Early return from VanillaAI. */
        proj->local_ai[0] += 1.0f;
        if (proj->local_ai[0] > 9.0f) {
            rc = style48_dust_trail(sim, proj, 4, 0.25f, 173, 0, 0, 21179u);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }

    /* Type 260 Heat Ray. Projectile.cs 21190-21204. No early return. */
    proj->local_ai[0] += 1.0f;
    if (proj->local_ai[0] > 3.0f) {
        rc = style48_dust_trail(sim, proj, 4, 0.25f, 162, 1, 0, 21196u);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}
