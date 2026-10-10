/* Exact port of Projectile.VanillaAI aiStyle 14 (ProjAIStyleID.GroundProjectile).
 * Oracle: Projectile.cs 18420-18853 inline body, OnTileCollide 15022-15089.
 * Census ai_styles.json projectile style=14.
 *
 * Supported types: 24 (Spiky Ball), 50 (Glowstick), 326-328 (Pumpking's
 * flaming jack-o'-lanterns) and 352 (Frost Moon ornament). Other
 * GroundProjectile types fail closed. Dust, lighting, and sound are presentation; dedServ
 * plus the Dust.NewDust screen cull skip them before RNG.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/npc/combat.h"
#include "terraria/rng_stream.h"

#include "terraria/projectile/projectile.h"
#include "terraria/npc/combat.h"
#include "terraria/rng_stream.h"
#include "terraria/numeric.h"

#include <math.h>

static const int32_t k_style14_types[] = { 24, 50, 326, 327, 328, 346, 352, 378, 400, 401, 402, 538 };

int tr_projectile_style14_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style14_types) / sizeof(k_style14_types[0]); i++) {
        if (k_style14_types[i] == type)
            return 1;
    }
    return 0;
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
        /* Everscream ornament. Projectile.cs 18451-18476. Sound and light
         * are presentation. */
        if (proj->local_ai[0] == 0.0f)
            proj->local_ai[0] = 1.0f;
        proj->frame = tr_f32_to_i32(proj->ai[1]);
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

    /* Projectile.cs 18552-18686: type 261/277/378/483/538. Types 24 and 50
     * fall through to the default gravity/friction arm. */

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
    } else if (proj->type == 24 || proj->type == 352 || proj->type == 346
               || proj->type == 378 || proj->type == 538) {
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
