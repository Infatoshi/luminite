/* Exact port of Projectile.VanillaAI aiStyle 76 (Scutlix / Drill crosshair).
 * Oracle: Projectile.cs 23367-23410 inline body. Kill 53100-53104.
 * Census ai_styles.json projectile style=76 types 441 and 453.
 *
 * Supported types: 441 (Scutlix crosshair, mount type 9), 453 (Drill
 * crosshair, mount type 8). Unknown types fail closed. Dust, gore, sound,
 * and Lighting.AddLight are presentation. Mount.AimAbility type 8 writes
 * DrillMountData, which the schema skips; only captured Mount scalars and
 * player.direction are required. NewProjectile 606 is the Scutlix laser
 * spawned from UseAbility when the owner stops channeling.
 */

#include "terraria/light.h"
#include "terraria/player/player.h"
#include "terraria/rotate.h"
#include "terraria/projectile/projectile_ai.h"

#include "terraria/projectile/projectile.h"

#include <math.h>

static const int32_t k_style76_types[] = { 441, 453 };

/* Mount.cs 1128-1147 after subtracting scutlixTextureSize (45, 54). */
static const tr_tick_vec2_t k_scutlix_eye[10] = {
    { 15.0f, -52.0f },
    { 25.0f, -48.0f },
    { 23.0f, -48.0f },
    { 31.0f, -42.0f },
    { 35.0f, -44.0f },
    { 39.0f, -36.0f },
    { 29.0f, -34.0f },
    { 31.0f, -30.0f },
    { 25.0f, -20.0f },
    { 31.0f, -20.0f }
};

int tr_projectile_style76_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style76_types) / sizeof(k_style76_types[0]); i++) {
        if (k_style76_types[i] == type)
            return 1;
    }
    return 0;
}

static int owner_player(tr_tick_sim_t *sim, const tr_tick_projectile_t *proj,
                        tr_tick_player_t **out)
{
    int32_t owner;

    owner = proj->owner;
    if (owner < 0 || owner >= TR_TICK_SIM_PLAYER_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT,
                                "aiStyle 76 owner=%d Projectile.cs 23369",
                                (int)owner);
    *out = &sim->players[owner];
    return TR_TICK_OK;
}

static void clamp_to_dead_zone(const tr_tick_player_t *pl, int32_t mount_type,
                               tr_tick_vec2_t *pos)
{
    int32_t num;
    int32_t num2;
    tr_tick_vec2_t center;
    float px;
    float py;

    /* Mount.ClampToDeadZone. Mount.cs 4034-4067. */
    if (mount_type == 9) {
        num = 54;
        num2 = 45;
    } else if (mount_type == 46) {
        /* santankTextureSize (23, 2) Mount.cs 1758. */
        num = 2;
        num2 = 23;
    } else if (mount_type == 8) {
        num = 80;
        num2 = 80;
    } else {
        return;
    }
    center.x = pl->position.x + (float)(pl->width / 2);
    center.y = pl->position.y + (float)(pl->height / 2);
    px = pos->x - center.x;
    py = pos->y - center.y;
    if (px > (float)(-num2) && px < (float)num2 && py > (float)(-num)
        && py < (float)num) {
        float num3 = (float)num2 / fabsf(px);
        float num4 = (float)num / fabsf(py);
        if (num3 > num4) {
            px *= num4;
            py *= num4;
        } else {
            px *= num3;
            py *= num3;
        }
    }
    pos->x = px + center.x;
    pos->y = py + center.y;
}

static int aim_ability(tr_tick_sim_t *sim, tr_tick_player_t *pl,
                       tr_tick_vec2_t mouse)
{
    int32_t mount_type;

    /* Mount.AimAbility. Mount.cs 4069-4201. MountLoader is a no-op without
     * mods. */
    mount_type = pl->mount.type;
    pl->mount.aiming = 1;
    if (mount_type == 9) {
        int32_t frame_extra;
        int32_t direction;
        float num3;
        tr_tick_vec2_t clamped;
        tr_tick_vec2_t center;
        float rot;

        frame_extra = pl->mount.frame_extra;
        direction = pl->direction;
        clamped = mouse;
        clamp_to_dead_zone(pl, 9, &clamped);
        center.x = pl->position.x + (float)(pl->width / 2);
        center.y = pl->position.y + (float)(pl->height / 2);
        /* Utils.ToRotation. Utils.cs 963. */
        rot = (float)atan2((double)(clamped.y - center.y),
                           (double)(clamped.x - center.x));
        /* MathHelper.ToDegrees. FNA MathHelper.cs 290-293. */
        num3 = (float)((double)rot * 57.295779513082320876798154814105);
        if (num3 > 90.0f) {
            pl->direction = -1;
            num3 = 180.0f - num3;
        } else if (num3 < -90.0f) {
            pl->direction = -1;
            num3 = -180.0f - num3;
        } else {
            pl->direction = 1;
        }
        if ((pl->direction > 0 && pl->velocity.x < 0.0f)
            || (pl->direction < 0 && pl->velocity.x > 0.0f))
            pl->mount.flip_draw = 1;
        else
            pl->mount.flip_draw = 0;
        if (num3 >= 0.0f) {
            if ((double)num3 < 22.5)
                pl->mount.frame_extra = 8;
            else if ((double)num3 < 67.5)
                pl->mount.frame_extra = 9;
            else if ((double)num3 < 112.5)
                pl->mount.frame_extra = 10;
        } else if ((double)num3 > -22.5) {
            pl->mount.frame_extra = 8;
        } else if ((double)num3 > -67.5) {
            pl->mount.frame_extra = 7;
        } else if ((double)num3 > -112.5) {
            pl->mount.frame_extra = 6;
        }
        {
            /* AbilityCharge > 0: two eye lights. Mount.cs 4115-4131. */
            static const float eye[10][2] = {
                { 60.0f, 2.0f }, { 70.0f, 6.0f }, { 68.0f, 6.0f }, { 76.0f, 12.0f },
                { 80.0f, 10.0f }, { 84.0f, 18.0f }, { 74.0f, 20.0f }, { 76.0f, 24.0f },
                { 70.0f, 34.0f }, { 76.0f, 34.0f }
            };
            float charge = tr_mount_ability_charge(pl);
            if (charge > 0.0f) {
                float vx = pl->position.x + (float)(pl->width / 2);
                float vy = pl->position.y + (float)pl->height;
                int32_t num4 = (pl->mount.frame_extra - 6) * 2;
                int32_t i;
                for (i = 0; i < 2; i++) {
                    float x2, y2;
                    int lrc;
                    if (num4 + i < 0 || num4 + i >= 10)
                        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                                "scutlixEyePositions index %d Mount.cs:4122",
                                                (int)(num4 + i));
                    y2 = vy + eye[num4 + i][1];
                    if (pl->direction == -1)
                        x2 = vx - eye[num4 + i][0] - (float)tr_mount_x_offset(9);
                    else
                        x2 = vx + eye[num4 + i][0] + (float)tr_mount_x_offset(9);
                    lrc = tr_light_add(sim, (int32_t)(x2 / 16.0f), (int32_t)(y2 / 16.0f),
                                       1.0f * charge, 0.0f, 0.0f);
                    if (lrc != TR_TICK_OK)
                        return lrc;
                }
            }
        }
        (void)frame_extra;
        (void)direction;
        return TR_TICK_OK;
    }
    if (mount_type == 46) {
        /* Mount.cs 4140-4171. */
        float num3;
        tr_tick_vec2_t clamped = mouse;
        float cx = pl->position.x + (float)(pl->width / 2);
        float cy = pl->position.y + (float)(pl->height / 2);
        clamp_to_dead_zone(pl, 46, &clamped);
        num3 = (float)((double)(float)atan2((double)(clamped.y - cy), (double)(clamped.x - cx))
                       * 57.295779513082320876798154814105);
        if (num3 > 90.0f)
            pl->direction = -1;
        else if (num3 < -90.0f)
            pl->direction = -1;
        else
            pl->direction = 1;
        if ((pl->direction > 0 && pl->velocity.x < 0.0f)
            || (pl->direction < 0 && pl->velocity.x > 0.0f))
            pl->mount.flip_draw = 1;
        else
            pl->mount.flip_draw = 0;
        if (tr_mount_ability_charge(pl) > 0.0f) {
            /* Mount.cs 4160-4168: two lights at (Center.X + width *
             * direction, Bottom.Y - 12). */
            float vx = pl->position.x + (float)(pl->width / 2) + (float)(pl->width * pl->direction);
            float vy = pl->position.y + (float)pl->height - 12.0f;
            int32_t j;
            for (j = 0; j < 2; j++) {
                int lrc = tr_light_add(sim, (int32_t)(vx / 16.0f), (int32_t)(vy / 16.0f), 0.7f,
                                       0.4f, 0.4f); /* Mount.cs 4166 */
                if (lrc != TR_TICK_OK)
                    return lrc;
            }
        }
        return TR_TICK_OK;
    }
    if (mount_type == 8) {
        /* Mount.cs 4175-4197 on DrillMountData (sim->mount_drill). */
        tr_tick_vec2_t clamped = mouse;
        float cx = pl->position.x + (float)(pl->width / 2);
        float cy = pl->position.y + (float)(pl->height / 2);
        float num;
        float num2;
        const float two_pi = 3.14159274f * 2.0f;
        int32_t w = pl->who_am_i;
        if (w < 0 || w >= TR_TICK_SIM_PLAYER_CAP || !sim->mount_drill[w].has)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "UNIMPLEMENTED AimAbility drill null _mountSpecificData Mount.cs:4177");
        clamp_to_dead_zone(pl, 8, &clamped);
        num = (float)atan2((double)(clamped.y - cy), (double)(clamped.x - cx));
        if (num < 0.0f)
            num += two_pi;
        sim->mount_drill[w].diode_rotation_target = num;
        num2 = fmodf(sim->mount_drill[w].diode_rotation, two_pi);
        if (num2 < 0.0f)
            num2 += two_pi;
        if (num2 < num) {
            if (num - num2 > 3.14159274f)
                num2 += two_pi;
        } else if (num2 - num > 3.14159274f) {
            num2 -= two_pi;
        }
        sim->mount_drill[w].diode_rotation = num2;
        sim->mount_drill[w].crosshair = mouse;
        return TR_TICK_OK;
    }
    /* default: return false, unused by VanillaAI. */
    (void)sim;
    (void)mouse;
    return TR_TICK_OK;
}

static int use_ability(tr_tick_sim_t *sim, tr_tick_player_t *pl,
                       tr_tick_vec2_t mouse, int toggle_on)
{
    int32_t mount_type;
    int32_t who;

    /* Mount.UseAbility. Mount.cs 2513-2596. */
    mount_type = pl->mount.type;
    who = pl->who_am_i;
    if (mount_type == 9) {
        tr_tick_vec2_t vector5;
        tr_tick_vec2_t clamped;
        int32_t num3;
        int32_t i;
        int rc;
        int32_t slot;

        if (sim->world.my_player != who)
            return TR_TICK_OK;
        clamped = mouse;
        clamp_to_dead_zone(pl, 9, &clamped);
        vector5.x = pl->position.x + (float)(pl->width / 2);
        vector5.y = pl->position.y + (float)pl->height;
        num3 = (pl->mount.frame_extra - 6) * 2;
        if (num3 < 0 || num3 + 1 >= 10)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented UseAbility scutlix frameExtra=%d Mount.cs 2526",
                                    (int)pl->mount.frame_extra);
        for (i = 0; i < 2; i++) {
            tr_tick_vec2_t vector6;
            tr_tick_vec2_t vector7;
            float val;

            /* Mount.cs 1096-1098: type 9 xOffset=1 yOffset=6. */
            vector6.y = vector5.y + k_scutlix_eye[num3 + i].y + 6.0f;
            if (pl->direction == -1)
                vector6.x = vector5.x - k_scutlix_eye[num3 + i].x - 1.0f;
            else
                vector6.x = vector5.x + k_scutlix_eye[num3 + i].x + 1.0f;
            vector7.x = clamped.x - vector6.x;
            vector7.y = clamped.y - vector6.y;
            /* FNA Vector2.Normalize. Vector2.cs 198-203. */
            val = 1.0f / (float)sqrt((double)((vector7.x * vector7.x)
                                              + (vector7.y * vector7.y)));
            vector7.x *= val;
            vector7.y *= val;
            vector7.x *= 14.0f;
            vector7.y *= 14.0f;
            vector6.x += vector7.x;
            vector6.y += vector7.y;
            rc = tr_projectile_new(sim, vector6.x, vector6.y, vector7.x,
                                   vector7.y, 606, 150, 0.0f,
                                   sim->world.my_player, 0.0f, 0.0f, 0.0f,
                                   &slot);
            if (rc != TR_TICK_OK)
                return rc;
            tr_projectile_apply_player_source_stats(sim, slot, pl);
            (void)slot;
        }
        return TR_TICK_OK;
    }
    if (mount_type == 46) {
        /* Mount.cs 2546-2574. Sounds are presentation. */
        int32_t slot;
        int rc;
        float cx = pl->position.x + (float)(pl->width / 2);
        float cy = pl->position.y + (float)(pl->height / 2);
        tr_tick_vec2_t clamped;
        float v3x, v3y, v4x, v4y, vx, vy, len;
        if (sim->world.my_player != who)
            return TR_TICK_OK;
        if (pl->mount.ability_cooldown <= 10) {
            /* new Vector2(0, -4).RotatedByRandom(0.1f) Utils.cs 966, 988. */
            tr_tick_vec2_t rr = tr_rotated_by_random(sim, 0.0f, -4.0f, (double)0.1f, 2552u);
            float rx = rr.x, ry = rr.y;
            rc = tr_projectile_new(sim, cx + (float)(pl->width * -pl->direction), cy + 26.0f,
                                   rx, ry, 930, 120, 0.0f, sim->world.my_player,
                                   0.0f, 0.0f, 0.0f, &slot);
            if (rc != TR_TICK_OK)
                return rc;
            tr_projectile_apply_player_source_stats(sim, slot, pl);
        }
        clamped = mouse;
        clamp_to_dead_zone(pl, 46, &clamped);
        v3x = pl->position.x + (float)(pl->width / 2);
        v3y = pl->position.y + (float)pl->height;
        v4x = v3x + (float)(pl->width * pl->direction);
        v4y = v3y - 12.0f;
        vx = clamped.x - v4x;
        vy = clamped.y - v4y;
        /* SafeNormalize(Vector2.Zero) Utils.cs 1046-1052. */
        if ((vx == 0.0f && vy == 0.0f) || vx != vx || vy != vy) {
            vx = 0.0f;
            vy = 0.0f;
        } else {
            len = 1.0f / (float)sqrt((double)(vx * vx + vy * vy));
            vx *= len;
            vy *= len;
        }
        vx *= 12.0f;
        vy *= 12.0f;
        {
            double a = tr_rng_next_double(&sim->main_rand, 2567u) * (double)0.2f;
            double b = tr_rng_next_double(&sim->main_rand, 2567u) * (double)0.2f;
            float c = (float)cos(a - b), sn = (float)sin(a - b);
            float rx = vx * c - vy * sn;
            float ry = vx * sn + vy * c;
            vx = rx;
            vy = ry;
        }
        rc = tr_projectile_new(sim, v4x, v4y, vx, vy, 14, 100, 0.0f, sim->world.my_player,
                               0.0f, 0.0f, 0.0f, &slot);
        if (rc != TR_TICK_OK)
            return rc;
        tr_projectile_apply_player_source_stats(sim, slot, pl);
        return TR_TICK_OK;
    }
    if (mount_type == 8) {
        if (sim->world.my_player == who) {
            if (!toggle_on)
                pl->mount.ability_active = 0;
            else
                return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                        "unimplemented UseAbility drill toggleOn Mount.cs 2580");
        } else {
            pl->mount.ability_active = toggle_on ? 1 : 0;
        }
        return TR_TICK_OK;
    }
    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented UseAbility mount.Type=%d Mount.cs 2515",
                            (int)mount_type);
}

static int stop_ability_charge(tr_tick_sim_t *sim, tr_tick_player_t *pl)
{
    int32_t mount_type;

    /* Mount.StopAbilityCharge. Mount.cs 2277-2284. */
    mount_type = pl->mount.type;
    if (mount_type == 9) {
        pl->mount.ability_charging = 0;
        /* Mount.cs 1081-1082. */
        pl->mount.ability_cooldown = 20;
        pl->mount.ability_duration = 0;
        return TR_TICK_OK;
    }
    if (mount_type == 46) {
        pl->mount.ability_charging = 0;
        /* Mount.cs 1725-1726. */
        pl->mount.ability_cooldown = 40;
        pl->mount.ability_duration = 0;
        return TR_TICK_OK;
    }
    (void)sim;
    return TR_TICK_OK;
}

int tr_projectile_style76_kill_mount(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_tick_player_t *pl = NULL;
    int rc;

    /* Projectile.cs 53100-53104. */
    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "style76 Kill has no sim");
    rc = owner_player(sim, proj, &pl);
    if (rc != TR_TICK_OK)
        return rc;
    if (proj->owner != sim->world.my_player && proj->type == 453
        && pl->mount.ability_active) {
        tr_tick_vec2_t pos;
        pos = proj->position;
        rc = use_ability(sim, pl, pos, 0);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (proj->type == 441)
        return stop_ability_charge(sim, pl);
    return TR_TICK_OK;
}

int tr_projectile_ai_style_076(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_tick_player_t *pl = NULL;
    int rc;
    tr_tick_vec2_t mouse;
    float ax;
    float ay;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 76 has no sim");
    if (!tr_projectile_style76_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented aiStyle 76 type=%d Projectile.cs 23367",
                                (int)proj->type);
    }
    rc = owner_player(sim, proj, &pl);
    if (rc != TR_TICK_OK)
        return rc;

    /* Projectile.cs 23369-23380. */
    pl->held_proj = proj->who_am_i;
    if (proj->type == 441) {
        if (pl->mount.type != 9) {
            rc = tr_projectile_kill(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
            return TR_TICK_OK;
        }
    } else if (proj->type == 453 && pl->mount.type != 8) {
        rc = tr_projectile_kill(sim, proj);
        if (rc != TR_TICK_OK)
            return rc;
        return TR_TICK_OK;
    }

    /* Projectile.cs 23382-23409. Identity myPlayer is 0. */
    if (sim->world.my_player == proj->owner) {
        proj->position.x = sim->world.screen_position.x
            + (float)sim->world.mouse_x;
        proj->position.y = sim->world.screen_position.y
            + (float)sim->world.mouse_y;
        ax = proj->position.x - pl->position.x;
        ay = proj->position.y - pl->position.y;
        if (proj->ai[0] != ax || proj->ai[1] != ay)
            proj->net_update = 1;
        proj->ai[0] = ax;
        proj->ai[1] = ay;
        mouse = proj->position;
        rc = aim_ability(sim, pl, mouse);
        if (rc != TR_TICK_OK)
            return rc;
        if (!pl->channel) {
            rc = use_ability(sim, pl, mouse, 0);
            if (rc != TR_TICK_OK)
                return rc;
            rc = tr_projectile_kill(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }

    return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                            "unimplemented aiStyle 76 owner!=myPlayer Projectile.cs 23399");
}

/* Exported for Mount.UpdateEffects (src/player/mount.c). */
int tr_mount_aim_ability(tr_tick_sim_t *sim, tr_tick_player_t *pl, float mx, float my)
{
    tr_tick_vec2_t m;
    m.x = mx;
    m.y = my;
    return aim_ability(sim, pl, m);
}

int tr_mount_use_ability(tr_tick_sim_t *sim, tr_tick_player_t *pl, float mx, float my,
                         int toggle_on)
{
    tr_tick_vec2_t m;
    m.x = mx;
    m.y = my;
    return use_ability(sim, pl, m, toggle_on);
}

int tr_mount_stop_ability_charge(tr_tick_sim_t *sim, tr_tick_player_t *pl)
{
    return stop_ability_charge(sim, pl);
}
