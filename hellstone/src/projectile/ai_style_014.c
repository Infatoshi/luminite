/* Exact port of Projectile.VanillaAI aiStyle 14 (ProjAIStyleID.GroundProjectile).
 * Oracle: Projectile.cs 18420-18853 inline body, OnTileCollide 15022-15089.
 * Census ai_styles.json projectile style=14.
 *
 * Supported types: 24 (Spiky Ball), 50 (Glowstick), 326-328 (Pumpking's
 * flaming jack-o'-lanterns) and 352 (Frost Moon ornament). Other
 * GroundProjectile types fail closed. Dust, lighting, and sound are presentation; dedServ
 * plus the Dust.NewDust screen cull skip them before RNG.
 */

#include "terraria/light.h"
#include "terraria/projectile/projectile_ai.h"

#include "terraria/npc/combat.h"
#include "terraria/world/dust_update.h"
#include "terraria/npc/npc.h"
#include "terraria/rng_stream.h"

#include "terraria/projectile/projectile.h"
#include "terraria/npc/combat.h"
#include "terraria/rng_stream.h"
#include "terraria/numeric.h"

#include <math.h>

static const int32_t k_style14_types[] = { 24, 50, 326, 327, 328, 346, 352, 378, 400, 401, 402, 538,
                                           53, 183, 185, 196, 450, 480, 483, 515, 928, 473,
                                           261, 277 };

int tr_projectile_style14_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style14_types) / sizeof(k_style14_types[0]); i++) {
        if (k_style14_types[i] == type)
            return 1;
    }
    return 0;
}

static float s14_nf(tr_tick_sim_t *sim, uint32_t site)
{
    return (float)tr_rng_next_double(&sim->main_rand, site);
}

static void s14_circ(tr_tick_sim_t *sim, float hw, float hh, uint32_t site, float *x, float *y)
{
    /* Utils.NextVector2Circular: NextVector2Unit() * (hw, hh) * NextFloat(). */
    float a = 6.28318548f * s14_nf(sim, site);
    float m = s14_nf(sim, site);

    *x = (float)cos((double)a) * hw * m;
    *y = (float)sin((double)a) * hh * m;
}

static int s14_dust_perfect(tr_tick_sim_t *sim, float px, float py, int32_t type, int has_vel,
                            float vx, float vy, int32_t *out)
{
    /* Dust.NewDustPerfect. Dust.cs 98-105. */
    int rc;

    *out = 6000;
    rc = tr_npc_dust_new(sim, px, py, 0, 0, type, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, out);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_vec2(sim, *out, "position", px, py);
    if (rc == TR_TICK_OK && has_vel)
        rc = tr_npc_dust_set_vec2(sim, *out, "velocity", vx, vy);
    return rc;
}

static int ai_261(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Boulder of Earth. Projectile.cs 18552-18600. */
    int rc;

    if (proj->local_ai[1] == 0.0f) {
        proj->local_ai[1] = 1.0f;
        proj->local_ai[0] = 80.0f;
    }
    proj->rotation += proj->velocity.x * 0.05f;
    if (proj->velocity.y != 0.0f)
        proj->rotation += (float)proj->sprite_direction * 0.01f;
    proj->ai[0] += 1.0f;
    if (proj->ai[0] > 15.0f) {
        if (proj->velocity.y == 0.0f && proj->velocity.x != 0.0f) {
            proj->velocity.x *= 0.97f;
            if (fabsf(proj->velocity.x) <= 0.01f) {
                rc = tr_projectile_kill(sim, proj);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        proj->ai[0] = 15.0f;
        proj->velocity.y += 0.2f;
    }
    if (proj->local_ai[0] > 0.0f) {
        int32_t num163 = 5;
        int32_t max_value = num163;
        float cx, cy, ox, oy, vx, vy;
        int32_t ds;

        proj->local_ai[0] -= 1.0f;
        if (proj->local_ai[0] < 20.0f)
            max_value = num163 + num163;
        if (proj->local_ai[0] < 10.0f)
            max_value = num163 + num163 + num163;
        if (tr_rng_next_max(&sim->main_rand, max_value, 18586u) == 0) {
            cx = proj->position.x + (float)(proj->width / 2);
            cy = proj->position.y + (float)(proj->height / 2);
            s14_circ(sim, (float)(proj->width / 2), (float)(proj->height / 2), 18587u, &ox, &oy);
            rc = s14_dust_perfect(sim, cx + ox, cy + oy, 31, 0, 0.0f, 0.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 0.33f, 0.33f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "scale", 0.7f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (tr_rng_next_max(&sim->main_rand, max_value, 18593u) == 0) {
            cx = proj->position.x + (float)(proj->width / 2);
            cy = proj->position.y + (float)(proj->height / 2);
            s14_circ(sim, (float)(proj->width / 2), (float)(proj->height / 2), 18594u, &ox, &oy);
            s14_circ(sim, 3.0f, 3.0f, 18594u, &vx, &vy);
            rc = s14_dust_perfect(sim, cx + ox, cy + oy, 228, 1, vx, vy, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "scale", 0.6f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 0.33f, 0.33f);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if (proj->velocity.y > 16.0f) /* Projectile.cs 18851-18852. */
        proj->velocity.y = 16.0f;
    return TR_TICK_OK;
}

static int boulder_of_earth_explosion(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Projectile.MakeBoulderOfEarthExplosion. Projectile.cs 15197-15233. */
    float spread = 20.0f;
    int32_t fluff = 10, dist_fluff = 50, layer_start = 1, num = 6, num2, i;
    float len = (float)sqrt((double)(proj->velocity.x * proj->velocity.x
                                     + proj->velocity.y * proj->velocity.y));
    int rc;

    proj->local_ai[0] = 40.0f;
    if (len < 8.0f || fabsf(proj->velocity.y) < 4.0f) {
        spread = 15.0f;
        fluff = 7;
        dist_fluff = 30;
        num = 4;
    }
    if (len < 4.0f || fabsf(proj->velocity.y) < 2.0f) {
        spread = 15.0f;
        fluff = 7;
        dist_fluff = 30;
        num = 2;
        layer_start = 0;
    }
    num2 = num - 2;
    if (num2 < 1)
        num2 = 1;
    rc = tr_projectile_create_ground_explosion(sim, proj, spread, fluff, dist_fluff, layer_start,
                                               num, num2);
    if (rc != TR_TICK_OK)
        return rc;
    for (i = 0; i < 10; i++) {
        float cx = proj->position.x + (float)(proj->width / 2);
        float cy = proj->position.y + (float)(proj->height / 2);
        float ox, oy, vx, vy;
        int32_t ds;

        s14_circ(sim, (float)(proj->width / 2), (float)(proj->height / 2), 15226u, &ox, &oy);
        s14_circ(sim, 3.0f, 3.0f, 15226u, &vx, &vy);
        rc = s14_dust_perfect(sim, cx + ox, cy + oy, 228, 1, vx, vy, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "scale", 0.6f);
        if (rc == TR_TICK_OK && i < 5) {
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(sim, ds, "scale", 1.8f);
        }
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_014_kill_261(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Projectile.cs 53982-53999. Sound skipped (dedServ). */
    int32_t i;
    int rc;

    for (i = 0; i < 15; i++) {
        int32_t ds = 6000;

        rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width, proj->height,
                             148, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 2.0f, 2.0f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_add_velocity(sim, ds, 0.0f, -0.4f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    for (i = 0; i < 3; i++) {
        int32_t ds = 6000;

        rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width, proj->height,
                             228, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 2.0f, 2.0f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_mul(sim, ds, 0.8f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_add_velocity(sim, ds, 0.0f, -0.3f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_014(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 14 has no sim");
    if (!tr_projectile_style14_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 14 type=%d Projectile.cs 18420",
                                (int)proj->type);
    }

    /* Projectile.cs 18421-18550: type 870/473/352/346/196/53/277. */
    if (proj->type == 473 && sim->world.net_mode != 2) {
        /* Spelunker Glowstick. Projectile.cs 18424-18432. AddSpotToCheck
         * feeds the client tile glow only. */
        proj->local_ai[0] += 1.0f;
        if (proj->local_ai[0] >= 10.0f)
            proj->local_ai[0] = 0.0f;
    }
    if (proj->type == 352) {
        /* Projectile.cs 18434-18449. */
        if (proj->local_ai[1] == 0.0f)
            proj->local_ai[1] = 1.0f;
        proj->alpha += (int32_t)(25.0f * proj->local_ai[1]);
        if (proj->alpha <= 0) {
            proj->alpha = 0;
            proj->local_ai[1] = 1.0f;
        } else if (proj->alpha >= 255) {
            proj->alpha = 255;
            proj->local_ai[1] = -1.0f;
        }
        proj->scale += proj->local_ai[1] * 0.01f;
    }
    if (proj->type == 346) {
        /* Everscream ornament. Projectile.cs 18451-18476. Sound is
         * presentation. */
        if (proj->local_ai[0] == 0.0f)
            proj->local_ai[0] = 1.0f;
        proj->frame = tr_f32_to_i32(proj->ai[1]);
        {
            /* Projectile.cs 18459-18461. */
            int lrc = proj->frame == 0
                          ? tr_light_add_center(sim, proj->position.x, proj->position.y,
                                                proj->width, proj->height, 0.25f, 0.2f, 0.0f)
                          : tr_light_add_center(sim, proj->position.x, proj->position.y,
                                                proj->width, proj->height, 0.15f, 0.15f, 0.15f);
            if (lrc != TR_TICK_OK)
                return lrc;
        }
        if (proj->owner == sim->world.my_player && proj->time_left == 1) {
            int32_t k;

            for (k = 0; k < 5; k++) {
                float cx = proj->position.x + (float)(proj->width / 2);
                float cy = proj->position.y + (float)(proj->height / 2);
                float a = (float)tr_rng_next_range(&sim->main_rand, -20, 21, 18463u);
                float b = (float)tr_rng_next_range(&sim->main_rand, -20, 0, 18464u);
                float d = (float)sqrt((double)(a * a + b * b));
                int32_t ps = 1000;
                int rc;

                d = 10.0f / d;
                a *= d;
                b *= d;
                a *= 1.0f + (float)tr_rng_next_range(&sim->main_rand, -30, 31, 18469u) * 0.01f;
                b *= 1.0f + (float)tr_rng_next_range(&sim->main_rand, -30, 31, 18470u) * 0.01f;
                rc = tr_projectile_new(sim, cx, cy, a, b, 347, 40, 0.0f, sim->world.my_player,
                                       0.0f, proj->ai[1], 0.0f, &ps);
                if (rc != TR_TICK_OK)
                    return rc;
                if (ps >= 0 && ps < TR_TICK_SIM_PROJECTILE_CAP) {
                    /* EntitySource_Parent(this): FindBannerToAssociateTo
                     * (Projectile.cs 9381) and ApplyStatsFromSource
                     * (Projectile.TML.cs 119-160). */
                    tr_tick_projectile_t *c = &sim->projectiles[ps];

                    c->banner_id_to_respond_to = proj->banner_id_to_respond_to;
                    c->original_damage = c->damage;
                    c->crit += proj->crit;
                    c->armor_penetration += proj->armor_penetration;
                }
            }
        }
    }

    if (proj->type == 196) {
        /* Smoke bomb. Projectile.cs 18478-18491. */
        int32_t n = tr_rng_next_range(&sim->main_rand, 1, 3, 18479u), k;

        for (k = 0; k < n; k++) {
            int32_t ds = 6000;
            float vx = 0.0f, vy = 0.0f;
            int rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                     proj->height, 31, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.0f, &ds);
            tr_ck_value_t *o;

            if (rc != TR_TICK_OK)
                return rc;
            o = tr_npc_dust_obj(sim, ds);
            if (o) {
                tr_ck_value_t *a = tr_ck_obj_field_fast(o, "alpha");

                if (a && a->kind == TR_CK_KIND_I32)
                    a->u.i32 += tr_rng_next_max(&sim->main_rand, 100, 18483u);
                else
                    (void)tr_rng_next_max(&sim->main_rand, 100, 18483u);
                /* The tree pool is still the live copy; mirror the slot into
                 * sim->dust[] for the typed readers landing later. */
                rc = tr_world_dust_typed_sync_slot(sim, ds);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            rc = tr_npc_dust_scale_velocity(sim, ds, 0.3f, 0.3f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
            if (rc != TR_TICK_OK)
                return rc;
            vx += (float)tr_rng_next_range(&sim->main_rand, -10, 11, 18486u) * 0.025f;
            vy -= 0.4f + (float)tr_rng_next_range(&sim->main_rand, -3, 14, 18487u) * 0.15f;
            rc = tr_npc_dust_set_vec2(sim, ds, "velocity", vx, vy);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_f32(
                    sim, ds, "fadeIn",
                    1.25f + (float)tr_rng_next_max(&sim->main_rand, 20, 18488u) * 0.15f);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if (proj->type == 53) {
        /* Sticky glowstick. Projectile.cs 18493-18526: try/catch. */
        const tr_world_t *w = &sim->ck->world;
        int32_t a = tr_f32_to_i32(proj->position.x / 16.0f) - 1;
        int32_t b = tr_f32_to_i32((proj->position.x + (float)proj->width) / 16.0f) + 2;
        int32_t c = tr_f32_to_i32(proj->position.y / 16.0f) - 1;
        int32_t d = tr_f32_to_i32((proj->position.y + (float)proj->height) / 16.0f) + 2;
        int32_t i, j;

        if (a < 0)
            a = 0;
        if (b > sim->world.max_tiles_x)
            b = sim->world.max_tiles_x;
        if (c < 0)
            c = 0;
        if (d > sim->world.max_tiles_y)
            d = sim->world.max_tiles_y;
        for (i = a; i < b; i++) {
            for (j = c; j < d; j++) {
                size_t id = tr_tile_id(w, i, j);
                uint32_t bits = w->state[id].bits;
                int32_t t = (int32_t)w->tile_type[id];
                float vx = (float)(i * 16), vy = (float)(j * 16);

                if ((bits & TR_STATE_ACTIVE) == 0 || (bits & TR_STATE_ACTUATED) != 0 || t >= 699
                    || !sim->world.tile_solid[t] || sim->world.tile_solid_top[t])
                    continue;
                if (proj->position.x + (float)proj->width > vx && proj->position.x < vx + 16.0f
                    && proj->position.y + (float)proj->height > vy
                    && proj->position.y < vy + 16.0f) {
                    proj->velocity.x = 0.0f;
                    proj->velocity.y = -0.2f;
                }
            }
        }
    }

    if (proj->type == 277) {
        /* Plantera thorn ball. Projectile.cs 18530-18550. */
        if (proj->alpha > 0) {
            proj->alpha -= 30;
            if (proj->alpha < 0)
                proj->alpha = 0;
        }
        if (tr_npc_expert_mode(sim)) {
            tr_tick_vec2_t pc;
            int32_t pi;
            const tr_tick_player_t *tp;
            float tx, ty, inv, l;

            pc.x = proj->position.x + (float)(proj->width / 2);
            pc.y = proj->position.y + (float)(proj->height / 2);
            pi = tr_projectile_find_closest_player(sim, pc, 1, 1);
            if (pi < 0 || pi >= TR_TICK_SIM_PLAYER_CAP)
                return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "277 FindClosest Projectile.cs 18538");
            tp = &sim->players[pi];
            tx = tp->position.x + (float)(tp->width / 2) - pc.x;
            ty = tp->position.y + (float)(tp->height / 2) - pc.y;
            inv = 1.0f / (float)sqrt((double)(tx * tx + ty * ty));
            tx *= inv;
            ty *= inv;
            tx *= 12.0f;
            (void)ty;
            proj->velocity.x = (proj->velocity.x * (float)(200 - 1) + tx) / 200.0f;
            l = (float)sqrt((double)(proj->velocity.x * proj->velocity.x
                                     + proj->velocity.y * proj->velocity.y));
            if (l > 16.0f) {
                inv = 1.0f / l;
                proj->velocity.x *= inv;
                proj->velocity.y *= inv;
                proj->velocity.x *= 16.0f;
                proj->velocity.y *= 16.0f;
            }
        }
    }

    /* Projectile.cs 18552-18686: type 261/277/378/483/538. Types 24 and 50
     * fall through to the default gravity/friction arm. */
    if (proj->type == 261)
        return ai_261(sim, proj);
    if (proj->type == 277) {
        /* Projectile.cs 18601-18614. */
        proj->ai[0] += 1.0f;
        if (proj->ai[0] > 15.0f) {
            proj->ai[0] = 15.0f;
            if (proj->velocity.y == 0.0f && proj->velocity.x != 0.0f) {
                proj->velocity.x *= 0.97f;
                if ((double)proj->velocity.x > -0.01 && (double)proj->velocity.x < 0.01) {
                    int krc = tr_projectile_kill(sim, proj);

                    if (krc != TR_TICK_OK)
                        return krc;
                }
            }
            proj->velocity.y += 0.2f;
        }
        proj->rotation += proj->velocity.x * 0.05f;
        if (proj->velocity.y > 16.0f) /* Projectile.cs 18851-18852. */
            proj->velocity.y = 16.0f;
        return TR_TICK_OK;
    }
    if (proj->type == 483) {
        /* Projectile.cs 18647-18665. */
        proj->ai[0] += 1.0f;
        if (proj->ai[0] > 5.0f) {
            if (proj->owner == sim->world.my_player
                && proj->ai[0] > (float)tr_rng_next_range(&sim->main_rand, 20, 130, 18650u)) {
                int krc = tr_projectile_kill(sim, proj);

                if (krc != TR_TICK_OK)
                    return krc;
            }
            if (proj->velocity.y == 0.0f && proj->velocity.x != 0.0f) {
                proj->velocity.x *= 0.97f;
                if ((double)proj->velocity.x > -0.01 && (double)proj->velocity.x < 0.01) {
                    proj->velocity.x = 0.0f;
                    proj->net_update = 1;
                }
            }
            proj->velocity.y += 0.3f;
            proj->velocity.x *= 0.99f;
        }
        proj->rotation += proj->velocity.x * 0.05f;
        if (proj->velocity.y > 16.0f)
            proj->velocity.y = 16.0f;
        return TR_TICK_OK;
    }

    if (proj->type == 538) {
        /* Twinkle sparkle. Projectile.cs 18667-18686, 18705-18730 (critters lane). */
        int rc;
        proj->ai[0] += 1.0f;
        if (proj->ai[0] > 60.0f || proj->velocity.y >= 0.0f) {
            proj->alpha += 6;
            proj->velocity.x *= 0.5f;
            proj->velocity.y *= 0.5f;
        } else if (proj->ai[0] > 5.0f) {
            proj->velocity.y += 0.1f;
            proj->velocity.x *= 1.025f;
            proj->alpha -= 23;
            proj->scale = 0.8f * (255.0f - (float)proj->alpha) / 255.0f;
            if (proj->alpha < 0)
                proj->alpha = 0;
        }
        if (proj->alpha >= 255 && proj->ai[0] > 5.0f)
            return tr_projectile_kill(sim, proj);
        if (proj->local_ai[1] == 0.0f)
            proj->local_ai[1] = 1.0f;
        if (proj->velocity.y < 0.0f && proj->ai[0] < 60.0f) {
            float cx = proj->position.x + (float)(proj->width / 2);
            float cy = proj->position.y + (float)(proj->height / 2);
            if (tr_rng_next_max(&sim->main_rand, 4, 18715u) == 0) {
                int32_t ds = 6000;
                float vx, vy;
                rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                     proj->height, 180, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.0f, &ds);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_vec2(sim, ds, "position", cx, cy);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_scale_plus(sim, ds,
                                                (float)tr_rng_next_max(&sim->main_rand, 50, 18719u) * 0.01f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_vec2(sim, ds, "velocity", vx, vy - 2.0f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
            if (tr_rng_next_max(&sim->main_rand, 6, 18723u) == 0) {
                int32_t ds = 6000;
                rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                     proj->height, 176, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.0f, &ds);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_vec2(sim, ds, "position", cx, cy);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_scale_plus(sim, ds,
                                                0.3f + (float)tr_rng_next_max(&sim->main_rand, 50, 18727u) * 0.01f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_scale_velocity(sim, ds, 0.1f, 0.1f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        if (proj->velocity.y > 16.0f)
            proj->velocity.y = 16.0f;
        return TR_TICK_OK;
    }

    if (proj->type == 378) {
        /* Spider egg. Projectile.cs 18616-18645. Sound is presentation. */
        int32_t ex = tr_f32_to_i32(proj->position.x), ey = tr_f32_to_i32(proj->position.y);
        int32_t n;

        if (proj->local_ai[0] == 0.0f)
            proj->local_ai[0] += 1.0f;
        for (n = 0; n < 200 && n < sim->npc_count; n++) {
            const tr_tick_npc_t *c = &sim->npcs[n];

            /* NPC.CanBeChasedBy(this, ignoreDontTakeDamage: true). NPC.cs 73489. */
            if (!c->active || !c->chaseable || c->life_max <= 5 || c->friendly || c->immortal)
                continue;
            if (ex < tr_f32_to_i32(c->position.x) + c->width
                && tr_f32_to_i32(c->position.x) < ex + proj->width
                && ey < tr_f32_to_i32(c->position.y) + c->height
                && tr_f32_to_i32(c->position.y) < ey + proj->height)
                return tr_projectile_kill(sim, proj);
        }
        proj->ai[0] += 1.0f;
        if (proj->ai[0] > 10.0f) {
            proj->ai[0] = 90.0f;
            if (proj->velocity.y == 0.0f && proj->velocity.x != 0.0f) {
                proj->velocity.x *= 0.96f;
                if ((double)proj->velocity.x > -0.01 && (double)proj->velocity.x < 0.01) {
                    int krc = tr_projectile_kill(sim, proj);

                    if (krc != TR_TICK_OK)
                        return krc;
                }
            }
            proj->velocity.y += 0.2f;
        }
        proj->rotation += proj->velocity.x * 0.1f;
        if (proj->velocity.y > 16.0f) /* Projectile.cs 18851-18852. */
            proj->velocity.y = 16.0f;
        return TR_TICK_OK;
    }

    /* Projectile.cs 18687-18703. Default ground-projectile gravity. */
    proj->ai[0] += 1.0f;
    if (proj->ai[0] > 5.0f) {
        proj->ai[0] = 5.0f;
        if (proj->velocity.y == 0.0f && proj->velocity.x != 0.0f) {
            proj->velocity.x *= 0.97f;
            if ((double)proj->velocity.x > -0.01
                && (double)proj->velocity.x < 0.01) {
                proj->velocity.x = 0.0f;
                proj->net_update = 1;
            }
        }
        proj->velocity.y += 0.2f;
    }
    proj->rotation += proj->velocity.x * 0.1f;

    /* Projectile.cs 18705-18849: type 538/450/480/326-328/400-402. */
    if (proj->type == 450 || proj->type == 480) {
        /* Projectile.cs 18732-18791: 450 (dust 228, Next(2) / Next(4)) and
         * 480 (dust 75, always then Next(2)). Sound is presentation. */
        int is450 = proj->type == 450;
        int32_t dt = is450 ? 228 : 75;
        int k;

        if (is450 && proj->ai[1] == 0.0f)
            proj->ai[1] = 1.0f;
        if (!is450)
            proj->alpha = 255;
        for (k = 0; k < 2; k++) {
            int32_t ds = 6000;
            float px = 0.0f, py = 0.0f;
            int rc;

            if (is450) {
                if (tr_rng_next_max(&sim->main_rand, k == 0 ? 2 : 4, k == 0 ? 18738u : 18747u)
                    != 0)
                    continue;
            } else if (k == 1 && tr_rng_next_max(&sim->main_rand, 2, 18783u) != 0) {
                continue;
            }
            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, dt, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_get_vec2(sim, ds, "position", &px, &py);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "position", px - 2.0f, py + 2.0f);
            if (rc != TR_TICK_OK)
                return rc;
            rc = tr_npc_dust_scale_plus(sim, ds,
                                        (k == 0 ? 0.0f : 0.3f)
                                            + (float)tr_rng_next_max(&sim->main_rand, 50,
                                                                     18742u) * 0.01f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK) {
                if (k == 0) {
                    float vx = 0.0f, vy = 0.0f;

                    rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_set_vec2(sim, ds, "velocity", vx, vy - 2.0f);
                } else {
                    rc = tr_npc_dust_scale_velocity(sim, ds, 0.1f, 0.1f);
                }
            }
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (is450) {
            if (++proj->frame_counter >= 3) {
                proj->frame_counter = 0;
                if (++proj->frame >= 5)
                    proj->frame = 0;
            }
            if ((double)proj->velocity.y < 0.25 && (double)proj->velocity.y > 0.15)
                proj->velocity.x *= 0.8f;
            proj->rotation = (0.0f - proj->velocity.x) * 0.05f;
        }
    }
    if (proj->type >= 326 && proj->type <= 328) {
        /* Projectile.cs 18793-18814. The sound is presentation. */
        if (proj->wet) {
            int krc = tr_projectile_kill(sim, proj);

            if (krc != TR_TICK_OK)
                return krc;
        }
        if (proj->ai[1] == 0.0f)
            proj->ai[1] = 1.0f;
        if (tr_rng_next_max(&sim->main_rand, 3, 18802u) != 0) {
            int32_t ds = 6000;
            int rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                     proj->height, 6, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);

            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_add_velocity(sim, ds, 0.0f, -2.0f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_plus(sim, ds,
                                            (float)tr_rng_next_double(&sim->main_rand, 18806u)
                                                * 0.8f + 0.3f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_add_velocity(sim, ds, proj->velocity.x * 1.0f,
                                              proj->velocity.y * 1.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if ((double)proj->velocity.y < 0.25 && (double)proj->velocity.y > 0.15)
            proj->velocity.x *= 0.8f;
        proj->rotation = (0.0f - proj->velocity.x) * 0.05f;
    }

    if (proj->type >= 400 && proj->type <= 402) {
        /* Molotov fires. Projectile.cs 18818-18848. Real Dust.NewDust. */
        int32_t ds = 6000;
        float px = 0.0f, py = 0.0f;
        int rc;

        if (proj->wet) {
            rc = tr_projectile_kill(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
        rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width, proj->height,
                             6, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.0f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_get_vec2(sim, ds, "position", &px, &py);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_vec2(sim, ds, "position", px - 2.0f, py + 2.0f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_plus(sim, ds,
                                        (float)tr_rng_next_max(&sim->main_rand, 50, 18827u)
                                            * 0.01f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_add_velocity(sim, ds, 0.0f, -2.0f);
        if (rc != TR_TICK_OK)
            return rc;
        if (tr_rng_next_max(&sim->main_rand, 2, 18830u) == 0) {
            ds = 6000;
            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 6, 0.0f, 0.0f, 100, 0, 0, 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_get_vec2(sim, ds, "position", &px, &py);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "position", px - 2.0f, py + 2.0f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_plus(
                    sim, ds,
                    0.3f + (float)tr_rng_next_max(&sim->main_rand, 50, 18835u) * 0.01f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 0.1f, 0.1f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if ((double)proj->velocity.y < 0.25 && (double)proj->velocity.y > 0.15)
            proj->velocity.x *= 0.8f;
        proj->rotation = (0.0f - proj->velocity.x) * 0.05f;
    }

    /* Projectile.cs 18851-18852. */
    if (proj->velocity.y > 16.0f)
        proj->velocity.y = 16.0f;
    return TR_TICK_OK;
}

int tr_projectile_ai_style_014_on_tile_collide(tr_tick_sim_t *sim,
                                               tr_tick_projectile_t *proj,
                                               tr_tick_vec2_t last)
{
    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 14 collide has no sim");
    if (!tr_projectile_style14_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented OnTileCollide aiStyle 14 type=%d Projectile.cs 15022",
                                (int)proj->type);
    }

    /* Projectile.cs 15023-15055: type 928/261/326-328/400-402/870. Types 24
     * and 50 skip them. */
    if (proj->type == 261
        && ((proj->velocity.x != last.x && (last.x < -3.0f || last.x > 3.0f))
            || (proj->velocity.y != last.y && (last.y < -3.0f || last.y > 3.0f)))) {
        /* Projectile.cs 15034-15041. Sound skipped (dedServ). */
        int32_t n;
        int rc;

        for (n = 0; n < 10; n++) {
            rc = tr_projectile_hit_tiles(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
        rc = boulder_of_earth_explosion(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (proj->type == 928) {
        /* Projectile.cs 15023-15031: older same-owner copies past the second
         * fade out. The scan starts at index 1000 (out of range). */
        int32_t n50 = 0, k;
        int32_t me = (int32_t)(proj - sim->projectiles);

        for (k = 999; k >= 0; k--) {
            tr_tick_projectile_t *o = &sim->projectiles[k];

            if (k != me && o->active && o->owner == proj->owner && o->type == proj->type) {
                n50++;
                if (n50 >= 2 && proj->time_left > o->time_left && o->time_left > 30)
                    o->time_left = 2;
            }
        }
    }

    /* Projectile.cs 15056-15088. */
    if (proj->type >= 400 && proj->type <= 402) {
        /* Projectile.cs 15046-15049: no Y bounce. */
        if (proj->velocity.x != last.x)
            proj->velocity.x = last.x * -0.1f;
    } else if (proj->type == 50) {
        if (proj->velocity.x != last.x)
            proj->velocity.x = last.x * -0.2f;
        if (proj->velocity.y != last.y && (double)last.y > 1.5)
            proj->velocity.y = last.y * -0.2f;
    } else if (proj->type >= 326 && proj->type <= 328) {
        /* Projectile.cs 15043-15044, then the default bounce 15082-15088. */
        if (proj->velocity.x != last.x)
            proj->velocity.x = last.x * -0.1f;
        if (proj->velocity.x != last.x)
            proj->velocity.x = last.x * -0.5f;
        if (proj->velocity.y != last.y && last.y > 1.0f)
            proj->velocity.y = last.y * -0.5f;
    } else if (proj->type == 185) {
        /* Projectile.cs 15063-15069. */
        if (proj->velocity.x != last.x)
            proj->velocity.x = last.x * -0.9f;
        if (proj->velocity.y != last.y && last.y > 1.0f)
            proj->velocity.y = last.y * -0.9f;
    } else if (proj->type == 277) {
        /* Projectile.cs 15070-15076. */
        if (proj->velocity.x != last.x)
            proj->velocity.x = last.x * -0.9f;
        if (proj->velocity.y != last.y && last.y > 3.0f)
            proj->velocity.y = last.y * -0.9f;
    } else if (proj->type == 480) {
        /* Projectile.cs 15077: no bounce. */
    } else if (proj->type == 450) {
        if (proj->velocity.x != last.x)
            proj->velocity.x = last.x * -0.1f;
    } else if (proj->type == 24 || proj->type == 352 || proj->type == 346
               || proj->type == 378 || proj->type == 538 || proj->type == 53
               || proj->type == 183 || proj->type == 196 || proj->type == 483
               || proj->type == 928 || proj->type == 473 || proj->type == 261) {
        /* Default bounce at Projectile.cs 15082-15088 (not 50/185/277/480/450). */
        if (proj->velocity.x != last.x)
            proj->velocity.x = last.x * -0.5f;
        if (proj->velocity.y != last.y && last.y > 1.0f)
            proj->velocity.y = last.y * -0.5f;
    } else {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented OnTileCollide aiStyle 14 type=%d Projectile.cs 15022",
                                (int)proj->type);
    }
    return TR_TICK_OK;
}
