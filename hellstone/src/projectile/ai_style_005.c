/* Exact port of Projectile.VanillaAI aiStyle 5 (ProjAIStyleID.FallingStar).
 * Oracle: Projectile.cs 17707-17867. Census ai_styles.json projectile style=5
 * method=inline. Types 9 (Starfury star) and 12 (Falling Star). Other style-5
 * types fail closed. Dust/gore/sound: netMode is 0 so Dust.NewDust still
 * screen-culls before RNG; Gore.NewGore consumes Next after a free slot;
 * PlaySound is skipped under Main.dedServ.
 */

#include "terraria/rotate.h"
#include "terraria/projectile/projectile_ai.h"

#include "terraria/collision_tile.h"
#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/npc/combat.h"
#include "terraria/rng_stream.h"

#include <math.h>
#include <string.h>

static const int32_t k_style5_types[] = { 9, 12, 92, 503, 723, 724, 725, 726, 955 };

int tr_projectile_style5_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style5_types) / sizeof(k_style5_types[0]); i++) {
        if (k_style5_types[i] == type)
            return 1;
    }
    return 0;
}

static void fill_ctx(tr_tick_sim_t *sim, tr_collision_ctx_t *ctx)
{
    memset(ctx, 0, sizeof(*ctx));
    ctx->world = &sim->ck->world;
    ctx->max_tiles_x = sim->world.max_tiles_x;
    ctx->max_tiles_y = sim->world.max_tiles_y;
}

static int rect_intersects(int32_t ax, int32_t ay, int32_t aw, int32_t ah,
                           int32_t bx, int32_t by, int32_t bw, int32_t bh)
{
    /* XNA Rectangle.Intersects. */
    return ax < bx + bw && bx < ax + aw && ay < by + bh && by < ay + ah;
}

static int star_screen_intersects(const tr_tick_sim_t *sim,
                                  const tr_tick_projectile_t *proj)
{
    /* Projectile.cs 17799-17800 / 17843-17844. Utils.CenteredRectangle of
     * screenPosition + screenSize/2 with size screenSize + (400,400). */
    float cx;
    float cy;
    float sx;
    float sy;
    int32_t rx;
    int32_t ry;
    int32_t rw;
    int32_t rh;
    int32_t hx;
    int32_t hy;

    cx = sim->world.screen_position.x + (float)sim->world.screen_width * 0.5f;
    cy = sim->world.screen_position.y + (float)sim->world.screen_height * 0.5f;
    sx = (float)sim->world.screen_width + 400.0f;
    sy = (float)sim->world.screen_height + 400.0f;
    rx = tr_f32_to_i32(cx - sx / 2.0f);
    ry = tr_f32_to_i32(cy - sy / 2.0f);
    rw = tr_f32_to_i32(sx);
    rh = tr_f32_to_i32(sy);
    hx = tr_f32_to_i32(proj->position.x);
    hy = tr_f32_to_i32(proj->position.y);
    return rect_intersects(hx, hy, proj->width, proj->height, rx, ry, rw, rh);
}


int tr_projectile_ai_style_005(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_collision_ctx_t ctx;
    tr_vec2_t pos;
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI style 5 has no sim");
    if (!tr_projectile_style5_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI style 5 type=%d Projectile.cs 17707",
                                (int)proj->type);
    }

    /* Projectile.cs 17709-17710. Kill does not return from VanillaAI. */
    if (!sim->world.remix_world && proj->type == 12 && sim->world.day_time
        && proj->damage == 1000) {
        rc = tr_projectile_kill(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }

    /* Projectile.cs 17712-17731. Type 92 fails closed above. */
    if (proj->type == 503 || proj->type == 723
        || (proj->type >= 724 && proj->type <= 726)) {
        if (proj->position.y + (float)(proj->height / 2) > proj->ai[1])
            proj->tile_collide = 1;
    } else if (proj->type == 92) {
        /* Holy Arrow star. Projectile.cs 17716-17719. */
        if (proj->position.y > proj->ai[1])
            proj->tile_collide = 1;
    } else if (proj->type == 9) {
        /* tileCollide = Bottom.Y >= ai[1]. Entity.cs 129-131. */
        proj->tile_collide = (proj->position.y + (float)proj->height)
            >= proj->ai[1];
    } else {
        fill_ctx(sim, &ctx);
        pos.x = proj->position.x;
        pos.y = proj->position.y;
        if (proj->ai[1] == 0.0f
            && !tr_collision_solid_collision(&ctx, pos, proj->width,
                                             proj->height)) {
            proj->ai[1] = 1.0f;
            proj->net_update = 1;
        }
        if (proj->ai[1] != 0.0f)
            proj->tile_collide = 1;
    }

    /* Projectile.cs 17733-17736. PlaySound skipped under dedServ. */
    if (proj->sound_delay == 0) {
        proj->sound_delay = 20 + tr_rng_next_max(&sim->main_rand, 40, 17734u);
    }

    if (proj->type == 9 || proj->type == 503 || proj->type == 723
        || (proj->type >= 724 && proj->type <= 726)) {
        int32_t num83;

        /* Projectile.cs 17738-17747. */
        proj->alpha -= 15;
        num83 = (proj->type == 9 || proj->type == 503) ? 150 : 100; /* 17752 for the cloak stars */
        if (proj->position.y + (float)(proj->height / 2) >= proj->ai[1])
            num83 = 0;
        if (proj->alpha < num83)
            proj->alpha = num83;
        proj->local_ai[0] += (fabsf(proj->velocity.x) + fabsf(proj->velocity.y))
            * 0.01f * (float)proj->direction;
    } else {
        /* Projectile.cs 17760-17773. Type 12 else arm. */
        if (proj->local_ai[0] == 0.0f)
            proj->local_ai[0] = 1.0f;
        proj->alpha += (int32_t)(25.0f * proj->local_ai[0]);
        if (proj->alpha > 200) {
            proj->alpha = 200;
            proj->local_ai[0] = -1.0f;
        }
        if (proj->alpha < 0) {
            proj->alpha = 0;
            proj->local_ai[0] = 1.0f;
        }
    }

    /* Projectile.cs 17776-17779. Type 503 rotation is fail-closed above. */
    if (proj->type == 503)
        proj->rotation = (float)atan2((double)proj->velocity.y, (double)proj->velocity.x)
            - (float)3.14159265358979323846 / 2.0f;
    else
        proj->rotation += (fabsf(proj->velocity.x) + fabsf(proj->velocity.y))
            * 0.01f * (float)proj->direction;

    if (proj->type == 503) {
        /* Projectile.cs 17781-17796. */
        if (tr_rng_next_max(&sim->main_rand, 16, 17782u) == 0) {
            double rad = tr_random_rotation(sim, 1.5707963705062866, 17783u);
            float c = (float)cos(rad), sn = (float)sin(rad);
            float ux = 0.0f + (1.0f * c - 0.0f * sn), uy = 0.0f + (1.0f * sn + 0.0f * c);
            double r2 = (double)(float)atan2((double)proj->velocity.y, (double)proj->velocity.x);
            float c2 = (float)cos(r2), s2 = (float)sin(r2);
            float vx9 = 0.0f + (ux * c2 - uy * s2), vy9 = 0.0f + (ux * s2 + uy * c2);
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 58, proj->velocity.x * 0.5f,
                                 proj->velocity.y * 0.5f, 150, 0, 0, 0, 0, 1.2f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "velocity", vx9 * 0.66f, vy9 * 0.66f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(
                    sim, ds, "position", proj->position.x + (float)(proj->width / 2) + vx9 * 12.0f,
                    proj->position.y + (float)(proj->height / 2) + vy9 * 12.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (tr_rng_next_max(&sim->main_rand, 48, 17788u) == 0) {
            int32_t gs = -1;
            float gx, gy;

            rc = tr_npc_gore_new(sim, proj->position.x + (float)(proj->width / 2),
                                 proj->position.y + (float)(proj->height / 2),
                                 proj->velocity.x * 0.2f, proj->velocity.y * 0.2f, 16, 1.0f,
                                 &gs);
            if (rc == TR_TICK_OK && gs >= 0) {
                rc = tr_npc_gore_get_vec2(sim, gs, "velocity", &gx, &gy);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_gore_set_vec2(sim, gs, "velocity",
                                              gx * 0.66f + proj->velocity.x * 0.3f,
                                              gy * 0.66f + proj->velocity.y * 0.3f);
            }
            if (rc != TR_TICK_OK)
                return rc;
        }
    }

    if (proj->type == 12 || proj->type == 955) {
        /* Projectile.cs 17798-17810. */
        if (star_screen_intersects(sim, proj)) {
            if (tr_rng_next_max(&sim->main_rand, 6, 17800u) == 0) {
                /* Utils.SelectRandom(Main.rand, 16, 17, 17, 17); the tenth
                 * anniversary draw replaces it with 16, 16, 16, 17. */
                static const int32_t k_star[4] = { 16, 17, 17, 17 };
                static const int32_t k_star10[4] = { 16, 16, 16, 17 };
                int32_t num87 = k_star[tr_rng_next_max(&sim->main_rand, 4, 17801u)];
                if (sim->world.tenth_anniversary_world)
                    num87 = k_star10[tr_rng_next_max(&sim->main_rand, 4, 17803u)];
                /* Gore.NewGore(position, velocity * 0.2f, num87) Projectile.cs 17805. */
                rc = tr_npc_gore_new(sim, proj->position.x, proj->position.y,
                                     proj->velocity.x * 0.2f, proj->velocity.y * 0.2f,
                                     num87, 1.0f, NULL);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        proj->light = 0.9f;
        if (tr_rng_next_max(&sim->main_rand, 20, 17809u) == 0
            || (sim->world.tenth_anniversary_world
                && tr_rng_next_max(&sim->main_rand, 15, 17809u) == 0)) {
            /* Dust.NewDust(position, w, h, 58, vel * 0.5f, 150, default, 1.2f)
             * Projectile.cs 17810; NewDust does its own screen cull. */
            int32_t dslot = 6000;
            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 58, proj->velocity.x * 0.5f,
                                 proj->velocity.y * 0.5f, 150, 0, 0, 0, 0, 1.2f, &dslot);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->type == 723 || (proj->type >= 724 && proj->type <= 726)) {
        /* Projectile.cs 17812-17824 (type 724 only takes the 726/725 test
         * by its own listing: 726 || 725 || 726). */
        if (proj->type == 726 || proj->type == 725) {
            if (star_screen_intersects(sim, proj)
                && tr_rng_next_max(&sim->main_rand, 24, 17816u) == 0) {
                static const int32_t k_g[2] = { 16, 17 };
                int32_t gt = k_g[tr_rng_next_max(&sim->main_rand, 2, 17817u)];
                rc = tr_npc_gore_new(sim, proj->position.x, proj->position.y,
                                     proj->velocity.x * 0.2f, proj->velocity.y * 0.2f, gt,
                                     1.0f, NULL);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            if (tr_rng_next_max(&sim->main_rand, 3, 17819u) == 0) {
                int32_t dslot = 6000;
                rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                     proj->height, 86, 0.0f, 0.0f, 127, 0, 0, 0, 0, 1.0f,
                                     &dslot);
                if (rc != TR_TICK_OK)
                    return rc;
                (void)tr_npc_dust_scale_velocity(sim, dslot, 0.5f, 0.5f);
                (void)tr_npc_dust_set_bool(sim, dslot, "noGravity", 1);
            }
        }
        if (proj->type == 723) {
            /* Projectile.cs 17826-17845. */
            int num88;
            if (star_screen_intersects(sim, proj)
                && tr_rng_next_max(&sim->main_rand, 6, 17828u) == 0) {
                rc = tr_npc_gore_new(sim, proj->position.x, proj->position.y,
                                     proj->velocity.x * 0.2f, proj->velocity.y * 0.2f, 17,
                                     1.0f, NULL);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            for (num88 = 0; num88 < 3; num88++) {
                /* vector13 = Center + (0, 12 * scale).RotatedBy(position.Y / 200f
                 * + num88 * 2pi + rotation) - velocity * 0.5f. Projectile.cs 17829.
                 * The angle sums in float before RotatedBy widens to double. */
                float ang = proj->position.y / 200.0f
                    + (float)num88 * ((float)3.14159265358979323846f * 2.0f)
                    + proj->rotation;
                tr_tick_vec2_t v13 = tr_rotated_by(0.0f, 12.0f * proj->scale,
                                                   (double)ang);
                v13.x += proj->position.x + (float)(proj->width / 2)
                    - proj->velocity.x * 0.5f;
                v13.y += proj->position.y + (float)(proj->height / 2)
                    - proj->velocity.y * 0.5f;
                /* Two NewDustPerfect(267) per turn: Blue, then White at 0.4
                 * scale; noLight and noGravity on both (17830-17834). */
                static const uint8_t k_r[2] = { 0, 255 };
                static const uint8_t k_g[2] = { 0, 255 };
                static const uint8_t k_b[2] = { 255, 255 };
                static const float k_scale[2] = { 1.0f, 0.4f };
                int d2;
                for (d2 = 0; d2 < 2; d2++) {
                    int32_t dslot = 6000;
                    rc = tr_npc_dust_new(sim, v13.x, v13.y, 0, 0, 267, 0.0f, 0.0f, 0,
                                         k_r[d2], k_g[d2], k_b[d2], 255, k_scale[d2], &dslot);
                    if (rc != TR_TICK_OK)
                        return rc;
                    rc = tr_npc_dust_set_vec2(sim, dslot, "position", v13.x, v13.y);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_set_vec2(sim, dslot, "velocity",
                                                  proj->velocity.x * 0.2f * (float)num88,
                                                  proj->velocity.y * 0.2f * (float)num88);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_set_bool(sim, dslot, "noLight", 1);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_set_bool(sim, dslot, "noGravity", 1);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            }
        }
    } else if (proj->type == 9) {
        /* Projectile.cs 17842-17858. */
        if (star_screen_intersects(sim, proj)) {
            if (tr_rng_next_max(&sim->main_rand, 20, 17844u) == 0) {
                int32_t gt = tr_rng_next_range(&sim->main_rand, 16, 18, 17845u);
                rc = tr_npc_gore_new(sim, proj->position.x, proj->position.y,
                                     proj->velocity.x * 0.2f, proj->velocity.y * 0.2f,
                                     gt, 1.0f, NULL);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        if (tr_rng_next_max(&sim->main_rand, 4, 17847u) == 0) {
            int32_t ds = 6000;

            /* Projectile.cs 17848-17856. A culled dust writes Main.dust[6000]. */
            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 86, 0.0f, 0.0f, 127, 0, 0, 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 0.7f, 0.7f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_add_velocity(sim, ds, proj->velocity.x * 0.3f,
                                              proj->velocity.y * 0.3f);
            if (rc == TR_TICK_OK && tr_rng_next_max(&sim->main_rand, 2, 17854u) == 0)
                rc = tr_npc_dust_add_position(sim, ds, -(proj->velocity.x * 4.0f),
                                              -(proj->velocity.y * 4.0f));
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->ai[1] == 1.0f || proj->type == 92) {
        /* Projectile.cs 17860-17866. Light is presentation. */
        proj->light = 0.9f;
        if (tr_rng_next_max(&sim->main_rand, 10, 17862u) == 0) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 58, proj->velocity.x * 0.5f,
                                 proj->velocity.y * 0.5f, 150, 0, 0, 0, 0, 1.2f, &ds);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (tr_rng_next_max(&sim->main_rand, 20, 17865u) == 0) {
            int32_t gt = tr_rng_next_range(&sim->main_rand, 16, 18, 17865u);

            rc = tr_npc_gore_new(sim, proj->position.x, proj->position.y,
                                 proj->velocity.x * 0.2f, proj->velocity.y * 0.2f, gt, 1.0f,
                                 NULL);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    return TR_TICK_OK;
}
