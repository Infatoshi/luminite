/* Exact port of Projectile.VanillaAI aiStyle 8 (ProjAIStyleID.Bounce).
 * Oracle: Projectile.cs 18031-18116 inline body, OnTileCollide 14985-15014.
 * Census ai_styles.json projectile style=8 types 15, 27, 95, 96, 253, 258, 502.
 *
 * Supported types: 15 (Ball of Fire), 27 (Water Bolt). Other Bounce types
 * fail closed. Lighting and sound are presentation; dedServ skips them.
 * Type 27's dust arms call the real Dust.NewDust: a screen-culled call
 * returns the 6000 dummy before any fill RNG, and Main.dust[6000] writes
 * still land. Type 27's Main.rand.Next(5) runs after the fifth NewDust.
 */

#include "terraria/light.h"
#include "terraria/rotate.h"
#include "terraria/tables/proj_sets.h"
#include "terraria/projectile/projectile_ai.h"

#include "terraria/npc/combat.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"

#include <math.h>
#include <string.h>

static const int32_t k_style8_types[] = { 15, 27, 95, 96, 253, 258, 502 };

static int style8_dust_type27(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int num98;
    int rc;

    /* Projectile.cs 18042-18064: five Dust.NewDust(position + (4, 4),
     * width - 8, height - 8, 172, 0, 0, 100, default, 1.2f), then Next(5),
     * then an optional sixth at 0.6f scale. A culled call returns the 6000
     * dummy before any fill RNG (Dust.cs 146-165), so the field writes
     * still land on Main.dust[6000]. */
    for (num98 = 0; num98 < 5; num98++) {
        float num99 = proj->velocity.x / 3.0f * (float)num98;
        float num100 = proj->velocity.y / 3.0f * (float)num98;
        int32_t ds = 6000;
        float vx, vy, px, py;

        rc = tr_npc_dust_new(sim, proj->position.x + 4.0f, proj->position.y + 4.0f,
                             proj->width - 8, proj->height - 8, 172, 0.0f, 0.0f, 100,
                             0, 0, 0, 0, 1.2f, &ds);
        if (rc != TR_TICK_OK)
            return rc;
        rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc != TR_TICK_OK)
            return rc;
        rc = tr_npc_dust_scale_velocity(sim, ds, 0.1f, 0.1f);
        if (rc != TR_TICK_OK)
            return rc;
        rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
        if (rc != TR_TICK_OK)
            return rc;
        rc = tr_npc_dust_set_vec2(sim, ds, "velocity",
                                  vx + proj->velocity.x * 0.1f,
                                  vy + proj->velocity.y * 0.1f);
        if (rc != TR_TICK_OK)
            return rc;
        rc = tr_npc_dust_get_vec2(sim, ds, "position", &px, &py);
        if (rc != TR_TICK_OK)
            return rc;
        rc = tr_npc_dust_set_vec2(sim, ds, "position", px - num99, py - num100);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (tr_rng_next_max(&sim->main_rand, 5, 18057u) == 0) {
        int32_t ds = 6000;
        float vx, vy;

        rc = tr_npc_dust_new(sim, proj->position.x + 4.0f, proj->position.y + 4.0f,
                             proj->width - 8, proj->height - 8, 172, 0.0f, 0.0f, 100,
                             0, 0, 0, 0, 0.6f, &ds);
        if (rc != TR_TICK_OK)
            return rc;
        rc = tr_npc_dust_scale_velocity(sim, ds, 0.25f, 0.25f);
        if (rc != TR_TICK_OK)
            return rc;
        rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
        if (rc != TR_TICK_OK)
            return rc;
        rc = tr_npc_dust_set_vec2(sim, ds, "velocity",
                                  vx + proj->velocity.x * 0.5f,
                                  vy + proj->velocity.y * 0.5f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

int tr_projectile_style8_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style8_types) / sizeof(k_style8_types[0]); i++) {
        if (k_style8_types[i] == type)
            return 1;
    }
    return 0;
}

int tr_projectile_ai_style_008(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 8 has no sim");
    if (!tr_projectile_style8_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 8 type=%d Projectile.cs 18031",
                                (int)proj->type);
    }

    /* Projectile.cs 18032-18040: type 258/96 localAI sound. Types 15 and 27
     * skip them. SoundEngine is skipped under Main.dedServ. */

    /* Projectile.cs 18042-18097. Dust.NewDust screen-culls before RNG;
     * writes to Main.dust[returned] still land on dummy slot 6000. */
    if (proj->type == 27) {
        int rc = style8_dust_type27(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (proj->type == 95 || proj->type == 96) {
        /* Cursed Flames 95 / Cursed Flame 96. Projectile.cs 18037-18040 (96
         * sound flag only) and 18075-18078: one dust 75 at position + velocity. */
        int32_t ds = 6000;
        int rc;
        if (proj->type == 96 && proj->local_ai[0] == 0.0f)
            proj->local_ai[0] = 1.0f;
        rc = tr_npc_dust_new(sim, proj->position.x + proj->velocity.x,
                             proj->position.y + proj->velocity.y, proj->width, proj->height,
                             75, proj->velocity.x, proj->velocity.y, 100, 0, 0, 0, 0,
                             3.0f * proj->scale, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (proj->type == 253) {
        /* Flower of Frost. Projectile.cs 18079-18086. */
        int k;
        for (k = 0; k < 2; k++) {
            int32_t ds = 6000;
            int rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                     proj->height, 135, proj->velocity.x * 0.2f,
                                     proj->velocity.y * 0.2f, 100, 0, 0, 0, 0, 2.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 0.3f, 0.3f);
            if (rc != TR_TICK_OK)
                return rc;
        }
    } else if (proj->type == 502) {
        /* Meowmere cat. Projectile.cs 18066-18074: light only. */
        float num105 = (float)sim->world.disco_r / 255.0f;
        float num106 = (float)sim->world.disco_g / 255.0f;
        float num107 = (float)sim->world.disco_b / 255.0f;
        int rc;

        num105 = (0.5f + num105) / 2.0f;
        num106 = (0.5f + num106) / 2.0f;
        num107 = (0.5f + num107) / 2.0f;
        rc = tr_light_add_pos(sim, proj->position.x + (float)(proj->width / 2),
                              proj->position.y + (float)(proj->height / 2),
                              num105, num106, num107);
        if (rc != TR_TICK_OK)
            return rc;
    } else if (proj->type == 15 || proj->type == 258) {
        /* Projectile.cs 18032-18035 (258 sound) and 18086-18097 (critters
         * lane: real Dust.NewDust; culled calls write Main.dust[6000]). */
        int k;
        if (proj->type == 258 && proj->local_ai[0] == 0.0f)
            proj->local_ai[0] = 1.0f;
        for (k = 0; k < 2; k++) {
            int32_t ds = 6000;
            int rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                     proj->height, 6, proj->velocity.x * 0.2f,
                                     proj->velocity.y * 0.2f, 100, 0, 0, 0, 0, 2.0f, &ds);
            if (rc == TR_TICK_OK && proj->type == 258 && sim->world.get_good_world)
                rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 0.3f, 0.3f);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }

    /* Projectile.cs 18099-18100. Type 27 does not accumulate gravity. */
    if (proj->type != 27 && proj->type != 96 && proj->type != 258)
        proj->ai[1] += 1.0f;

    /* Projectile.cs 18102-18103. */
    if (proj->ai[1] >= 20.0f)
        proj->velocity.y += 0.2f;

    /* Projectile.cs 18105-18112. Type 502 uses ToRotation; the rest spin. */
    if (proj->type == 502) {
        proj->rotation = (float)atan2((double)proj->velocity.y, (double)proj->velocity.x)
                         + (float)3.14159265358979323846 / 2.0f;
        if (proj->velocity.x != 0.0f) {
            proj->direction = proj->velocity.x > 0.0f ? 1 : -1;
            proj->sprite_direction = proj->direction;
        }
    } else {
        proj->rotation += 0.3f * (float)proj->direction;
    }

    /* Projectile.cs 18114-18115. */
    if (proj->velocity.y > 16.0f)
        proj->velocity.y = 16.0f;
    return TR_TICK_OK;
}

int tr_projectile_ai_style_008_on_tile_collide(tr_tick_sim_t *sim,
                                               tr_tick_projectile_t *proj,
                                               tr_tick_vec2_t last)
{
    int32_t num49;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 8 collide has no sim");
    if (!tr_projectile_style8_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented OnTileCollide aiStyle 8 type=%d Projectile.cs 14985",
                                (int)proj->type);
    }
    /* Projectile.cs 14985: `aiStyle == 8 && type != 96`; type 96 falls to
     * the final arm, position += velocity then Kill (15123-15126). */
    if (proj->type == 96) {
        proj->position.x += proj->velocity.x;
        proj->position.y += proj->velocity.y;
        return tr_projectile_kill(sim, proj);
    }

    /* Projectile.cs 14986. SoundEngine skipped under Main.dedServ. */
    proj->ai[0] += 1.0f;
    num49 = 5;
    switch (proj->type) {
    case 15:
        num49 = 6;
        break;
    case 253:
        num49 = 8;
        break;
    default:
        break;
    }

    if (proj->ai[0] >= (float)num49) {
        /* Projectile.cs 14998-15000. UpdatePosition still adds velocity. */
        proj->position.x += proj->velocity.x;
        proj->position.y += proj->velocity.y;
        return tr_projectile_kill(sim, proj);
    }

    /* Projectile.cs 15003-15012. 0f - v, not unary minus. */
    if (proj->type == 15 && proj->velocity.y > 4.0f) {
        if (proj->velocity.y != last.y)
            proj->velocity.y = (0.0f - last.y) * 0.8f;
    } else if (proj->velocity.y != last.y) {
        proj->velocity.y = 0.0f - last.y;
    }
    if (proj->velocity.x != last.x)
        proj->velocity.x = 0.0f - last.x;
    return TR_TICK_OK;
}

int tr_projectile_ai_style_008_on_tile_collide_502(tr_tick_sim_t *sim,
                                                   tr_tick_projectile_t *proj,
                                                   tr_tick_vec2_t last)
{
    /* Meowmere cat. Projectile.cs 14307-14348. Sound skipped (dedServ). */
    tr_tick_vec2_t sp;
    float num21;
    float num22;
    int rc;

    proj->ai[0] += 1.0f;
    if (proj->ai[0] >= 5.0f) {
        proj->position.x += proj->velocity.x;
        proj->position.y += proj->velocity.y;
        rc = tr_projectile_kill(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
    } else {
        if (proj->velocity.y != last.y)
            proj->velocity.y = 0.0f - last.y;
        if (proj->velocity.x != last.x)
            proj->velocity.x = 0.0f - last.x;
    }

    /* new Vector2(0, -3 - ai[0]).RotatedByRandom(3.1415927410125732). */
    sp = tr_rotated_by_random(sim, 0.0f, -3.0f - proj->ai[0], 3.1415927410125732, 14321u);
    num21 = 10.0f + proj->ai[0] * 4.0f;
    for (num22 = 0.0f; num22 < num21; num22 += 1.0f) {
        float cx = proj->position.x + (float)(proj->width / 2);
        float cy = proj->position.y + (float)(proj->height / 2);
        int32_t ds = 6000;
        tr_tick_vec2_t rv;
        float k;
        uint8_t r, g, b;

        rc = tr_npc_dust_new(sim, cx, cy, 0, 0, 66, 0.0f, 0.0f, 0, 0, 0, 0, 0, 1.0f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_vec2(sim, ds, "position", cx, cy);
        if (rc != TR_TICK_OK)
            return rc;
        rv = tr_rotated_by(sp.x, sp.y,
                           (double)((float)3.14159265358979323846 * 2.0f * num22 / num21));
        k = 0.8f + (float)tr_rng_next_double(&sim->main_rand, 14327u) * 0.4f;
        rc = tr_npc_dust_set_vec2(sim, ds, "velocity", rv.x * 1.05f * k, rv.y * 1.0f * k);
        if (rc != TR_TICK_OK)
            return rc;
        tr_projectile_hsl_to_rgb(num22 / num21, 1.0f, 0.5f, &r, &g, &b);
        rc = tr_npc_dust_set_color(sim, ds, "color", r, g, b, 255);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "scale", 1.0f + proj->ai[0] / 3.0f);
        if (rc != TR_TICK_OK)
            return rc;
    }

    if (sim->world.my_player == proj->owner) {
        /* Projectile.cs 14334-14347: grow, Damage with penetrate -1, shrink. */
        int32_t num24 = proj->width;
        int32_t num25 = proj->height;
        int32_t num26 = proj->penetrate;
        int32_t sz = 40 + 8 * (int32_t)proj->ai[0];

        tr_projectile_resize(proj, sz, sz);
        proj->penetrate = -1;
        rc = tr_projectile_damage(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
        proj->penetrate = num26;
        tr_projectile_resize(proj, num24, num25);
    }
    return TR_TICK_OK;
}

static int kill_visuals_502(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Projectile.cs 53389-53398. oldPos.Length is TrailCacheLength[502]. */
    int32_t n = tr_proj_sets_trail_cache_length(proj->type);
    int32_t i;
    float hx = (float)proj->width / 2.0f;
    float hy = (float)proj->height / 2.0f;

    for (i = 0; i < n; i++) {
        tr_tick_vec2_t op;
        int32_t ds = 6000;
        uint8_t r, g, b;
        float hue;
        int rc;

        if (tr_projectile_old_pos_at(sim, proj, i, &op) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "502 Kill oldPos[%d] Projectile.cs 53391",
                                    (int)i);
        if (op.x == 0.0f && op.y == 0.0f)
            continue;
        rc = tr_npc_dust_new(sim, op.x + hx, op.y + hy, 0, 0, 66, 0.0f, 0.0f, 150, 0, 0, 0, 0,
                             0.7f, &ds);
        if (rc != TR_TICK_OK)
            return rc;
        hue = (float)tr_rng_next_double(&sim->main_rand, 53394u);
        tr_projectile_hsl_to_rgb(hue, 1.0f, 0.5f, &r, &g, &b);
        rc = tr_npc_dust_set_color(sim, ds, "color", r, g, b, 255);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_008_kill_visuals(tr_tick_sim_t *sim,
                                            tr_tick_projectile_t *proj)
{
    tr_ck_value_t *slot;
    int i;
    int rc;

    if (sim && proj && proj->type == 502)
        return kill_visuals_502(sim, proj);
    if (proj && proj->type == 258)
        return TR_TICK_OK; /* No Kill visual arm for 258 (Projectile.cs 55000-55400). */
    if (proj && (proj->type == 95 || proj->type == 96)) {
        /* Cursed Flames / Cursed Flame. Projectile.cs 55234-55245 (critters lane: real
         * Dust.NewDust; culled calls land on Main.dust[6000]). */
        for (i = 0; i < 20; i++) {
            int32_t ds = 6000;
            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 75, (0.0f - proj->velocity.x) * 0.2f,
                                 (0.0f - proj->velocity.y) * 0.2f, 100, 0, 0, 0, 0,
                                 2.0f * proj->scale, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 2.0f, 2.0f);
            if (rc != TR_TICK_OK)
                return rc;
            ds = 6000;
            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 75, (0.0f - proj->velocity.x) * 0.2f,
                                 (0.0f - proj->velocity.y) * 0.2f, 100, 0, 0, 0, 0,
                                 1.0f * proj->scale, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 2.0f, 2.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 8 kill visuals has no sim");
    if (!tr_projectile_style8_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Kill type=%d Projectile.cs 55210",
                                (int)proj->type);
    }
    (void)slot;
    /* SoundEngine skipped under Main.dedServ. Real Dust.NewDust; off-screen
     * the dummy 6000 takes the writes. */
    if (proj->type == 15 || proj->type == 253) {
        /* Projectile.cs 55210-55220 (15: dust 6) and 55222-55232 (253: dust 135). */
        int32_t dt = proj->type == 15 ? 6 : 135;

        for (i = 0; i < 20; i++) {
            int32_t ds = 6000;

            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, dt, (0.0f - proj->velocity.x) * 0.2f,
                                 (0.0f - proj->velocity.y) * 0.2f, 100, 0, 0, 0, 0, 2.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 2.0f, 2.0f);
            if (rc != TR_TICK_OK)
                return rc;
            ds = 6000;
            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, dt, (0.0f - proj->velocity.x) * 0.2f,
                                 (0.0f - proj->velocity.y) * 0.2f, 100, 0, 0, 0, 0, 1.0f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 2.0f, 2.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    /* Projectile.cs 55338-55344. Type 27. */
    for (i = 0; i < 30; i++) {
        int32_t ds = 6000;

        rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width, proj->height,
                             172, proj->velocity.x * 0.1f, proj->velocity.y * 0.1f, 100, 0, 0,
                             0, 0, 1.0f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc != TR_TICK_OK)
            return rc;
        ds = 6000;
        rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width, proj->height,
                             172, proj->velocity.x * 0.1f, proj->velocity.y * 0.1f, 100, 0, 0,
                             0, 0, 0.5f, &ds);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}
