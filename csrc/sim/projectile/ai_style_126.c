/* Exact port of Projectile.VanillaAI aiStyle 126 (geyser jets).
 * Oracle: Projectile.cs 28053-28219.
 *
 * Supported type: Geyser trap 654. Type 670 (spawns child jets) fails
 * closed. Sound is presentation. Dust goes through tr_npc_dust_new; the
 * int customData (0 / 1) drives Dust.cs 544-560.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/collision_tile.h"
#include "terraria/npc/combat.h"
#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tile_collision.h"
#include "terraria/world/dust_update.h"

#include <math.h>
#include <string.h>

int tr_projectile_style126_supported_type(int32_t type)
{
    return type == 654 || type == 670;
}

static int solid_at(tr_tick_sim_t *sim, float x, float y, int32_t w, int32_t h)
{
    tr_collision_ctx_t ctx;
    tr_vec2_t p;

    memset(&ctx, 0, sizeof(ctx));
    ctx.world = &sim->ck->world;
    ctx.max_tiles_x = sim->world.max_tiles_x;
    ctx.max_tiles_y = sim->world.max_tiles_y;
    p.x = x;
    p.y = y;
    return tr_collision_solid_collision(&ctx, p, w, h);
}

static float nf(tr_tick_sim_t *sim, uint32_t site)
{
    return (float)tr_rng_next_double(&sim->main_rand, site);
}

static int set_custom(tr_tick_sim_t *sim, int32_t ds, int32_t num1021)
{
    tr_world_dust_custom_set(sim, ds, num1021 ? TR_DUST_CUSTOM_INT1 : TR_DUST_CUSTOM_INT0);
    return TR_TICK_OK;
}

static int jet_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj, float x, float y,
                    int32_t w, int32_t h, int32_t num1020, int32_t num1021, float mx, float my,
                    int set_pos, uint32_t site)
{
    /* SelectRandom(6, 259, 158) dust: the 60-burst / 9-trail loops
     * (Projectile.cs 28140-28175) and the column sparks (28207-28218). */
    static const int32_t k_t[3] = { 6, 259, 158 };
    int32_t dt = k_t[tr_rng_next_max(&sim->main_rand, 3, site)];
    int32_t ds = 6000;
    float vx, vy;
    int rc = tr_npc_dust_new(sim, x, y, w, h, dt, 0.0f, -2.5f * (float)(-num1020), 0, 0, 0, 0,
                             0, 1.0f, &ds);

    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_i32(sim, ds, "alpha", 200);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
    if (rc != TR_TICK_OK)
        return rc;
    vx *= mx;
    vy *= my;
    if (set_pos)
        vy += (float)(2 * num1020);
    rc = tr_npc_dust_set_vec2(sim, ds, "velocity", vx, vy);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_scale_plus(sim, ds, nf(sim, site));
    if (rc != TR_TICK_OK)
        return rc;
    if (set_pos) {
        rc = tr_npc_dust_set_vec2(sim, ds, "position",
                                  proj->position.x + (float)(proj->width / 2),
                                  proj->position.y + (float)(proj->height / 2)
                                      + (float)proj->height * 0.5f * (float)(-num1020));
        if (rc != TR_TICK_OK)
            return rc;
        set_custom(sim, ds, num1021);
        if (num1020 == -1 && tr_rng_next_max(&sim->main_rand, 4, site) != 0) {
            rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "velocity", vx, vy - 0.2f);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else {
        if (num1020 == -1 && tr_rng_next_max(&sim->main_rand, 4, site) != 0) {
            rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "velocity", vx, vy - 0.2f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        set_custom(sim, ds, num1021);
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_126(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int32_t num1020, num1021, i;
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI style 126 has no sim");
    if (!tr_projectile_style126_supported_type(proj->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI style 126 type=%d Projectile.cs 28053",
                                (int)proj->type);
    num1020 = proj->velocity.y > 0.0f ? 1 : proj->velocity.y < 0.0f ? -1 : 0;
    num1021 = num1020 != -1 ? 1 : 0;

    if (proj->ai[0] == 0.0f) {
        /* Projectile.cs 28056-28075. */
        tr_vec2_t wp;

        wp.x = proj->position.x;
        wp.y = proj->position.y + (float)(num1020 == -1 ? proj->height - 20 : 0);
        if (!solid_at(sim, proj->position.x,
                      proj->position.y + (float)(num1020 == -1 ? proj->height - 48 : 0),
                      proj->width, 48)
            && !tr_tick_wet_collision(sim, wp, proj->width, 20)) {
            proj->velocity.x = 0.0f;
            proj->velocity.y = (float)num1020 * 0.001f;
            proj->ai[0] = 1.0f;
            proj->ai[1] = 0.0f;
            proj->time_left = 60;
        }
        proj->ai[1] += 1.0f;
        if (proj->ai[1] >= 60.0f) {
            rc = tr_projectile_kill(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
        for (i = 0; i < 3; i++) {
            int32_t ds = 6000;
            float c = (float)cos((double)proj->rotation), s = (float)sin((double)proj->rotation);
            float oy = (float)(-proj->height / 2);
            float rx = 0.0f + (0.0f * c - oy * s), ry = 0.0f + (0.0f * s + oy * c);

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 31, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "scale",
                                         0.1f + (float)tr_rng_next_max(&sim->main_rand, 5, 28068u)
                                             * 0.1f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "fadeIn",
                                         1.5f + (float)tr_rng_next_max(&sim->main_rand, 5, 28069u)
                                             * 0.1f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(
                    sim, ds, "position", proj->position.x + (float)(proj->width / 2) + rx * 1.1f,
                    proj->position.y + (float)(proj->height / 2) + ry * 1.1f);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if (proj->ai[0] != 1.0f)
        return TR_TICK_OK;

    /* Projectile.cs 28078-28098. */
    proj->velocity.x = 0.0f;
    proj->velocity.y = (float)(proj->velocity.y > 0.0f ? 1 : proj->velocity.y < 0.0f ? -1 : 0)
        * 0.001f;
    if (num1020 != 0) {
        int32_t num1024 = 16, num1025 = 320;

        /* Ogre stomps 670: the jet shortens with the sibling offset.
         * Projectile.cs 28084-28086. */
        if (proj->type == 670)
            num1025 -= (int32_t)(proj->local_ai[1] < 0.0f ? -proj->local_ai[1]
                                                          : proj->local_ai[1])
                * 64;
        for (; num1024 < num1025
               && !solid_at(sim, proj->position.x,
                            proj->position.y
                                + (float)(num1020 == -1 ? proj->height - num1024 - 16 : 0),
                            proj->width, num1024 + 16);
             num1024 += 16) {
        }
        if (num1020 == -1) {
            proj->position.y += (float)proj->height;
            proj->height = num1024;
            proj->position.y -= (float)num1024;
        } else {
            proj->height = num1024;
        }
    }
    proj->ai[1] += 1.0f;
    if (proj->type == 670 && proj->owner == sim->world.my_player && proj->ai[1] == 12.0f
        && proj->local_ai[1] < 3.0f && proj->local_ai[1] > -3.0f) {
        /* Ogre stomps split: two children at localAI[1] 0, then one per
         * sibling stepping away from the sign. Projectile.cs 28101-28113. */
        int32_t slot = -1;

        if (proj->local_ai[1] == 0.0f) {
            rc = tr_projectile_new(sim, proj->position.x + (float)(proj->width / 2)
                                   - 50.0f,
                                   proj->position.y + (float)proj->height - 10.0f, 0.0f, -1.0f,
                                   proj->type, proj->damage, proj->knock_back, proj->owner,
                                   0.0f, 0.0f, 0.0f, &slot);
            if (rc != TR_TICK_OK)
                return rc;
            if (slot >= 0 && slot < TR_TICK_SIM_PROJECTILE_CAP)
                sim->projectiles[slot].local_ai[1] = proj->local_ai[1] - 1.0f;
            rc = tr_projectile_new(sim, proj->position.x + (float)(proj->width / 2)
                                   + 50.0f,
                                   proj->position.y + (float)proj->height - 10.0f, 0.0f, -1.0f,
                                   proj->type, proj->damage, proj->knock_back, proj->owner,
                                   0.0f, 0.0f, 0.0f, &slot);
            if (rc != TR_TICK_OK)
                return rc;
            if (slot >= 0 && slot < TR_TICK_SIM_PROJECTILE_CAP)
                sim->projectiles[slot].local_ai[1] = proj->local_ai[1] + 1.0f;
        } else {
            int32_t num1027 = proj->local_ai[1] < 0.0f ? -1 : 1;

            rc = tr_projectile_new(sim, proj->position.x + (float)(proj->width / 2)
                                   + (float)(50 * num1027),
                                   proj->position.y + (float)proj->height - 10.0f, 0.0f, -1.0f,
                                   proj->type, proj->damage, proj->knock_back, proj->owner,
                                   0.0f, 0.0f, 0.0f, &slot);
            if (rc != TR_TICK_OK)
                return rc;
            if (slot >= 0 && slot < TR_TICK_SIM_PROJECTILE_CAP)
                sim->projectiles[slot].local_ai[1] = proj->local_ai[1] + (float)num1027;
        }
    }
    if (proj->ai[1] >= 60.0f) {
        rc = tr_projectile_kill(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (proj->local_ai[0] == 0.0f) {
        /* Projectile.cs 28123-28140. */
        proj->local_ai[0] = 1.0f;
        for (i = 0; i < 60; i++) {
            rc = jet_dust(sim, proj, proj->position.x, proj->position.y, proj->width,
                          proj->height, num1020, num1021, 0.3f, 2.0f, 1, 28125u);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if (num1020 == 1) {
        /* Projectile.cs 28143-28158. */
        for (i = 0; i < 9; i++) {
            rc = jet_dust(sim, proj, proj->position.x, proj->position.y, proj->width,
                          proj->height, num1020, num1021, 0.3f, 2.0f, 1, 28145u);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    {
        /* Projectile.cs 28160-28218. */
        int32_t num1035 = (int32_t)(proj->ai[1] / 60.0f * (float)proj->height) * 3;
        float v162x, v162y, v163y;
        float cx = proj->position.x + (float)(proj->width / 2);
        float cy = proj->position.y + (float)(proj->height / 2);

        if (num1035 > proj->height)
            num1035 = proj->height;
        v162x = proj->position.x;
        v162y = proj->position.y + (float)(num1020 == -1 ? proj->height - num1035 : 0);
        v163y = proj->position.y + (float)(num1020 == -1 ? proj->height : 0);
        for (i = 0; i < 6; i++) {
            int32_t ds = 6000;
            float vx, vy, px, py;

            if (!(tr_rng_next_max(&sim->main_rand, 3, 28169u) < 2))
                continue;
            rc = tr_npc_dust_new(sim, v162x, v162y, proj->width, num1035, 6, 0.0f, 0.0f, 90, 0,
                                 0, 0, 0, 2.5f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 1.0f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_get_vec2(sim, ds, "position", &px, &py);
            if (rc != TR_TICK_OK)
                return rc;
            if (vy > 0.0f)
                vy *= -1.0f;
            if (tr_rng_next_max(&sim->main_rand, 6, 28175u) < 3) {
                py = py + (v163y - py) * 0.5f;
                vx *= 5.0f;
                vy *= 5.0f;
                vy -= 3.0f;
                px = cx;
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 0);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 0.4f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_scale_mul(sim, ds, 0.3f);
                if (rc != TR_TICK_OK)
                    return rc;
            } else {
                /* DirectionFrom(pos) = Normalize(Center - pos) * |v| * 0.25. */
                float dx = cx - px, dy = cy - py;
                float len = (float)sqrt((double)(vx * vx + vy * vy));
                float inv = 1.0f / (float)sqrt((double)(dx * dx + dy * dy));

                vx = dx * inv * len * 0.25f;
                vy = dy * inv * len * 0.25f;
            }
            vy *= (float)(-num1020);
            rc = tr_npc_dust_set_vec2(sim, ds, "position", px, py);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "velocity", vx, vy);
            if (rc != TR_TICK_OK)
                return rc;
            set_custom(sim, ds, num1021);
        }
        for (i = 0; i < 6; i++) {
            if (nf(sim, 28205u) < 0.5f)
                continue;
            rc = jet_dust(sim, proj, v162x, v162y, proj->width, num1035, num1020, num1021, 0.6f,
                          1.5f, 0, 28207u);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    return TR_TICK_OK;
}
