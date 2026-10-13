/* Exact port of Projectile.VanillaAI aiStyle 29 (ProjAIStyleID.GemStaffBolt).
 * Oracle: Projectile.cs 19631-19812 inline body. Census ai_styles.json
 * projectile style=29. Kill visuals at Projectile.cs 52110-52170 (619, 620),
 * 52980-53038 (521, 522), 54648-54690 (121-126, 597, 731).
 *
 * Supported types: 121-126 (Amethyst Bolt through Diamond Bolt), 597, the
 * Crystal Serpent 521 / 522 and its 619 / 620 recolour, and 731.
 * Dust.NewDust is real; PlaySound is skipped under Main.dedServ.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/light.h"
#include "terraria/numeric.h"
#include "terraria/npc/combat.h"
#include "terraria/world/dust_update.h"
#include "terraria/projectile/projectile.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>

static const int32_t k_style29_types[] = { 121, 122, 123, 124, 125, 126, 597, 521, 522, 619,
                                           620, 731 };

int tr_projectile_style29_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style29_types) / sizeof(k_style29_types[0]); i++) {
        if (k_style29_types[i] == type)
            return 1;
    }
    return 0;
}

static float cx29(const tr_tick_projectile_t *p)
{
    return p->position.x + (float)(p->width / 2);
}

static float cy29(const tr_tick_projectile_t *p)
{
    return p->position.y + (float)(p->height / 2);
}

static int style29_dust_loop(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                             int times, float scale_mul, float vel_mul, float sx, float sy)
{
    /* Dust.NewDust(position, width, height, type - 121 + 86 (597: 262), sx,
     * sy, 50, default, 1.2f), noGravity, scale *= scale_mul, velocity *=
     * vel_mul (Projectile.cs 19798-19802 / 54651-54669). */
    int32_t dtype = proj->type == 597 ? 262 : proj->type - 121 + 86;
    int i;
    int rc;

    for (i = 0; i < times; i++) {
        int32_t slot = 6000;
        rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width, proj->height,
                             dtype, sx, sy, 50, 0, 0, 0, 0, 1.2f, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        rc = tr_npc_dust_set_bool(sim, slot, "noGravity", 1);
        if (rc == TR_TICK_OK && scale_mul != 1.0f)
            rc = tr_npc_dust_scale_mul(sim, slot, scale_mul);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, slot, vel_mul, vel_mul);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int set_pos_mix(tr_tick_sim_t *sim, int32_t ds, float wx, float wy, float w)
{
    /* position = (position + target * w) / (1 + w): w 1 is (p + c) / 2f
     * (multiply by 0.5), w 5 is (p + c * 5f) / 6f (multiply by 1 / 6). */
    float px = 0.0f, py = 0.0f;
    int rc = tr_npc_dust_get_vec2(sim, ds, "position", &px, &py);

    if (rc != TR_TICK_OK)
        return rc;
    if (w == 1.0f)
        return tr_npc_dust_set_vec2(sim, ds, "position", (px + wx) / 2.0f, (py + wy) / 2.0f);
    return tr_npc_dust_set_vec2(sim, ds, "position", (px + wx * 5.0f) * (1.0f / 6.0f),
                                (py + wy * 5.0f) * (1.0f / 6.0f));
}

static int serpent_head(tr_tick_sim_t *sim, tr_tick_projectile_t *proj, int32_t alpha)
{
    /* 521 (alpha 50) and 619 (alpha ai[0]). Projectile.cs 19633-19657,
     * 19691-19715. */
    int k;
    int rc;

    for (k = 0; k < 3; k++) {
        int32_t ds = 6000;

        rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width, proj->height,
                             254, proj->velocity.x, proj->velocity.y, alpha, 0, 0, 0, 0, 1.2f,
                             &ds);
        if (rc == TR_TICK_OK)
            rc = set_pos_mix(sim, ds, cx29(proj), cy29(proj), 1.0f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 0.5f, 0.5f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    for (k = 0; k < 2; k++) {
        int32_t ds = 6000;

        rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width, proj->height,
                             255, proj->velocity.x, proj->velocity.y, alpha, 0, 0, 0, 0, 0.4f,
                             &ds);
        if (rc == TR_TICK_OK) {
            if (k == 0)
                rc = set_pos_mix(sim, ds, cx29(proj), cy29(proj), 5.0f);
            else
                rc = set_pos_mix(sim, ds, cx29(proj) + proj->velocity.x / 2.0f,
                                 cy29(proj) + proj->velocity.y / 2.0f, 5.0f);
        }
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 0.1f, 0.1f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 1.0f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int serpent_shard(tr_tick_sim_t *sim, tr_tick_projectile_t *proj, int32_t dtype,
                         int32_t dtype2)
{
    /* 522 (dust 254 / 255) and 620 (dust ai[0] twice). Projectile.cs
     * 19659-19689, 19719-19749. */
    float num247;
    int k;
    int rc;

    proj->ai[1] += 1.0f;
    num247 = (60.0f - proj->ai[1]) / 60.0f;
    if (proj->ai[1] > 40.0f) {
        rc = tr_projectile_kill(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    }
    proj->velocity.y += 0.2f;
    if (proj->velocity.y > 18.0f)
        proj->velocity.y = 18.0f;
    proj->velocity.x *= 0.98f;
    for (k = 0; k < 2; k++) {
        int32_t ds = 6000;

        rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width, proj->height,
                             dtype, proj->velocity.x, proj->velocity.y, 50, 0, 0, 0, 0, 1.1f, &ds);
        if (rc == TR_TICK_OK)
            rc = set_pos_mix(sim, ds, cx29(proj), cy29(proj), 1.0f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 0.3f, 0.3f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_mul(sim, ds, num247);
        if (rc != TR_TICK_OK)
            return rc;
    }
    {
        int32_t ds = 6000;

        rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width, proj->height,
                             dtype2, proj->velocity.x, proj->velocity.y, 50, 0, 0, 0, 0, 0.6f,
                             &ds);
        if (rc == TR_TICK_OK)
            rc = set_pos_mix(sim, ds, cx29(proj), cy29(proj), 5.0f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 0.1f, 0.1f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 0.9f * num247);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_mul(sim, ds, num247);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int type731(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Projectile.cs 19751-19793. */
    const float num258 = 5.0f;
    int rc;

    if (++proj->frame_counter >= 4) {
        proj->frame_counter = 0;
        if (++proj->frame >= sim->world.proj_frames[proj->type])
            proj->frame = 0;
    }
    proj->alpha -= 15;
    if (proj->alpha < 0)
        proj->alpha = 0;
    proj->ai[0] += 1.0f;
    if (tr_f32_to_i32(proj->ai[0]) % 2 != 0 && tr_rng_next_max(&sim->main_rand, 4, 19763u) == 0)
        proj->ai[0] += 1.0f;
    switch (tr_f32_to_i32(proj->ai[0])) {
    case 10:
        proj->velocity.y -= num258;
        break;
    case 12:
        proj->velocity.y += num258;
        break;
    case 18:
        proj->velocity.y += num258;
        break;
    case 20:
        proj->velocity.y -= num258;
        proj->ai[0] = 0.0f;
        break;
    default:
        break;
    }
    if (tr_rng_next_max(&sim->main_rand, 3, 19781u) == 0) {
        int32_t ds = 6000;
        float vx = 0.0f, vy = 0.0f;

        rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width, proj->height,
                             226, proj->velocity.x, proj->velocity.y, 50, 0, 0, 0, 0, 0.4f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
        /* NewDustDirect NaN guard is moot: velocity is overwritten. */
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_vec2(sim, ds, "velocity",
                                      vx * 0.0f + proj->velocity.x * 0.5f,
                                      vy * 0.0f + proj->velocity.y * 0.5f);
        if (rc != TR_TICK_OK)
            return rc;
        if (tr_rng_next_max(&sim->main_rand, 3, 19785u) != 0) {
            rc = tr_npc_dust_scale_velocity(sim, ds, 1.4f, 1.4f);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    return tr_light_add_pos(sim, cx29(proj), cy29(proj), 0.2f, 0.5f, 0.7f); /* Projectile.cs 19793 */
}

int tr_projectile_style29_shard_burst(tr_tick_sim_t *sim, tr_tick_projectile_t *proj, int32_t dtype,
                                      int big)
{
    /* Projectile.cs 52112-52153 / 52982-53021: 20 (big) or 10 shard dusts. */
    int n = big ? 20 : 10;
    int k;
    int rc;

    for (k = 0; k < n; k++) {
        int32_t ds = 6000;

        rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width, proj->height,
                             dtype, proj->velocity.x * 0.1f, proj->velocity.y * 0.1f, 0, 0, 0, 0,
                             0, 0.5f, &ds);
        if (rc != TR_TICK_OK)
            return rc;
        if (tr_rng_next_max(&sim->main_rand, 3, 52116u) == 0) {
            tr_ck_value_t *o;

            rc = tr_npc_dust_set_f32(
                sim, ds, "fadeIn",
                (big ? 1.1f : 0.75f)
                    + (float)tr_rng_next_range(&sim->main_rand, -10, 11, 52117u) * 0.01f);
            if (rc != TR_TICK_OK)
                return rc;
            rc = tr_npc_dust_set_f32(
                sim, ds, "scale",
                big ? 0.35f + (float)tr_rng_next_range(&sim->main_rand, -10, 11, 52118u) * 0.01f
                    : 0.25f + (float)tr_rng_next_range(&sim->main_rand, -10, 11, 52118u) * 0.005f);
            if (rc != TR_TICK_OK)
                return rc;
            o = tr_npc_dust_obj(sim, ds);
            if (o) {
                tr_ck_value_t *t = tr_ck_obj_field_fast(o, "type");

                if (t && t->kind == TR_CK_KIND_I32) {
                    t->u.i32++;
                    /* The tree pool is still the live copy; mirror the slot
                     * into sim->dust[] for the typed readers landing later. */
                    rc = tr_world_dust_typed_sync_slot(sim, ds);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            }
        } else {
            rc = tr_npc_dust_set_f32(
                sim, ds, "scale",
                (big ? 1.2f : 1.0f)
                    + (float)tr_rng_next_range(&sim->main_rand, -10, 11, 52123u) * 0.01f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, big ? 2.5f : 1.25f, big ? 2.5f : 1.25f);
        /* velocity -= oldVelocity / 10f: Vector2 / float multiplies by 1 / 10. */
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_add_velocity(sim, ds, -(proj->old_velocity.x * (1.0f / 10.0f)),
                                          -(proj->old_velocity.y * (1.0f / 10.0f)));
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (big && sim->world.my_player == proj->owner) {
        /* Projectile.cs 52156-52168 / 53025-53037. */
        int32_t n2 = tr_rng_next_range(&sim->main_rand, 3, 6, 52157u);
        int32_t pk = (int32_t)(proj - sim->projectiles);

        for (k = 0; k < n2; k++) {
            float vx, vy, inv, m;
            int32_t ps = -1;

            do {
                vx = (float)tr_rng_next_range(&sim->main_rand, -100, 101, 52159u);
                vy = (float)tr_rng_next_range(&sim->main_rand, -100, 101, 52159u);
            } while (vx == 0.0f && vy == 0.0f);
            inv = 1.0f / (float)sqrt((double)(vx * vx + vy * vy));
            vx *= inv;
            vy *= inv;
            m = (float)tr_rng_next_range(&sim->main_rand, 70, 101, 52164u) * 0.1f;
            vx *= m;
            vy *= m;
            rc = tr_projectile_new(sim, proj->old_position.x + (float)(proj->width / 2),
                                   proj->old_position.y + (float)(proj->height / 2), vx, vy,
                                   proj->type == 619 ? 620 : 522,
                                   (int32_t)((double)proj->damage * 0.8),
                                   proj->knock_back * 0.8f, proj->owner,
                                   proj->type == 619 ? proj->ai[0] : 0.0f, 0.0f, 0.0f, &ps);
            if (rc != TR_TICK_OK)
                return rc;
            if (ps >= 0 && ps < TR_TICK_SIM_PROJECTILE_CAP) {
                /* GetProjectileSource_FromThis (Projectile.TML.cs 143-159). */
                sim->projectiles[ps].crit += proj->crit;
                sim->projectiles[ps].armor_penetration += proj->armor_penetration;
                sim->proj_original_crit[ps] += sim->proj_original_crit[pk];
                sim->proj_original_armor_pen[ps] += sim->proj_original_armor_pen[pk];
            }
        }
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_029_kill_visuals(tr_tick_sim_t *sim,
                                            tr_tick_projectile_t *proj)
{
    int k;
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 29 Kill has no sim");
    if (!tr_projectile_style29_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Kill aiStyle 29 type=%d Projectile.cs 54648",
                                (int)proj->type);
    }
    /* PlaySound skipped under dedServ. */
    if (proj->type == 620)
        return tr_projectile_style29_shard_burst(sim, proj, tr_f32_to_i32(proj->ai[0]), 0);
    if (proj->type == 619)
        return tr_projectile_style29_shard_burst(sim, proj, tr_f32_to_i32(proj->ai[0]), 1);
    if (proj->type == 522)
        return tr_projectile_style29_shard_burst(sim, proj, 254, 0);
    if (proj->type == 521)
        return tr_projectile_style29_shard_burst(sim, proj, 254, 1);
    if (proj->type == 731) {
        /* Projectile.cs 54671-54682. */
        for (k = 0; k < 15; k++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 226, proj->old_velocity.x * 0.5f,
                                 proj->old_velocity.y * 0.5f, 50, 0, 0, 0, 0, 0.5f, &ds);
            if (rc != TR_TICK_OK)
                return rc;
            if (tr_rng_next_max(&sim->main_rand, 3, 54674u) != 0) {
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_scale_mul(sim, ds, 1.5f);
                if (rc == TR_TICK_OK)
                    rc = tr_npc_dust_scale_velocity(sim, ds, 0.5f, 0.5f);
                if (rc != TR_TICK_OK)
                    return rc;
            }
        }
        return TR_TICK_OK;
    }
    /* Projectile.cs 54648-54669 (121-126 and 597). */
    return style29_dust_loop(sim, proj, 15, 1.25f, 0.5f, proj->old_velocity.x,
                             proj->old_velocity.y);
}

int tr_projectile_ai_style_029(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 29 has no sim");
    if (!tr_projectile_style29_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 29 type=%d Projectile.cs 19632",
                                (int)proj->type);
    }

    /* Projectile.cs 19633-19794. */
    if (proj->type == 619)
        return serpent_head(sim, proj, tr_f32_to_i32(proj->ai[0]));
    if (proj->type == 620)
        return serpent_shard(sim, proj, tr_f32_to_i32(proj->ai[0]), tr_f32_to_i32(proj->ai[0]));
    if (proj->type == 521)
        return serpent_head(sim, proj, 50);
    if (proj->type == 522)
        return serpent_shard(sim, proj, 254, 255);
    if (proj->type == 731)
        return type731(sim, proj);

    /* Projectile.cs 19795-19810. PlaySound skipped under dedServ. */
    rc = style29_dust_loop(sim, proj, 2, 1.0f, 0.3f, proj->velocity.x, proj->velocity.y);
    if (rc != TR_TICK_OK)
        return rc;
    if (proj->ai[1] == 0.0f)
        proj->ai[1] = 1.0f;
    return TR_TICK_OK;
}
