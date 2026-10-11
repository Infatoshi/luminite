/* Exact port of Projectile.VanillaAI aiStyle 3 (ProjAIStyleID.Boomerang).
 * Oracle: Projectile.cs 17155-17593. Census ai_styles.json projectile style=3.
 *
 * Supported types share the outgoing ai[1] timer, return-to-owner steer, and
 * spin; Light Disc 106, Possessed Hatchet 182, Paladin's Hammer 301, Bloody
 * Machete 320, Anchor 383 and Bouncing Shield 866 (FindTargetWithLineOfSight)
 * add their arms. Dust.NewDust is real.
 * SoundEngine is skipped under Main.dedServ.
 */

#include "terraria/npc/combat.h"
#include "terraria/projectile/projectile_ai.h"

#include "terraria/collision_query.h"
#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"

#include <math.h>

static const int32_t k_style3_types[] = {
    6, 19, 33, 52, 113, 272, 333, 867, 902, 1000, 106, 182, 301, 320, 383, 866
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

static int nd3(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj, int32_t type, float sx,
               float sy, int32_t alpha, uint8_t cr, uint8_t cg, uint8_t cb, uint8_t ca,
               float scale, int32_t *ds)
{
    *ds = 6000;
    return tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width, proj->height,
                           type, sx, sy, alpha, cr, cg, cb, ca, scale, ds);
}

static int32_t pick_15_57_58(tr_tick_sim_t *sim, uint32_t site)
{
    int32_t p = tr_rng_next_max(&sim->main_rand, 3, site);

    return p == 0 ? 15 : p == 1 ? 57 : 58;
}

static int style3_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Projectile.cs 17161-17256. */
    float vx = proj->velocity.x, vy = proj->velocity.y;
    int32_t ds;
    int rc = TR_TICK_OK;
    int k;

    if (proj->type == 19) {
        for (k = 0; k < 2; k++) {
            float dvx = 0.0f, dvy = 0.0f;

            rc = nd3(sim, proj, 6, vx * 0.2f, vy * 0.2f, 100, 0, 0, 0, 0, 2.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &dvx, &dvy);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "velocity", dvx * 0.3f, dvy * 0.3f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    if (proj->type == 1000) {
        int32_t pick;

        if (tr_rng_next_max(&sim->main_rand, 3, 17170u) != 0)
            return TR_TICK_OK;
        pick = tr_rng_next_max(&sim->main_rand, 3, 17171u);
        if (pick == 1) {
            rc = nd3(sim, proj, 267, vx, vy, 50, 50, 50, 200, 255, 1.1f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 0.1f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "velocity", vx * 0.5f, vy * 0.5f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            return rc;
        }
        if (pick == 2) {
            rc = nd3(sim, proj, 76, vx * 0.15f, vy * 0.15f, 0, 0, 0, 0, 0, 1.1f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = nd3(sim, proj, 15, vx * 0.05f, vy * 0.05f, 150, 0, 0, 0, 0, 0.6f, &ds);
            return rc;
        }
        rc = nd3(sim, proj, pick_15_57_58(sim, 17174u), vx * 0.25f, vy * 0.25f, 150, 0, 0, 0, 0,
                 0.7f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 0.5f, 0.5f);
        return rc;
    }
    if (proj->type == 867) {
        if (tr_rng_next_max(&sim->main_rand, 3, 17208u) != 0)
            return TR_TICK_OK;
        rc = nd3(sim, proj, 165, vx, vy, 50, 0, 0, 0, 0, 1.0f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 0.5f, 0.5f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        return rc;
    }
    if (proj->type == 33) {
        if (tr_rng_next_max(&sim->main_rand, 1, 17216u) != 0)
            return TR_TICK_OK;
        rc = nd3(sim, proj, 40, vx * 0.25f, vy * 0.25f, 0, 0, 0, 0, 0, 1.4f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        return rc;
    }
    if (proj->type == 320) {
        if (tr_rng_next_max(&sim->main_rand, 3, 17222u) != 0)
            return TR_TICK_OK;
        rc = nd3(sim, proj, 5, vx * 0.25f, vy * 0.25f, 0, 0, 0, 0, 0, 1.1f, &ds);
        if (rc != TR_TICK_OK)
            return rc;
        if (tr_rng_next_max(&sim->main_rand, 2, 17224u) == 0) {
            rc = tr_npc_dust_set_f32(sim, ds, "scale", 0.9f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 0.2f, 0.2f);
        } else {
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        }
        return rc;
    }
    if (proj->type == 6) {
        if (tr_rng_next_max(&sim->main_rand, 5, 17235u) != 0)
            return TR_TICK_OK;
        return nd3(sim, proj, pick_15_57_58(sim, 17237u), vx * 0.25f, vy * 0.25f, 150, 0, 0, 0,
                   0, 0.7f, &ds);
    }
    if (proj->type == 113) {
        if (tr_rng_next_max(&sim->main_rand, 1, 17252u) != 0)
            return TR_TICK_OK;
        rc = nd3(sim, proj, 76, vx * 0.15f, vy * 0.15f, 0, 0, 0, 0, 0, 1.1f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = nd3(sim, proj, 15, vx * 0.05f, vy * 0.05f, 150, 0, 0, 0, 0, 0.6f, &ds);
        return rc;
    }
    return TR_TICK_OK;
}

static int rect_intersects(int32_t ax, int32_t ay, int32_t aw, int32_t ah,
                           int32_t bx, int32_t by, int32_t bw, int32_t bh)
{
    /* Microsoft.Xna.Framework.Rectangle.Intersects. */
    return ax < bx + bw && bx < ax + aw && ay < by + bh && by < ay + ah;
}

static void steer(tr_tick_projectile_t *proj, float tx, float ty, float accel, float boost)
{
    /* The four-axis approach used by the 182 homing (17337-17362, boost 2x)
     * and the return leg (17510-17531, boost 1x). */
    if (proj->velocity.x < tx) {
        proj->velocity.x += accel;
        if (proj->velocity.x < 0.0f && tx > 0.0f)
            proj->velocity.x += accel * boost;
    } else if (proj->velocity.x > tx) {
        proj->velocity.x -= accel;
        if (proj->velocity.x > 0.0f && tx < 0.0f)
            proj->velocity.x -= accel * boost;
    }
    if (proj->velocity.y < ty) {
        proj->velocity.y += accel;
        if (proj->velocity.y < 0.0f && ty > 0.0f)
            proj->velocity.y += accel * boost;
    } else if (proj->velocity.y > ty) {
        proj->velocity.y -= accel;
        if (proj->velocity.y > 0.0f && ty < 0.0f)
            proj->velocity.y -= accel * boost;
    }
}

static int shield_home(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Bouncing Shield. Projectile.cs 17364-17409. */
    float tx, ty;
    int32_t num55;
    int chase = 0;

    if (proj->owner == sim->world.my_player && proj->damage > 0) {
        float num53 = proj->ai[1];

        if (proj->local_ai[0] >= 10.0f && proj->local_ai[0] <= 360.0f) {
            int32_t num54 = -1;
            int rc = tr_projectile_find_target_los(sim, proj, &num54);

            if (rc != TR_TICK_OK)
                return rc;
            proj->ai[1] = (float)num54;
        } else {
            proj->ai[1] = -1.0f;
        }
        if (proj->ai[1] != num53)
            proj->net_update = 1;
    }
    proj->local_ai[0] += 1.0f;
    num55 = (int32_t)proj->ai[1];
    /* Main.npc.IndexInRange (201 slots; slot 200 is never active). */
    if (num55 >= 0 && num55 < 200 && num55 < sim->npc_count) {
        const tr_tick_npc_t *n = &sim->npcs[num55];

        /* NPC.CanBeChasedBy. NPC.cs 73489-73495. */
        chase = n->active && n->chaseable && n->life_max > 5 && !n->dont_take_damage
            && !n->friendly && !n->immortal;
    }
    if (chase) {
        const tr_tick_npc_t *n = &sim->npcs[num55];

        tx = n->position.x + (float)(n->width / 2);
        ty = n->position.y + (float)(n->height / 2);
    } else {
        int32_t num56 = proj->owner != sim->world.my_player ? 60 : 30;

        tx = proj->position.x + (float)(proj->width / 2) + proj->velocity.x * 100.0f;
        ty = proj->position.y + (float)(proj->height / 2) + proj->velocity.y * 100.0f;
        if (proj->local_ai[0] >= (float)num56) {
            proj->ai[0] = 1.0f;
            proj->ai[1] = 0.0f;
            proj->net_update = 1;
        }
    }
    {
        float num59 = tx - (proj->position.x + (float)proj->width * 0.5f);
        float num60 = ty - (proj->position.y + (float)proj->height * 0.5f);
        float num61 = (float)sqrt((double)(num59 * num59 + num60 * num60));

        num61 = 12.0f / num61;
        num59 *= num61;
        num60 *= num61;
        steer(proj, num59, num60, 0.25f, 2.0f);
    }
    return TR_TICK_OK;
}

static int hatchet_home(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Possessed Hatchet. Projectile.cs 17289-17362. */
    float num40 = proj->position.x, num41 = proj->position.y, num42 = 800.0f;
    float cx = proj->position.x + (float)(proj->width / 2);
    float cy = proj->position.y + (float)(proj->height / 2);
    int flag2 = 0;
    int rc;

    if (tr_rng_next_max(&sim->main_rand, 2, 17290u) == 0) {
        int32_t ds;

        rc = nd3(sim, proj, 57, 0.0f, 0.0f, 255, 0, 0, 0, 0, 0.75f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 0.1f, 0.1f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (proj->velocity.x > 0.0f)
        proj->sprite_direction = 1;
    else if (proj->velocity.x < 0.0f)
        proj->sprite_direction = -1;
    if (proj->ai[1] > 10.0f && proj->ai[1] < 360.0f) {
        tr_collision_query_t cq;
        int32_t m;

        tr_collision_query_init(&cq, &sim->ck->world);
        cq.max_tiles_x = sim->world.max_tiles_x;
        cq.max_tiles_y = sim->world.max_tiles_y;
        cq.tile_solid = sim->world.tile_solid;
        cq.tile_solid_len = 699;
        cq.tile_solid_top = sim->world.tile_solid_top;
        cq.tile_solid_top_len = 699;
        for (m = 0; m < 200 && m < sim->npc_count; m++) {
            const tr_tick_npc_t *n = &sim->npcs[m];
            float nx, ny, dx, dy, d;

            /* NPC.CanBeChasedBy. NPC.cs 73489-73495. */
            if (!(n->active && n->chaseable && n->life_max > 5 && !n->dont_take_damage
                  && !n->friendly && !n->immortal))
                continue;
            nx = n->position.x + (float)(n->width / 2);
            ny = n->position.y + (float)(n->height / 2);
            dx = cx - nx;
            dy = cy - ny;
            d = (float)sqrt((double)(dx * dx + dy * dy));
            if (d < num42
                && tr_collision_can_hit(&cq, cx, cy, 1, 1, n->position.x, n->position.y,
                                        n->width, n->height)) {
                num42 = d;
                num40 = nx;
                num41 = ny;
                flag2 = 1;
            }
        }
    }
    if (!flag2) {
        num40 = cx + proj->velocity.x * 100.0f;
        num41 = cy + proj->velocity.y * 100.0f;
        if (proj->ai[1] >= 30.0f) {
            proj->ai[0] = 1.0f;
            proj->ai[1] = 0.0f;
            proj->net_update = 1;
        }
    }
    {
        float num49 = num40 - (proj->position.x + (float)proj->width * 0.5f);
        float num50 = num41 - (proj->position.y + (float)proj->height * 0.5f);
        float num51 = (float)sqrt((double)(num49 * num49 + num50 * num50));

        num51 = 12.0f / num51;
        num49 *= num51;
        num50 *= num51;
        steer(proj, num49, num50, 0.25f, 2.0f);
    }
    return TR_TICK_OK;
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
    if (!tr_projectile_style3_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 3 type=%d Projectile.cs 17155",
                                (int)proj->type);
    }
    if (proj->owner < 0 || proj->owner >= TR_TICK_SIM_PLAYER_CAP) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 3 owner=%d Projectile.cs 17493",
                                (int)proj->owner);
    }
    pl = &sim->players[proj->owner];

    /* Projectile.cs 17156-17159. PlaySound skipped under dedServ. */
    if (proj->sound_delay == 0 && proj->type != 383)
        proj->sound_delay = 8;

    rc = style3_dust(sim, proj);
    if (rc != TR_TICK_OK)
        return rc;

    if (proj->ai[0] == 0.0f) {
        /* Projectile.cs 17259-17442. 866 does not advance ai[1] (17261). */
        if (proj->type != 866)
            proj->ai[1] += 1.0f;
        if (proj->type == 106 && proj->ai[1] >= 45.0f) {
            proj->ai[0] = 1.0f;
            proj->ai[1] = 0.0f;
            proj->net_update = 1;
        }
        if (proj->type == 320 || proj->type == 383) {
            if (proj->ai[1] >= 10.0f) {
                proj->velocity.y += 0.5f;
                if (proj->type == 383 && proj->velocity.y < 0.0f)
                    proj->velocity.y += 0.35f;
                proj->velocity.x *= 0.95f;
                if (proj->velocity.y > 16.0f)
                    proj->velocity.y = 16.0f;
                if (proj->type == 383) {
                    float dx = proj->position.x + (float)(proj->width / 2)
                        - (pl->position.x + (float)(pl->width / 2));
                    float dy = proj->position.y + (float)(proj->height / 2)
                        - (pl->position.y + (float)(pl->height / 2));

                    if ((float)sqrt((double)(dx * dx + dy * dy)) > 800.0f) {
                        proj->ai[0] = 1.0f;
                        proj->net_update = 1;
                    }
                }
            }
        } else if (proj->type == 182) {
            rc = hatchet_home(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        } else if (proj->type == 866) {
            rc = shield_home(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        } else if (proj->type == 301) {
            if (proj->ai[1] >= 20.0f) {
                proj->ai[0] = 1.0f;
                proj->ai[1] = 0.0f;
                proj->velocity.x = 0.0f;
                proj->velocity.y = 0.0f;
                proj->net_update = 1;
            }
        } else if (proj->ai[1] >= 30.0f) {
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
        if (proj->type == 383) {
            /* Projectile.cs 17502-17509. */
            float v7x = num65 - proj->velocity.x, v7y = num66 - proj->velocity.y;

            if (!(v7x == 0.0f && v7y == 0.0f)) {
                float len = (float)sqrt((double)(v7x * v7x + v7y * v7y));
                float inv = 1.0f / len;
                float m = num64 < len ? num64 : len;

                proj->velocity.x += v7x * inv * m;
                proj->velocity.y += v7y * inv * m;
            }
        } else {
            steer(proj, num65, num66, num64, 1.0f);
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
        proj->rotation += 0.3f * (float)proj->direction;
    } else if (proj->type == 866) {
        /* Projectile.cs 17545-17553. */
        proj->rotation = (float)atan2((double)proj->velocity.y, (double)proj->velocity.x);
        if (tr_rng_next_max(&sim->main_rand, 2, 17547u) == 0) {
            int32_t ds;

            rc = nd3(sim, proj, 212, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 0.1f, 0.1f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->type == 383) {
        float vx, vy, len;

        if (proj->ai[0] == 0.0f) {
            vx = proj->velocity.x;
            vy = proj->velocity.y;
        } else {
            vx = proj->position.x + (float)(proj->width / 2)
                - (pl->position.x + (float)(pl->width / 2));
            vy = proj->position.y + (float)(proj->height / 2)
                - (pl->position.y + (float)(pl->height / 2));
        }
        /* SafeNormalize(Vector2.Zero). */
        if ((vx == 0.0f && vy == 0.0f) || isnan(vx) || isnan(vy)) {
            vx = 0.0f;
            vy = 0.0f;
        } else {
            len = 1.0f / (float)sqrt((double)(vx * vx + vy * vy));
            vx *= len;
            vy *= len;
        }
        proj->rotation = (float)atan2((double)vy, (double)vx) + 1.57f;
    } else if (proj->type == 301) {
        if (proj->ai[0] == 0.0f) {
            int32_t ds;
            float pvx = proj->velocity.x, pvy = proj->velocity.y;

            proj->rotation = (float)atan2((double)pvy, (double)pvx)
                + (float)3.14159265358979323846 / 4.0f;
            if (tr_rng_next_max(&sim->main_rand, 2, 17569u) == 0) {
                rc = nd3(sim, proj, 57, pvx * 0.2f, pvy * 0.2f, 200, 0, 0, 0, 0, 1.2f, &ds);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_add_velocity(sim, ds, pvx * 0.3f, pvy * 0.3f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_scale_velocity(sim, ds, 0.2f, 0.2f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            if (tr_rng_next_max(&sim->main_rand, 3, 17578u) == 0) {
                rc = nd3(sim, proj, 43, 0.0f, 0.0f, 254, 0, 0, 0, 0, 0.3f, &ds);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_add_velocity(sim, ds, pvx * 0.5f, pvy * 0.5f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_scale_velocity(sim, ds, 0.5f, 0.5f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        } else {
            proj->rotation += 0.4f * (float)proj->direction;
        }
    } else {
        proj->rotation += 0.4f * (float)proj->direction;
    }
    return TR_TICK_OK;
}
