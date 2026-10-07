/* Exact port of Projectile.VanillaAI aiStyle 3 (ProjAIStyleID.Boomerang).
 * Oracle: Projectile.cs 17155-17593. Census ai_styles.json projectile style=3.
 *
 * Supported types share the outgoing ai[1] timer, return-to-owner steer, and
 * default spin. Types with extra homing, gravity, or Light Disc bounce fail
 * closed. Dust.NewDust is culled off-screen before RNG; Main.rand draws that
 * sit before NewDust still run. SoundEngine is skipped under Main.dedServ.
 */

#include "terraria/dust_cull.h"
#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"

#include <math.h>

static const int32_t k_style3_types[] = {
    6, 19, 33, 52, 113, 272, 333, 867, 902, 1000
};

int tr_projectile_style3_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style3_types) / sizeof(k_style3_types[0]); i++) {
        if (k_style3_types[i] == type)
            return 1;
    }
    return 0;
}

static int style3_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Projectile.cs 17161-17256. NewDust is presentation; consume the
     * Main.rand draws that happen before it. */
    if (proj->type == 19 || proj->type == 1000 || proj->type == 867 || proj->type == 33
        || proj->type == 6) {
        int rc = tr_dust_require_culled_near(sim, proj->position.x, proj->position.y,
                                             proj->width, proj->height, 128,
                                             "Projectile.cs 17161-17256");
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (proj->type == 19) {
        /* Two NewDust calls, no Main.rand. Projectile.cs 17161-17167. */
        return TR_TICK_OK;
    }
    if (proj->type == 1000) {
        if (tr_rng_next_max(&sim->main_rand, 3, 17170u) == 0) {
            int32_t pick = tr_rng_next_max(&sim->main_rand, 3, 17171u);
            if (pick != 1 && pick != 2)
                (void)tr_rng_next_max(&sim->main_rand, 3, 17174u);
        }
        return TR_TICK_OK;
    }
    if (proj->type == 867) {
        (void)tr_rng_next_max(&sim->main_rand, 3, 17208u);
        return TR_TICK_OK;
    }
    if (proj->type == 33) {
        (void)tr_rng_next_max(&sim->main_rand, 1, 17216u);
        return TR_TICK_OK;
    }
    if (proj->type == 6) {
        if (tr_rng_next_max(&sim->main_rand, 5, 17235u) == 0)
            (void)tr_rng_next_max(&sim->main_rand, 3, 17237u);
        return TR_TICK_OK;
    }
    if (proj->type == 113)
        (void)tr_rng_next_max(&sim->main_rand, 1, 17252u);
    return TR_TICK_OK;
}

static int rect_intersects(int32_t ax, int32_t ay, int32_t aw, int32_t ah,
                           int32_t bx, int32_t by, int32_t bw, int32_t bh)
{
    /* Microsoft.Xna.Framework.Rectangle.Intersects. */
    return ax < bx + bw && bx < ax + aw && ay < by + bh && by < ay + ah;
}

int tr_projectile_ai_style_003(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int rc;
    tr_tick_player_t *pl;
    float num63;
    float num64;
    float num65;
    float num66;
    float num67;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 3 has no sim");

    /* Census types with extra outgoing arms. Projectile.cs 17267-17437. */
    if (proj->type == 106)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 3 type=106 Projectile.cs 17267");
    if (proj->type == 182)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 3 type=182 Projectile.cs 17289");
    if (proj->type == 866)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 3 type=866 Projectile.cs 17364");
    if (proj->type == 301)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 3 type=301 Projectile.cs 17430");
    if (proj->type == 320 || proj->type == 383)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 3 type=%d Projectile.cs 17273",
                                (int)proj->type);
    if (!tr_projectile_style3_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 3 type=%d Projectile.cs 17155",
                                (int)proj->type);
    }

    /* Projectile.cs 17156-17159. PlaySound skipped under dedServ. */
    if (proj->sound_delay == 0 && proj->type != 383)
        proj->sound_delay = 8;

    rc = style3_dust(sim, proj);
    if (rc != TR_TICK_OK)
        return rc;

    if (proj->ai[0] == 0.0f) {
        int flag = 1;
        /* Projectile.cs 17261-17262. */
        if (proj->type == 866)
            flag = 0;
        if (flag)
            proj->ai[1] += 1.0f;

        /* Projectile.cs 17438-17442. Default outgoing timer. */
        if (proj->ai[1] >= 30.0f) {
            proj->ai[0] = 1.0f;
            proj->ai[1] = 0.0f;
            proj->net_update = 1;
        }
    } else {
        /* Projectile.cs 17445-17539. */
        proj->tile_collide = 0;
        num63 = 9.0f;
        num64 = 0.4f;
        if (proj->type == 1000)
            num63 = 9.5f;
        if (proj->type == 19) {
            num63 = 20.0f;
            num64 = 1.5f;
        } else if (proj->type == 33) {
            num63 = 18.0f;
            num64 = 1.2f;
        } else if (proj->type == 182) {
            num63 = 16.0f;
            num64 = 1.2f;
        } else if (proj->type == 866) {
            num63 = 16.0f;
            num64 = 1.2f;
        } else if (proj->type == 106) {
            num63 = 16.0f;
            num64 = 1.2f;
        } else if (proj->type == 272) {
            num63 = 20.0f;
            num64 = 1.5f;
        } else if (proj->type == 333) {
            num63 = 12.0f;
            num64 = 0.6f;
        } else if (proj->type == 301) {
            num63 = 15.0f;
            num64 = 3.0f;
        } else if (proj->type == 320) {
            num63 = 15.0f;
            num64 = 3.0f;
        } else if (proj->type == 383) {
            num63 = 16.0f;
            num64 = 4.0f;
        }

        if (proj->owner < 0 || proj->owner >= TR_TICK_SIM_PLAYER_CAP) {
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented aiStyle 3 owner=%d Projectile.cs 17493",
                                    (int)proj->owner);
        }
        pl = &sim->players[proj->owner];
        num65 = pl->position.x + (float)(pl->width / 2)
            - (proj->position.x + (float)proj->width * 0.5f);
        num66 = pl->position.y + (float)(pl->height / 2)
            - (proj->position.y + (float)proj->height * 0.5f);
        num67 = (float)sqrt((double)(num65 * num65 + num66 * num66));
        if (num67 > 3000.0f) {
            rc = tr_projectile_kill(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
        num67 = num63 / num67;
        num65 *= num67;
        num66 *= num67;
        /* Projectile.cs 17502-17531. Type 383 bounce-to-target is fail-closed
         * at the top of this function. */
        if (proj->velocity.x < num65) {
            proj->velocity.x += num64;
            if (proj->velocity.x < 0.0f && num65 > 0.0f)
                proj->velocity.x += num64;
        } else if (proj->velocity.x > num65) {
            proj->velocity.x -= num64;
            if (proj->velocity.x > 0.0f && num65 < 0.0f)
                proj->velocity.x -= num64;
        }
        if (proj->velocity.y < num66) {
            proj->velocity.y += num64;
            if (proj->velocity.y < 0.0f && num66 > 0.0f)
                proj->velocity.y += num64;
        } else if (proj->velocity.y > num66) {
            proj->velocity.y -= num64;
            if (proj->velocity.y > 0.0f && num66 < 0.0f)
                proj->velocity.y -= num64;
        }

        if (sim->world.my_player == proj->owner) {
            int32_t ax = tr_f32_to_i32(proj->position.x);
            int32_t ay = tr_f32_to_i32(proj->position.y);
            int32_t bx = tr_f32_to_i32(pl->position.x);
            int32_t by = tr_f32_to_i32(pl->position.y);
            if (rect_intersects(ax, ay, proj->width, proj->height,
                                bx, by, pl->width, pl->height)) {
                rc = tr_projectile_kill(sim, proj);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
    }

    /* Projectile.cs 17542-17593. */
    if (proj->type == 106) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 3 type=106 rotation Projectile.cs 17542");
    }
    if (proj->type == 866) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 3 type=866 rotation Projectile.cs 17545");
    }
    if (proj->type == 383) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 3 type=383 rotation Projectile.cs 17554");
    }
    if (proj->type == 301) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 3 type=301 rotation Projectile.cs 17566");
    }
    proj->rotation += 0.4f * (float)proj->direction;
    return TR_TICK_OK;
}
