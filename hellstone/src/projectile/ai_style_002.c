/* Exact port of Projectile.VanillaAI aiStyle 2 (ThrownProjectile).
 * Oracle: Projectile.cs 16721-17154. Census ai_styles.json projectile style=2.
 *
 * Supported types: 3 (Shuriken), 48 (Throwing Knife), 501 (Dr. Man Fly
 * flask). Other style-2 types
 * fail closed. Dust, lighting, and sound are presentation; dedServ plus the
 * Dust.NewDust screen cull skip them before RNG.
 */

#include "terraria/rotate.h"
#include "terraria/projectile/projectile_ai.h"
#include "terraria/npc/combat.h"

#include "terraria/projectile/projectile.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"

#include <math.h>

static const int32_t k_style2_types[] = { 3, 48, 162, 166, 240, 304, 347, 501, 968,
                                           21, 54, 93, 520, 583, 589, 599, 249, 69, 70, 621,
                                           300, 370, 371, 936, 497, 504, 954, 979, 306, 909,
                                           318, 330, 471, 510, 868, 869, 996, 1012, 861 };

int tr_projectile_style2_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style2_types) / sizeof(k_style2_types[0]); i++) {
        if (k_style2_types[i] == type)
            return 1;
    }
    return 0;
}

int tr_projectile_ai_style_002(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int32_t num29;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_002 has no sim");
    if (!tr_projectile_style2_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_002 type=%d Projectile.cs 16721",
                                (int)proj->type);
    }

    /* Projectile.cs 16722-16723. */
    if (sim->world.wind_physics)
        proj->velocity.x += sim->world.wind_speed_current
            * sim->world.wind_physics_strength;

    /* Projectile.cs 16725-16758: type 93 dust, 968, 304 localAI. */
    if (proj->type == 93 && tr_rng_next_max(&sim->main_rand, 5, 16725u) == 0) {
        int32_t ds = 6000;
        float dvx = 0.0f, dvy = 0.0f;
        int rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 57,
                                 proj->velocity.x * 0.2f + (float)(proj->direction * 3),
                                 proj->velocity.y * 0.2f, 100, 0, 0, 0, 0, 1.0f, &ds);

        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 1.0f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &dvx, &dvy);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_vec2(sim, ds, "velocity", dvx * 0.3f, dvy * 0.3f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (proj->type == 968) {
        /* Projectile.cs 16733-16752. */
        if (proj->local_ai[0] == 0.0f) {
            const tr_tick_player_t *pl = &sim->players[proj->owner];
            float pvx = pl->velocity.x, pvy = pl->velocity.y;
            float plen = (float)sqrt((double)(pvx * pvx + pvy * pvy));
            float t = plen < 0.0f ? 0.0f : plen > 3.0f ? 1.0f : plen / 3.0f;
            float num2 = 0.0f + (0.5f - 0.0f) * t; /* Utils.Remap(len, 0, 3, 0, 0.5) */
            float vx = proj->velocity.x, vy = proj->velocity.y;
            float vlen = (float)sqrt((double)(vx * vx + vy * vy));
            float nx = 0.0f, ny = 0.0f, bx, by;
            int i;

            proj->local_ai[0] = 1.0f;
            if (!(vx == 0.0f && vy == 0.0f) && vx == vx && vy == vy) {
                nx = vx * (1.0f / vlen);
                ny = vy * (1.0f / vlen);
            }
            bx = proj->position.x + (float)(proj->width / 2) + -8.0f + nx * 25.0f;
            by = proj->position.y + (float)(proj->height / 2) + -8.0f + ny * 25.0f;
            for (i = 0; i < 8; i++) {
                int32_t ds = 6000;
                float sc = 0.75f + (float)tr_rng_next_double(&sim->main_rand, 16740u) * 0.3f;
                float wx, wy, dvx, dvy, k;
                int rc;

                rc = tr_npc_dust_new(sim, bx, by, 16, 16, 31, vx, vy, 50, 0, 0, 0, 0, sc, &ds);
                if (rc != TR_TICK_OK)
                    return rc;
                /* (velocity * (0.2f + num2)).RotatedByRandom(0.7) + player.velocity * 0.25f */
                wx = vx * (0.2f + num2);
                wy = vy * (0.2f + num2);
                {
                    tr_tick_vec2_t rw = tr_rotated_by_random(sim, wx, wy, 0.699999988079071,
                                                             16741u);

                    dvx = rw.x + pvx * 0.25f;
                    dvy = rw.y + pvy * 0.25f;
                }
                k = 0.0f + (float)tr_rng_next_double(&sim->main_rand, 16743u) * 1.0f;
                dvx *= k;
                dvy *= k;
                rc = tr_npc_dust_set_vec2(sim, ds, "velocity", dvx, dvy);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 0.1f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_add_position(sim, ds, -dvx, -dvy);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        proj->alpha = proj->alpha - 50 < 0 ? 0 : proj->alpha - 50;
        proj->frame = tr_f32_to_i32(proj->ai[1]);
    }
    if (proj->type == 304 && proj->local_ai[0] == 0.0f) {
        /* Projectile.cs 16755-16758. */
        proj->local_ai[0] += 1.0f;
        proj->alpha = 0;
    }

    /* Projectile.cs 16760-16763. */
    if (proj->type == 510)
        proj->rotation += fabsf(proj->velocity.x) * 0.04f * (float)proj->direction;
    else
        proj->rotation += (fabsf(proj->velocity.x) + fabsf(proj->velocity.y))
            * 0.03f * (float)proj->direction;

    /* Projectile.cs 16765-17147. Types 909, 162, 281, 240, 497, 861, 249,
     * 347, 501, 504/954/979, 69/70/621, 166, 300, 306, 304, 370/371/936
     * are not 3 or 48; they fall through to the default timer. */
    if (proj->type == 240) {
        /* Pirate cannonball. Projectile.cs 16881-16929: muzzle smoke on
         * tick 3. Sound is presentation. */
        int rc;
        int32_t k;
        float vx = proj->velocity.x, vy = proj->velocity.y;

        if (proj->ai[1] == 0.0f)
            proj->ai[1] = 1.0f;
        proj->ai[0] += 1.0f;
        if (proj->ai[0] >= 16.0f) {
            proj->velocity.y += 0.18f;
            proj->velocity.x *= 0.991f;
        }
        vx = proj->velocity.x;
        vy = proj->velocity.y;
        if (proj->ai[0] > 2.0f) {
            proj->alpha = 0;
            if (proj->ai[0] == 3.0f) {
                for (k = 0; k < 7; k++) {
                    int32_t ds = 6000;

                    rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y,
                                         proj->width, proj->height, 31, 0.0f, 0.0f,
                                         100, 0, 0, 0, 0, 1.5f, &ds);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_scale_velocity(sim, ds, 0.5f, 0.5f);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_add_velocity(sim, ds, vx * 0.1f, vy * 0.1f);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
                for (k = 0; k < 3; k++) {
                    int32_t ds = 6000;

                    rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y,
                                         proj->width, proj->height, 6, 0.0f, 0.0f,
                                         100, 0, 0, 0, 0, 2.0f, &ds);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_scale_velocity(sim, ds, 3.0f, 3.0f);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_add_velocity(sim, ds, vx * 0.2f, vy * 0.2f);
                    if (rc != TR_TICK_OK)
                        return rc;
                    ds = 6000;
                    rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y,
                                         proj->width, proj->height, 6, 0.0f, 0.0f,
                                         100, 0, 0, 0, 0, 1.0f, &ds);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_scale_velocity(sim, ds, 2.0f, 2.0f);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_add_velocity(sim, ds, vx * 0.3f, vy * 0.3f);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
                {
                    int32_t gt = tr_rng_next_range(&sim->main_rand, 61, 64, 16919u);

                    rc = tr_npc_gore_new_smoke(sim, proj->position.x - 10.0f,
                                               proj->position.y - 10.0f, gt,
                                               vx * 1.25f, vy * 1.25f, 1.25f,
                                               vx * 0.5f, vy * 0.5f, 0.02f);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            }
        }
        if (proj->velocity.y > 16.0f)
            proj->velocity.y = 16.0f;
        return TR_TICK_OK;
    }
    if (proj->type == 162) {
        /* Cannon's cannonball. Projectile.cs 16781-16829. Sound skipped. */
        int rc;
        int32_t k;
        float vx, vy;

        if (proj->ai[1] == 0.0f)
            proj->ai[1] = 1.0f;
        proj->ai[0] += 1.0f;
        if (proj->ai[0] >= 18.0f) {
            proj->velocity.y += 0.28f;
            proj->velocity.x *= 0.99f;
        }
        vx = proj->velocity.x;
        vy = proj->velocity.y;
        if (proj->ai[0] > 2.0f) {
            proj->alpha = 0;
            if (proj->ai[0] == 3.0f) {
                for (k = 0; k < 10; k++) {
                    int32_t ds = 6000;

                    rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                         proj->height, 31, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.5f,
                                         &ds);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_scale_velocity(sim, ds, 0.5f, 0.5f);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_add_velocity(sim, ds, vx * 0.1f, vy * 0.1f);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
                for (k = 0; k < 5; k++) {
                    int32_t ds = 6000;

                    rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                         proj->height, 6, 0.0f, 0.0f, 100, 0, 0, 0, 0, 2.0f, &ds);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_scale_velocity(sim, ds, 3.0f, 3.0f);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_add_velocity(sim, ds, vx * 0.2f, vy * 0.2f);
                    if (rc != TR_TICK_OK)
                        return rc;
                    ds = 6000;
                    rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                         proj->height, 6, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.0f, &ds);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_scale_velocity(sim, ds, 2.0f, 2.0f);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_add_velocity(sim, ds, vx * 0.3f, vy * 0.3f);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
                {
                    /* Gore at position - 10, then position += velocity * 1.25,
                     * scale 1.5, velocity += velocity * 0.5, velocity *= 0.02.
                     * Same shape as the 240 smoke (Projectile.cs 16919). */
                    int32_t gt = tr_rng_next_range(&sim->main_rand, 61, 64, 16818u);

                    rc = tr_npc_gore_new_smoke(sim, proj->position.x - 10.0f,
                                               proj->position.y - 10.0f, gt, vx * 1.25f,
                                               vy * 1.25f, 1.5f, vx * 0.5f, vy * 0.5f, 0.02f);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            }
        }
        if (proj->velocity.y > 16.0f)
            proj->velocity.y = 16.0f;
        return TR_TICK_OK;
    }
    if (proj->type == 166) {
        /* Snowball. Projectile.cs 17056-17079. */
        if (proj->owner == sim->world.my_player && proj->ai[1] == 1.0f) {
            int32_t k, n = sim->npc_count < 200 ? sim->npc_count : 200;
            int32_t hx = tr_f32_to_i32(proj->position.x), hy = tr_f32_to_i32(proj->position.y);

            for (k = 0; k < n; k++) {
                const tr_tick_npc_t *o = &sim->npcs[k];
                int32_t ox = tr_f32_to_i32(o->position.x), oy = tr_f32_to_i32(o->position.y);

                /* Colliding(Hitbox, npc.Hitbox) has no 166 arm: Intersects. */
                if (o->active && o->town_npc && hx < ox + o->width && ox < hx + proj->width
                    && hy < oy + o->height && oy < hy + proj->height)
                    return tr_projectile_kill(sim, proj);
            }
        }
        proj->ai[0] += 1.0f;
        if (proj->ai[0] >= 20.0f) {
            proj->velocity.y += 0.3f;
            proj->velocity.x *= 0.98f;
        }
        if (proj->velocity.y > 16.0f)
            proj->velocity.y = 16.0f;
        return TR_TICK_OK;
    }
    if (proj->type == 304) {
        /* Vampire Knives. Projectile.cs 17111-17123. */
        proj->ai[0] += 1.0f;
        if (proj->ai[0] >= 30.0f) {
            proj->alpha += 10;
            proj->damage = (int32_t)((double)proj->damage * 0.9);
            proj->knock_back = (float)(int32_t)((double)proj->knock_back * 0.9);
            if (proj->alpha >= 255)
                proj->active = 0;
        }
        if (proj->ai[0] < 30.0f) /* Projectile.cs 17121-17122. */
            proj->rotation = (float)atan2((double)proj->velocity.y, (double)proj->velocity.x)
                + 1.57f;
        if (proj->velocity.y > 16.0f)
            proj->velocity.y = 16.0f;
        return TR_TICK_OK;
    }
    if (proj->type == 347) {
        /* Everscream ornament shard. Projectile.cs 17003-17007. */
        proj->ai[0] += 1.0f;
        if (proj->ai[0] >= 5.0f)
            proj->velocity.y += 0.25f;
        if (proj->velocity.y > 16.0f)
            proj->velocity.y = 16.0f;
        return TR_TICK_OK;
    }
    if (proj->type == 909) {
        /* Projectile.cs 16765-16779. */
        proj->ai[0] += 1.0f;
        if (proj->ai[0] >= 38.0f) {
            proj->velocity.y += 0.4f;
            proj->velocity.x *= 0.97f;
        }
        if (sim->world.net_mode != 1 && proj->ai[1] == 0.0f) {
            proj->ai[1] = (float)(1 + tr_rng_next_max(&sim->main_rand, 6, 16774u));
            proj->net_update = 1;
        }
        if (proj->ai[1] > 0.0f)
            proj->frame = tr_f32_to_i32(proj->ai[1]) - 1;
        if (proj->velocity.y > 16.0f)
            proj->velocity.y = 16.0f;
        return TR_TICK_OK;
    }
    if (proj->type == 497) {
        /* Projectile.cs 16930-16945. */
        int32_t ds = 6000;
        float px = 0.0f, py = 0.0f;
        int rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 27, proj->velocity.x, proj->velocity.y, 100, 0, 0,
                                 0, 0, 1.2f, &ds);

        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_get_vec2(sim, ds, "position", &px, &py);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_vec2(sim, ds, "position",
                                      (px + proj->position.x + (float)(proj->width / 2)) / 2.0f,
                                      (py + proj->position.y + (float)(proj->height / 2)) / 2.0f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 0.3f, 0.3f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_add_velocity(sim, ds, -(proj->velocity.x * 0.1f),
                                          -(proj->velocity.y * 0.1f));
        if (rc != TR_TICK_OK)
            return rc;
        proj->ai[0] += 1.0f;
        if (proj->ai[0] >= 30.0f) {
            proj->velocity.x *= 0.99f;
            proj->velocity.y += 0.5f;
        } else {
            proj->rotation = (float)atan2((double)proj->velocity.y, (double)proj->velocity.x)
                + 1.57f;
        }
        if (proj->velocity.y > 16.0f)
            proj->velocity.y = 16.0f;
        return TR_TICK_OK;
    }
    if (proj->type == 861) {
        /* Football. Projectile.cs 16948-16997. Kill does not return. */
        int rc;

        if (sim->world.my_player == proj->owner) {
            int32_t k;
            const tr_tick_player_t *op = &sim->players[proj->owner];

            proj->local_ai[0] += 1.0f;
            if (proj->local_ai[0] > 30.0f)
                proj->local_ai[0] = 30.0f;
            for (k = 0; k < sim->player_count && k < TR_TICK_SIM_PLAYER_CAP; k++) {
                const tr_tick_player_t *p2 = &sim->players[k];
                int32_t ax = tr_f32_to_i32(proj->position.x), ay = tr_f32_to_i32(proj->position.y);
                int32_t bx = tr_f32_to_i32(p2->position.x), by = tr_f32_to_i32(p2->position.y);

                if (!p2->active || p2->dead)
                    continue;
                if (!(p2 != op || !(proj->local_ai[0] < 30.0f)))
                    continue;
                /* Colliding(Hitbox, player.Hitbox): Rectangle.Intersects. */
                if (ax < bx + p2->width && bx < ax + proj->width && ay < by + p2->height
                    && by < ay + proj->height) {
                    rc = tr_projectile_kill(sim, proj);
                    if (rc != TR_TICK_OK)
                        return rc;
                    break;
                }
            }
        }
        if (proj->velocity.y == 0.0f)
            proj->velocity.x *= 0.95f;
        else
            proj->velocity.x *= 0.995f;
        if (fabsf(proj->velocity.x) < 0.5f)
            proj->velocity.x = 0.0f;
        if (proj->velocity.x == 0.0f && proj->velocity.y == 0.0f) {
            rc = tr_projectile_kill(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
        proj->velocity.y += 0.1f;
        if (proj->ai[1] == 1.0f) {
            proj->frame = 0;
            proj->frame_counter = 0;
            proj->rotation += (fabsf(proj->velocity.x) + fabsf(proj->velocity.y)) * 0.03f
                * (float)proj->direction;
        } else {
            if (proj->frame == 0)
                proj->frame = 1;
            proj->frame_counter++;
            if (proj->frame_counter > 4) {
                proj->frame_counter = 0;
                proj->frame++;
                if (proj->frame >= sim->world.proj_frames[proj->type])
                    proj->frame = 1;
            }
            proj->rotation = (float)atan2((double)proj->velocity.y, (double)proj->velocity.x)
                + 3.14159274f / 4.0f;
            proj->sprite_direction = !(proj->velocity.x < 0.0f) ? 1 : -1;
            if (proj->sprite_direction == -1)
                proj->rotation += 3.14159274f / 2.0f;
        }
        if (proj->velocity.y > 16.0f)
            proj->velocity.y = 16.0f;
        return TR_TICK_OK;
    }
    if (proj->type == 249) {
        /* Projectile.cs 16998-17002. */
        proj->ai[0] += 1.0f;
        if (proj->ai[0] >= 0.0f)
            proj->velocity.y += 0.25f;
        if (proj->velocity.y > 16.0f)
            proj->velocity.y = 16.0f;
        return TR_TICK_OK;
    }
    if (proj->type == 504 || proj->type == 954 || proj->type == 979) {
        /* Projectile.cs 17015-17047. */
        proj->alpha = 255;
        proj->ai[0] += 1.0f;
        if (proj->ai[0] > 3.0f) {
            int32_t num19 = 100;

            if (proj->ai[0] > 20.0f) {
                int32_t num20 = 40;
                float num21 = proj->ai[0] - 20.0f;
                int krc;

                num19 = tr_f32_to_i32(100.0f * (1.0f - num21 / (float)num20));
                if (num21 >= (float)num20) {
                    krc = tr_projectile_kill(sim, proj);
                    if (krc != TR_TICK_OK)
                        return krc;
                }
            }
            if (proj->ai[0] <= 10.0f)
                num19 = tr_f32_to_i32(proj->ai[0]) * 10;
            if (tr_rng_next_max(&sim->main_rand, 100, 17031u) < num19) {
                int32_t ds = 6000;
                float px = 0.0f, py = 0.0f;
                int rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                         proj->height, proj->type == 979 ? 135 : 6, 0.0f, 0.0f,
                                         150, 0, 0, 0, 0, 1.0f, &ds);

                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_get_vec2(sim, ds, "position", &px, &py);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_vec2(
                        sim, ds, "position",
                        (px + proj->position.x + (float)(proj->width / 2)) / 2.0f,
                        (py + proj->position.y + (float)(proj->height / 2)) / 2.0f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_scale_velocity(sim, ds, 2.0f, 2.0f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_scale_mul(sim, ds, 1.6f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_add_velocity(sim, ds, proj->velocity.x, proj->velocity.y);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        if (proj->ai[0] >= 20.0f) {
            proj->velocity.x *= 0.99f;
            proj->velocity.y += 0.1f;
        }
        if (proj->velocity.y > 16.0f)
            proj->velocity.y = 16.0f;
        return TR_TICK_OK;
    }
    if (proj->type == 69 || proj->type == 70 || proj->type == 621) {
        /* Projectile.cs 17050-17055. */
        proj->ai[0] += 1.0f;
        if (proj->ai[0] >= 10.0f) {
            proj->velocity.y += 0.25f;
            proj->velocity.x *= 0.99f;
        }
        if (proj->velocity.y > 16.0f)
            proj->velocity.y = 16.0f;
        return TR_TICK_OK;
    }
    if (proj->type == 300) {
        /* Projectile.cs 17083-17091. Sound is presentation. */
        proj->ai[0] += 1.0f;
        if (proj->ai[0] >= 60.0f) {
            proj->velocity.y += 0.2f;
            proj->velocity.x *= 0.99f;
        }
        if (proj->velocity.y > 16.0f)
            proj->velocity.y = 16.0f;
        return TR_TICK_OK;
    }
    if (proj->type == 306) {
        /* Projectile.cs 17093-17110. */
        if (proj->alpha <= 200) {
            int32_t k;
            float cx = proj->position.x + (float)(proj->width / 2);
            float cy = proj->position.y + (float)(proj->height / 2);

            for (k = 0; k < 4; k++) {
                float n26 = proj->velocity.x / 4.0f * (float)k;
                float n27 = proj->velocity.y / 4.0f * (float)k;
                int32_t ds = 6000;
                int rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                         proj->height, 184, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f,
                                         &ds);
                float px = 0.0f, py = 0.0f;

                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_get_vec2(sim, ds, "position", &px, &py);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_vec2(sim, ds, "position", cx - n26, py);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_vec2(sim, ds, "position", cx - n26, cy - n27);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_scale_velocity(sim, ds, 0.0f, 0.0f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_f32(sim, ds, "scale", 0.7f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        proj->alpha -= 50;
        if (proj->alpha < 0)
            proj->alpha = 0;
        proj->rotation = (float)atan2((double)proj->velocity.y, (double)proj->velocity.x) + 0.785f;
        if (proj->velocity.y > 16.0f)
            proj->velocity.y = 16.0f;
        return TR_TICK_OK;
    }
    if (proj->type == 370 || proj->type == 371 || proj->type == 936) {
        /* Projectile.cs 17124-17130. */
        proj->ai[0] += 1.0f;
        if (proj->ai[0] >= 15.0f) {
            proj->velocity.y += 0.3f;
            proj->velocity.x *= 0.98f;
        }
        if (proj->velocity.y > 16.0f)
            proj->velocity.y = 16.0f;
        return TR_TICK_OK;
    }
    if (proj->type == 501) {
        /* Dr. Man Fly's flask. Projectile.cs 17008-17013. */
        proj->ai[0] += 1.0f;
        if (proj->ai[0] >= 18.0f) {
            proj->velocity.x *= 0.995f;
            proj->velocity.y += 0.2f;
        }
        if (proj->velocity.y > 16.0f)
            proj->velocity.y = 16.0f;
        return TR_TICK_OK;
    }
    /* Projectile.cs 17131-17147. */
    num29 = 20;
    if (proj->type == 93)
        num29 = 28 + tr_rng_next_max(&sim->main_rand, 6, 17134u);
    proj->ai[0] += 1.0f;
    if (proj->ai[0] >= (float)num29) {
        if (proj->type == 93)
            proj->ai[0] = 40.0f;
        proj->velocity.y += 0.4f;
        proj->velocity.x *= 0.97f;
    } else if (proj->type == 48 || proj->type == 54 || proj->type == 93 || proj->type == 520
               || proj->type == 599) {
        /* Projectile.cs 17144-17146. Type 3 keeps the spin from 16763. */
        proj->rotation = (float)atan2((double)proj->velocity.y,
                                      (double)proj->velocity.x)
            + 1.57f;
    }

    /* Projectile.cs 17149-17150. */
    if (proj->velocity.y > 16.0f)
        proj->velocity.y = 16.0f;

    /* Projectile.cs 17152-17153: type 54 dust. */
    if (proj->type == 54 && tr_rng_next_max(&sim->main_rand, 20, 17152u) == 0) {
        int32_t ds = 6000;

        return tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                               proj->height, 40, proj->velocity.x * 0.1f,
                               proj->velocity.y * 0.1f, 0, 0, 0, 0, 0, 0.75f, &ds);
    }
    return TR_TICK_OK;
}
