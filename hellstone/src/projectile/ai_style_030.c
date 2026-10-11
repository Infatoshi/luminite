/* Exact port of Projectile.VanillaAI aiStyle 30 (mushroom spores).
 * Oracle: Projectile.cs 19812-19906 inline body. Census ai_styles.json
 * projectile style=30. Kill visuals at Projectile.cs 53846-53854 (type 335).
 *
 * Supported types: 131 (Mushroom Spore), 335 (Flower Petal / ornament), 907
 * (Ornament Star, Christmas Tree Sword 1928). Dust.NewDust is real;
 * PlaySound is skipped under Main.dedServ. Type 131 has tileCollide false
 * and expires via alpha; type 335 collides and kills through the Update
 * shell default OnTileCollide.
 */

#include "terraria/npc/combat.h"
#include "terraria/projectile/projectile_ai.h"

#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/rotate.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

static const int32_t k_style30_types[] = { 131, 335, 907 };

int tr_projectile_style30_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style30_types) / sizeof(k_style30_types[0]); i++) {
        if (k_style30_types[i] == type)
            return 1;
    }
    return 0;
}

static float vec_len(tr_tick_vec2_t v)
{
    return (float)sqrt((double)(v.x * v.x + v.y * v.y));
}

int tr_projectile_ai_style_030_kill_visuals(tr_tick_sim_t *sim,
                                            tr_tick_projectile_t *proj)
{
    int n;
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 30 Kill has no sim");
    if (!tr_projectile_style30_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Kill aiStyle 30 type=%d Projectile.cs 53846",
                                (int)proj->type);
    }

    if (proj->type == 907) {
        /* Projectile.cs 54471-54518, type 907 arm. Sound skipped (dedServ). */
        for (n = 0; n < 10; n++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 58, proj->velocity.x * 0.1f,
                                 proj->velocity.y * 0.1f, 150, 0, 0, 0, 0, 1.2f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 0.75f, 0.75f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        for (n = 0; n < 3; n++) {
            int32_t gs = 600;
            int32_t gt = tr_rng_next_range(&sim->main_rand, 16, 18, 54506u);
            float gvx = 0.0f, gvy = 0.0f;

            rc = tr_npc_gore_new_slot(sim, proj->position.x, proj->position.y,
                                      proj->velocity.x * 0.05f, proj->velocity.y * 0.05f, gt,
                                      1.0f, &gs);
            if (rc == TR_TICK_OK)
                rc = tr_npc_gore_get_vec2(sim, gs, "velocity", &gvx, &gvy);
            if (rc == TR_TICK_OK)
                rc = tr_npc_gore_set_vec2(sim, gs, "velocity", gvx * 0.5f, gvy * 0.5f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }

    /* Type 131 has no Kill visual branch. Projectile.cs 50708. */
    if (proj->type == 131)
        return TR_TICK_OK;

    /* Projectile.cs 53846-53854. PlaySound skipped under dedServ. */
    for (n = 0; n < 20; n++) {
        int32_t ds;

        rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                             proj->height, 90 - tr_f32_to_i32(proj->ai[1]), 0.0f, 0.0f, 0, 0, 0,
                             0, 0, 1.0f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "scale", 0.8f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int style30_type335(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int32_t num269;
    int32_t n_next;
    int32_t len_i;
    int rc;
    float len;

    /* Projectile.cs 19851-19897. */
    num269 = tr_f32_to_i32(proj->ai[1]);
    proj->frame = num269;
    if (proj->ai[0] < 0.0f) {
        proj->velocity.y += 0.25f;
        if (proj->velocity.y > 14.0f)
            proj->velocity.y = 14.0f;
    } else {
        len = vec_len(proj->velocity);
        len_i = tr_f32_to_i32(len);
        n_next = 8 - len_i;
        if (n_next < 4)
            n_next = 4;
        if (tr_rng_next_max(&sim->main_rand, n_next, 19859u) == 0) {
            /* Projectile.cs 19860-19878. */
            uint8_t cr = 255, cg = 255, cb = 255;
            int32_t ds;

            if (num269 == 0) {
                cg = 100;
                cb = 100;
            } else if (num269 == 1) {
                cr = 100;
                cb = 100;
            } else if (num269 == 2) {
                cr = 100;
                cg = 100;
            } else if (num269 == 3) {
                cb = 100;
            }
            rc = tr_npc_dust_new(sim, proj->position.x + 5.0f, proj->position.y + 5.0f,
                                 proj->width - 10, proj->height - 10, 43, 0.0f, 0.0f, 254, cr,
                                 cg, cb, 255, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "velocity", proj->velocity.x * 0.75f,
                                          proj->velocity.y * 0.75f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        proj->velocity.x *= 0.95f;
        proj->velocity.y *= 0.95f;
    }

    len = vec_len(proj->velocity);
    if (proj->ai[0] >= 0.0f && len < 0.25f) {
        if (proj->velocity.x != 0.0f || proj->velocity.y != 0.0f) {
            proj->velocity.x = 0.0f;
            proj->velocity.y = 0.0f;
            if (sim->world.net_mode != 1) {
                proj->ai[0] = 50.0f;
                proj->net_update = 1;
            }
        }
        proj->ai[0] -= 1.0f;
    }

    proj->local_ai[0] += 1.0f;
    proj->rotation = (float)sin((double)(proj->local_ai[0] / 10.0f));
    return TR_TICK_OK;
}

static int style30_type907(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Projectile.cs 19814-19849. */
    float num262 = 100.0f;
    float num263 = num262 - 50.0f;
    float num266;
    int32_t n_next;
    int rc;

    n_next = 8 - tr_f32_to_i32(vec_len(proj->velocity));
    if (n_next < 4)
        n_next = 4;
    if (tr_rng_next_max(&sim->main_rand, n_next, 19817u) == 0) {
        int32_t num264 = 5;
        int32_t ds = 6000;

        rc = tr_npc_dust_new(sim, proj->position.x + (float)num264,
                             proj->position.y + (float)num264, proj->width - num264 * 2,
                             proj->height - num264 * 2, 43, 0.0f, 0.0f, 254, 255, 255, 0, 255,
                             1.0f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_vec2(sim, ds, "velocity", proj->velocity.x * 0.75f,
                                      proj->velocity.y * 0.75f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (proj->ai[0] > num263) {
        proj->velocity.x *= 0.9f;
        proj->velocity.y *= 0.9f;
        proj->rotation *= 0.9f;
    } else {
        proj->rotation += 0.2f;
        if (proj->rotation > (float)3.14159265358979323846 * 2.0f)
            proj->rotation -= (float)3.14159265358979323846 * 2.0f;
    }
    num266 = proj->ai[0];
    proj->ai[0] += 1.0f;
    if (sim->world.my_player == proj->owner && proj->ai[0] < num263
        && fmodf(proj->ai[0], 10.0f) == 0.0f) {
        int32_t me = (int32_t)(proj - sim->projectiles);
        float num267 = (float)3.14159265358979323846 / 2.0f
                       * (float)((fmodf(proj->ai[0], 20.0f) != 0.0f) ? 1 : -1);
        float t = proj->ai[0] / num263;
        float mag, l;
        tr_tick_vec2_t v3;
        int32_t r2, r4, ps = -1;

        num267 *= (float)((me % 2 != 0) ? 1 : -1);
        num267 += (float)tr_rng_next_range(&sim->main_rand, -5, 5, 19839u)
                  * (0.2f + (0.03f - 0.2f) * t);
        v3 = tr_rotated_by(proj->velocity.x, proj->velocity.y, (double)num267);
        /* SafeNormalize(Vector2.Zero). */
        if ((v3.x == 0.0f && v3.y == 0.0f) || isnan(v3.x) || isnan(v3.y)) {
            v3.x = 0.0f;
            v3.y = 0.0f;
        } else {
            l = 1.0f / (float)sqrt((double)(v3.x * v3.x + v3.y * v3.y));
            v3.x *= l;
            v3.y *= l;
        }
        r2 = tr_rng_next_max(&sim->main_rand, 2, 19842u);
        mag = (num263 - proj->ai[0]) / num263 * (7.0f + (-2.0f + (float)r2 * 2.0f));
        if (mag < 2.5f)
            mag = 2.5f;
        v3.x *= mag;
        v3.y *= mag;
        r4 = tr_rng_next_max(&sim->main_rand, 4, 19843u);
        rc = tr_projectile_new(sim, proj->position.x + (float)(proj->width / 2),
                               proj->position.y + (float)(proj->height / 2), v3.x, v3.y, 335,
                               proj->damage, proj->knock_back * 0.25f, proj->owner, 0.0f,
                               (float)r4, 0.0f, &ps);
        if (rc != TR_TICK_OK)
            return rc;
        if (ps >= 0 && ps < TR_TICK_SIM_PROJECTILE_CAP) {
            /* GetProjectileSource_FromThis stacks crit and armor penetration
             * (Projectile.TML.cs 143-159). */
            sim->projectiles[ps].crit += proj->crit;
            sim->projectiles[ps].armor_penetration += proj->armor_penetration;
            sim->proj_original_crit[ps] += sim->proj_original_crit[me];
            sim->proj_original_armor_pen[ps] += sim->proj_original_armor_pen[me];
        }
    }
    if (num266 <= num263 && proj->ai[0] > num263)
        proj->net_update = 1;
    if (proj->ai[0] > num262)
        return tr_projectile_kill(sim, proj);
    return TR_TICK_OK;
}

int tr_projectile_ai_style_030(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 30 has no sim");
    if (!tr_projectile_style30_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 30 type=%d Projectile.cs 19812",
                                (int)proj->type);
    }

    if (proj->type == 907)
        return style30_type907(sim, proj);
    if (proj->type == 335)
        return style30_type335(sim, proj);

    /* Projectile.cs 19899-19905. Mushroom Spore 131 default arm. */
    proj->velocity.x *= 0.8f;
    proj->velocity.y *= 0.8f;
    proj->rotation += 0.2f;
    proj->alpha += 4;
    if (proj->alpha >= 255) {
        rc = tr_projectile_kill(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}
