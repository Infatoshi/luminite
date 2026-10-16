/* Exact port of Projectile.VanillaAI aiStyle 94 (coin portal, type 518).
 * Oracle: Projectile.cs 25157-25223 inline body. A pot whose luck roll
 * hits zero spawns it (WorldGen.cs 41140); it rains gold coins.
 * Dust.NewDust screen-culls before RNG; the RotatedByRandom draws that
 * build the dust offset still run, and the culled dummy slot takes the
 * position and velocity writes. Lighting is presentation. */

#include "terraria/light.h"
#include "terraria/rotate.h"
#include "terraria/dust_cull.h"
#include "terraria/projectile/projectile_ai.h"

#include "terraria/item/item.h"
#include "terraria/npc/combat.h"
#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"

#include <math.h>

int tr_projectile_style94_supported_type(int32_t type)
{
    return type == 518;
}

/* Vector2.UnitY.RotatedByRandom(2*pi): Utils.cs 988 then RotatedBy 966. */
static void unit_y_rotated_by_random(tr_tick_sim_t *sim, uint32_t site,
                                     float *x, float *y)
{
    /* Vector2.UnitY.RotatedByRandom(2pi). Utils.cs 988 (include/terraria/rotate.h). */
    tr_tick_vec2_t r = tr_rotated_by_random(sim, 0.0f, 1.0f, 6.2831854820251465, site);

    *x = r.x;
    *y = r.y;
}

int tr_projectile_ai_style_094(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    float cx;
    float cy;
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI style 94 has no sim");
    if (!tr_projectile_style94_supported_type(proj->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI style 94 type=%d Projectile.cs 25157",
                                (int)proj->type);

    /* Projectile.cs 25158-25162. */
    if (++proj->frame_counter >= 4) {
        proj->frame_counter = 0;
        if (++proj->frame >= sim->world.proj_frames[proj->type])
            proj->frame = 0;
    }
    proj->ai[0] += 1.0f;
    if (proj->ai[0] <= 40.0f) {
        proj->alpha -= 5;
        if (proj->alpha < 0)
            proj->alpha = 0;
        proj->velocity.x *= 0.85f;
        proj->velocity.y *= 0.85f;
        if (proj->ai[0] == 40.0f) {
            int32_t k;
            proj->net_update = 1;
            k = tr_rng_next_max(&sim->main_rand, 3, 25172u);
            if (k == 0)
                proj->ai[1] = 10.0f;
            else if (k == 1)
                proj->ai[1] = 15.0f;
            else
                proj->ai[1] = 30.0f;
        }
    } else if (proj->ai[0] <= 60.0f) {
        proj->velocity.x = 0.0f;
        proj->velocity.y = 0.0f;
        if (proj->ai[0] == 60.0f)
            proj->net_update = 1;
    } else if (proj->ai[0] <= 210.0f) {
        if (sim->world.net_mode != 1 && (proj->local_ai[0] += 1.0f) >= proj->ai[1]) {
            int32_t slot = -1;
            proj->local_ai[0] = 0.0f;
            cx = proj->position.x + (float)(proj->width / 2);
            cy = proj->position.y + (float)(proj->height / 2);
            rc = tr_item_new_item(sim, tr_f32_to_i32(cx), tr_f32_to_i32(cy), 0, 0, 73, 1,
                                  -1, &slot);
            if (rc != TR_TICK_OK)
                return rc;
            if (slot >= 0 && slot < TR_TICK_SIM_ITEM_CAP) {
                float ux;
                float uy;
                float f;
                unit_y_rotated_by_random(sim, 25196u, &ux, &uy);
                f = (float)tr_rng_next_double(&sim->main_rand, 25196u) * 0.5f + 0.5f;
                sim->items[slot].velocity.x = ux * 3.0f * f - 0.0f;
                sim->items[slot].velocity.y = uy * 2.0f * f - 1.0f;
            }
        }
        if (proj->ai[0] == 210.0f)
            proj->net_update = 1;
    } else {
        proj->scale -= 1.0f / 30.0f;
        proj->alpha += 15;
        if (proj->ai[0] == 239.0f)
            proj->net_update = 1;
        if (proj->ai[0] == 240.0f) {
            rc = tr_projectile_kill(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }

    /* Projectile.cs 25210-25216. */
    if (proj->alpha < 90 && tr_rng_next_max(&sim->main_rand, 3, 25210u) == 0) {
        float hx = (float)proj->width * proj->scale * 0.85f / 2.0f;
        float hy = (float)proj->height * proj->scale * 0.85f / 2.0f;
        float ux;
        float uy;
        int32_t ds = 6000;
        cx = proj->position.x + (float)(proj->width / 2);
        cy = proj->position.y + (float)(proj->height / 2);
        unit_y_rotated_by_random(sim, 25212u, &ux, &uy);
        ux *= hx;
        uy *= hy;
        rc = tr_npc_dust_new(sim, cx + ux, cy + uy, 0, 0, 246, 0.0f, 0.0f, 0, 0, 0,
                             0, 0, 1.0f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_vec2(sim, ds, "position", cx + ux, cy + uy);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_vec2(sim, ds, "velocity", 0.0f, 0.0f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    {
        /* Projectile.cs 25220-25223. */
        float num818 = 0.8f, num819 = 0.70980394f, num820 = 24.0f / 85.0f;
        return tr_light_add_center(sim, proj->position.x, proj->position.y, proj->width, proj->height, num818 * 0.3f, num819 * 0.3f, num820 * 0.3f);
    }
}
