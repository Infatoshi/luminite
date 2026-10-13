/* Exact port of Projectile.AI_009_MagicMissiles.
 * Oracle: Projectile.cs 30525-30721, OnTileCollide 14922-14937, Kill
 * 50966-51203. Census ai_styles.json projectile style=9.
 *
 * Supported types: Magic Missile 16, Flamelash 34, Rainbow Rod 79.
 * Type 491 uses AI_009_MagicMissiles_Old and stays fail-closed.
 *
 * Dedicated-server channel is false, so the owner releases the missile
 * (ai[0]=-1) and it flies free. Cursor steering stays unimplemented.
 * Dust.NewDust screen-culls before its own RNG; later dummy writes still
 * land on Main.dust[6000]. PlaySound and Lighting are skipped under
 * Main.dedServ.
 */

#include "terraria/projectile/projectile_ai.h"

#include "terraria/npc/combat.h"
#include "terraria/world/dust_update.h"
#include "terraria/numeric.h"
#include "terraria/projectile/projectile.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/proj_sets.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

static const int32_t k_style9_types[] = { 16, 34, 79 };

static const float k_pi = (float)3.14159265358979323846;
static const float k_two_pi = (float)(3.14159265358979323846 * 2.0);

int tr_projectile_style9_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style9_types) / sizeof(k_style9_types[0]); i++) {
        if (k_style9_types[i] == type)
            return 1;
    }
    return 0;
}

static float vec_len(tr_tick_vec2_t v)
{
    return (float)sqrt((double)(v.x * v.x + v.y * v.y));
}

static int vec_zero(tr_tick_vec2_t v)
{
    return v.x == 0.0f && v.y == 0.0f;
}

static int vec_nan(tr_tick_vec2_t v)
{
    return v.x != v.x || v.y != v.y;
}

static tr_tick_vec2_t vec_safe_norm(tr_tick_vec2_t v, tr_tick_vec2_t fallback)
{
    float len;
    tr_tick_vec2_t o;
    if (vec_zero(v) || vec_nan(v))
        return fallback;
    len = vec_len(v);
    if (len == 0.0f || len != len)
        return fallback;
    /* FNA Vector2.Normalize: multiply by 1 / Length. */
    o.x = v.x * (1.0f / len);
    o.y = v.y * (1.0f / len);
    return o;
}

static tr_tick_vec2_t vec_scale(tr_tick_vec2_t v, float s)
{
    tr_tick_vec2_t o;
    o.x = v.x * s;
    o.y = v.y * s;
    return o;
}

static tr_tick_vec2_t center_of(const tr_tick_projectile_t *proj)
{
    tr_tick_vec2_t c;
    c.x = proj->position.x + (float)(proj->width / 2);
    c.y = proj->position.y + (float)(proj->height / 2);
    return c;
}

static tr_tick_vec2_t player_center(const tr_tick_player_t *pl)
{
    tr_tick_vec2_t c;
    c.x = pl->position.x + (float)(pl->width / 2);
    c.y = pl->position.y + (float)(pl->height / 2);
    return c;
}

static float wrap_angle(float angle)
{
    /* MathHelper.WrapAngle. FNA MathHelper.cs 314-329. */
    if (angle > -k_pi && angle <= k_pi)
        return angle;
    angle = fmodf(angle, k_two_pi);
    if (angle <= -k_pi)
        return angle + k_two_pi;
    if (angle > k_pi)
        return angle - k_two_pi;
    return angle;
}

static float angle_lerp(float cur, float target, float amount)
{
    /* Utils.AngleLerp. Utils.cs 1144-1159. */
    float angle;
    float num;
    if (target < cur) {
        num = target + k_pi * 2.0f;
        if (num - cur > cur - target)
            angle = cur + (target - cur) * amount;
        else
            angle = cur + (num - cur) * amount;
    } else {
        if (!(target > cur))
            return cur;
        num = target - k_pi * 2.0f;
        if (target - cur > cur - num)
            angle = cur + (num - cur) * amount;
        else
            angle = cur + (target - cur) * amount;
    }
    return wrap_angle(angle);
}

static float angle_towards(float cur, float target, float max_change)
{
    /* Utils.AngleTowards. Utils.cs 1162-1175. */
    cur = wrap_angle(cur);
    target = wrap_angle(target);
    if (cur < target) {
        if (target - cur > k_pi)
            cur += k_pi * 2.0f;
    } else if (cur - target > k_pi) {
        cur -= k_pi * 2.0f;
    }
    {
        float d = target - cur;
        float lo = 0.0f - max_change;
        if (d > max_change)
            d = max_change;
        if (d < lo)
            d = lo;
        cur += d;
    }
    return wrap_angle(cur);
}

static tr_tick_vec2_t move_towards(tr_tick_vec2_t cur, tr_tick_vec2_t target,
                                   float max_move)
{
    /* Utils.MoveTowards. Utils.cs 1022-1028. */
    tr_tick_vec2_t v;
    tr_tick_vec2_t z;
    float len;
    v.x = target.x - cur.x;
    v.y = target.y - cur.y;
    len = vec_len(v);
    if (len < max_move)
        return target;
    z.x = 0.0f;
    z.y = 0.0f;
    v = vec_safe_norm(v, z);
    cur.x += v.x * max_move;
    cur.y += v.y * max_move;
    return cur;
}

static float get_lerp_value(float from, float to, float t, int clamped)
{
    /* Utils.GetLerpValue. Utils.cs 198-216. */
    if (clamped) {
        if (from < to) {
            if (t < from)
                return 0.0f;
            if (t > to)
                return 1.0f;
        } else {
            if (t < to)
                return 1.0f;
            if (t > from)
                return 0.0f;
        }
    }
    return (t - from) / (to - from);
}

static float rng_next_float(tr_tick_sim_t *sim, uint32_t site)
{
    return (float)tr_rng_next_double(&sim->main_rand, site);
}

static tr_tick_vec2_t next_vector2_circular(tr_tick_sim_t *sim, float hw, float hh,
                                            uint32_t site)
{
    /* Utils.NextVector2Circular. Utils.cs 762-763. */
    float two_pi;
    float ang;
    float mag;
    double rad;
    tr_tick_vec2_t v;

    two_pi = (float)3.14159265358979323846 * 2.0f;
    ang = two_pi * rng_next_float(sim, site);
    mag = rng_next_float(sim, site);
    rad = (double)ang;
    v.x = (float)cos(rad) * hw * mag;
    v.y = (float)sin(rad) * hh * mag;
    return v;
}

static int npc_can_be_chased(const tr_tick_npc_t *npc)
{
    /* NPC.CanBeChasedBy. NPC.cs 73489-73494. */
    if (npc->active && npc->chaseable && npc->life_max > 5 && !npc->dont_take_damage
        && !npc->friendly)
        return !npc->immortal;
    return 0;
}

static int d_direct(tr_tick_sim_t *sim, float x, float y, int32_t w, int32_t h, int32_t type,
                    float sx, float sy, int32_t alpha, uint8_t r, uint8_t g, uint8_t b, uint8_t a,
                    float scale, int32_t *ds)
{
    /* Dust.NewDustDirect: NewDust, then a NaN velocity becomes zero.
     * Dust.cs 116-127. */
    float vx = 0.0f, vy = 0.0f;
    int rc;

    *ds = 6000;
    rc = tr_npc_dust_new(sim, x, y, w, h, type, sx, sy, alpha, r, g, b, a, scale, ds);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_get_vec2(sim, *ds, "velocity", &vx, &vy);
    if (rc == TR_TICK_OK && (isnan(vx) || isnan(vy)))
        rc = tr_npc_dust_set_vec2(sim, *ds, "velocity", 0.0f, 0.0f);
    return rc;
}

static int style9_type16_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                              int flag3)
{
    tr_tick_vec2_t circ;
    int rc;
    int32_t nx, ny, ds;
    int num10;
    int i;

    /* Projectile.cs 30662-30687. PlaySound skipped under dedServ. */
    if (proj->sound_delay == 0) {
        float ax = proj->velocity.x < 0.0f ? -proj->velocity.x : proj->velocity.x;
        float ay = proj->velocity.y < 0.0f ? -proj->velocity.y : proj->velocity.y;
        if (ax + ay > 2.0f)
            proj->sound_delay = 10;
    }
    if (tr_rng_next_max(&sim->main_rand, 9, 30668u) == 0) {
        ds = 6000;
        rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                             proj->height, 15, 0.0f, 0.0f, 100, 0, 0, 0, 0, 2.0f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 0.3f, 0.3f);
        if (rc != TR_TICK_OK)
            return rc;
        nx = tr_rng_next_range(&sim->main_rand, -4, 5, 30671u);
        ny = tr_rng_next_range(&sim->main_rand, -4, 5, 30672u);
        rc = tr_npc_dust_set_vec2(sim, ds, "position",
                                  proj->position.x + (float)(proj->width / 2) + 4.0f + (float)nx,
                                  proj->position.y + (float)(proj->height / 2) + (float)ny);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc != TR_TICK_OK)
            return rc;
        circ = next_vector2_circular(sim, 2.0f, 2.0f, 30674u);
        rc = tr_npc_dust_add_velocity(sim, ds, circ.x, circ.y);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (!flag3)
        return TR_TICK_OK;
    num10 = tr_rng_next_range(&sim->main_rand, 2, 5, 30678u);
    for (i = 0; i < num10; i++) {
        tr_tick_vec2_t c = center_of(proj);

        rc = d_direct(sim, proj->position.x, proj->position.y, proj->width, proj->height, 15,
                      0.0f, 0.0f, 100, 0, 0, 0, 0, 1.5f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 0.3f, 0.3f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_vec2(sim, ds, "position", c.x, c.y);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc != TR_TICK_OK)
            return rc;
        circ = next_vector2_circular(sim, 0.5f, 0.5f, 30684u);
        rc = tr_npc_dust_add_velocity(sim, ds, circ.x, circ.y);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 2.2f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int style9_type34_dust(tr_tick_sim_t *sim, tr_tick_projectile_t *proj,
                              int flag3)
{
    tr_tick_vec2_t circ, c;
    float lerp;
    int rc;
    int num11, j;
    int32_t ds;
    uint8_t cr, cg, cb, ca;

    /* Projectile.cs 30693-30719. newColor = Color.Lerp(Transparent,
     * Crimson (220, 20, 60, 255), lerp): (int)MathHelper.Lerp per channel. */
    lerp = get_lerp_value(0.0f, 10.0f, proj->local_ai[0], 1);
    cr = (uint8_t)(int32_t)(0.0f + 220.0f * lerp);
    cg = (uint8_t)(int32_t)(0.0f + 20.0f * lerp);
    cb = (uint8_t)(int32_t)(0.0f + 60.0f * lerp);
    ca = (uint8_t)(int32_t)(0.0f + 255.0f * lerp);
    c = center_of(proj);
    if (tr_rng_next_max(&sim->main_rand, 6, 30695u) == 0) {
        rc = d_direct(sim, c.x, c.y, 0, 0, 6, proj->velocity.x * 0.2f, proj->velocity.y * 0.2f,
                      100, cr, cg, cb, ca, 3.5f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 1.4f, 1.4f);
        if (rc != TR_TICK_OK)
            return rc;
        circ = next_vector2_circular(sim, 1.0f, 1.0f, 30699u);
        rc = tr_npc_dust_add_velocity(sim, ds, circ.x, circ.y);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_add_velocity(sim, ds, proj->velocity.x * 0.15f,
                                          proj->velocity.y * 0.15f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (tr_rng_next_max(&sim->main_rand, 12, 30703u) == 0) {
        rc = d_direct(sim, c.x, c.y, 0, 0, 6, proj->velocity.x * 0.2f, proj->velocity.y * 0.2f,
                      100, cr, cg, cb, ca, 1.5f, &ds);
        if (rc != TR_TICK_OK)
            return rc;
        circ = next_vector2_circular(sim, 1.0f, 1.0f, 30705u);
        rc = tr_npc_dust_add_velocity(sim, ds, circ.x, circ.y);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_add_velocity(sim, ds, proj->velocity.x * 0.15f,
                                          proj->velocity.y * 0.15f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (!flag3)
        return TR_TICK_OK;
    num11 = tr_rng_next_range(&sim->main_rand, 2, 5 + (int)(lerp * 4.0f), 30710u);
    for (j = 0; j < num11; j++) {
        float px = 0.0f, py = 0.0f;

        rc = d_direct(sim, proj->position.x, proj->position.y, proj->width, proj->height, 6,
                      0.0f, 0.0f, 100, cr, cg, cb, ca, 1.5f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 0.3f, 0.3f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_vec2(sim, ds, "position", c.x, c.y);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc != TR_TICK_OK)
            return rc;
        circ = next_vector2_circular(sim, 0.5f, 0.5f, 30716u);
        rc = tr_npc_dust_add_velocity(sim, ds, circ.x, circ.y);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 2.2f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_get_vec2(sim, ds, "position", &px, &py);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_vec2(sim, ds, "position", px + (px - c.x) * lerp * 10.0f,
                                      py + (py - c.y) * lerp * 10.0f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static int ai_009_old_491(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    /* Flying Knife. Projectile.AI_009_MagicMissiles_Old, Projectile.cs
     * 30723-30922, type 491 arms only. Kill() inside does not return. */
    tr_tick_player_t *pl;
    int rc;

    if (proj->owner < 0 || proj->owner >= sim->player_count)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_SLOT, "AI_009_Old owner=%d Projectile.cs 30725",
                                (int)proj->owner);
    pl = &sim->players[proj->owner];
    if (sim->world.my_player == proj->owner && proj->ai[0] <= 0.0f) {
        const tr_tick_item_t *held = (pl->selected_item >= 0 && pl->selected_item < 59)
            ? &pl->inventory[pl->selected_item] : NULL;

        if (pl->channel && held && held->shoot == proj->type) {
            float num = 20.0f, num2, num3, num4;
            float vx = proj->position.x + (float)proj->width * 0.5f;
            float vy = proj->position.y + (float)proj->height * 0.5f;
            tr_tick_vec2_t mw = tr_projectile_mouse_world(sim, pl);
            tr_tick_vec2_t pc = player_center(pl);
            float dx = mw.x - pc.x, dy = mw.y - pc.y, lim = 1.0f;

            /* Player.LimitPointToPlayerReachableArea. Player.cs 37988. */
            if (fabsf(dx) > 960.0f && lim > 960.0f / fabsf(dx))
                lim = 960.0f / fabsf(dx);
            if (fabsf(dy) > 600.0f && lim > 600.0f / fabsf(dy))
                lim = 600.0f / fabsf(dy);
            mw.x = pc.x + dx * lim;
            mw.y = pc.y + dy * lim;
            num2 = mw.x - vx;
            num3 = mw.y - vy;
            num4 = (float)sqrt((double)(num2 * num2 + num3 * num3));
            if (proj->ai[0] < 0.0f)
                proj->ai[0] += 1.0f;
            if (num4 < 100.0f) {
                tr_tick_vec2_t v = proj->velocity;

                if (vec_len(v) < num) {
                    proj->velocity.x *= 1.1f;
                    proj->velocity.y *= 1.1f;
                    if (vec_len(proj->velocity) > num) {
                        float inv = 1.0f / vec_len(proj->velocity);

                        proj->velocity.x *= inv;
                        proj->velocity.y *= inv;
                        proj->velocity.x *= num;
                        proj->velocity.y *= num;
                    }
                }
                if (proj->ai[0] == 0.0f)
                    proj->ai[0] = -10.0f;
            } else if (num4 > num) {
                num4 = num / num4;
                num2 *= num4;
                num3 *= num4;
                if ((int32_t)(num2 * 1000.0f) != (int32_t)(proj->velocity.x * 1000.0f)
                    || (int32_t)(num3 * 1000.0f) != (int32_t)(proj->velocity.y * 1000.0f))
                    proj->net_update = 1;
                /* (velocity * 4f + v) / 5f: Vector2 / float multiplies by 1/5f. */
                proj->velocity.x = (proj->velocity.x * 4.0f + num2) * (1.0f / 5.0f);
                proj->velocity.y = (proj->velocity.y * 4.0f + num3) * (1.0f / 5.0f);
            } else {
                if ((int32_t)(num2 * 1000.0f) != (int32_t)(proj->velocity.x * 1000.0f)
                    || (int32_t)(num3 * 1000.0f) != (int32_t)(proj->velocity.y * 1000.0f))
                    proj->net_update = 1;
                proj->velocity.x = num2;
                proj->velocity.y = num3;
            }
        } else if (proj->ai[0] <= 0.0f) {
            proj->net_update = 1;
            proj->ai[0] = 1.0f;
        }
    }
    /* Projectile.cs 30818-30861. */
    proj->local_ai[0] += 1.0f;
    if (proj->ai[0] > 0.0f && proj->local_ai[0] > 15.0f) {
        tr_tick_vec2_t pc = player_center(pl), c = center_of(proj);
        float v4x = pc.x - c.x, v4y = pc.y - c.y, inv;

        proj->tile_collide = 0;
        if ((float)sqrt((double)(v4x * v4x + v4y * v4y)) < 20.0f) {
            rc = tr_projectile_kill(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
        inv = 1.0f / (float)sqrt((double)(v4x * v4x + v4y * v4y));
        v4x *= inv;
        v4y *= inv;
        v4x *= 25.0f;
        v4y *= 25.0f;
        proj->velocity.x = (proj->velocity.x * 5.0f + v4x) * (1.0f / 6.0f);
        proj->velocity.y = (proj->velocity.y * 5.0f + v4y) * (1.0f / 6.0f);
    }
    if (proj->ai[0] < 0.0f || (proj->velocity.x == 0.0f && proj->velocity.y == 0.0f))
        proj->rotation += 0.3f;
    else if (proj->ai[0] > 0.0f)
        proj->rotation += 0.3f * (float)proj->direction;
    else
        proj->rotation = (float)atan2((double)proj->velocity.y, (double)proj->velocity.x) + 1.57f;
    {
        tr_tick_vec2_t pc = player_center(pl), c = center_of(proj);
        float ddx = c.x - pc.x, ddy = c.y - pc.y;

        if ((float)sqrt((double)(ddx * ddx + ddy * ddy)) > 2000.0f) {
            rc = tr_projectile_kill(sim, proj);
            if (rc != TR_TICK_OK)
                return rc;
        }
    }
    if (tr_rng_next_max(&sim->main_rand, 2, 30842u) == 0) {
        int32_t k = tr_rng_next_max(&sim->main_rand, 3, 30844u);
        int32_t num16 = k == 0 ? 15 : (k == 1 ? 57 : 58);
        int32_t ds = 6000;
        float px, py;

        rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width, proj->height,
                             num16, proj->velocity.x * 0.25f, proj->velocity.y * 0.25f, 255,
                             0, 0, 0, 0, 0.7f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, 0.25f, 0.25f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_get_vec2(sim, ds, "position", &px, &py);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_vec2(sim, ds, "position", (px + proj->position.x) * 0.5f,
                                      (py + proj->position.y) * 0.5f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    /* Projectile.cs 30920-30921. */
    if (proj->velocity.y > 16.0f)
        proj->velocity.y = 16.0f;
    return TR_TICK_OK;
}

int tr_projectile_ai_style_009(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    tr_tick_player_t *player;
    int32_t num;
    int32_t num2;
    int32_t num3;
    int flag;
    int flag2;
    int flag3;
    int rc;
    int32_t owner;
    tr_tick_vec2_t z;
    tr_tick_vec2_t unit_y;
    float dot;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI style 9 has no sim");
    if (proj->type == 491)
        return ai_009_old_491(sim, proj); /* Projectile.cs 30527-30530 */
    if (!tr_projectile_style9_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI style 9 type=%d Projectile.cs 30525",
                                (int)proj->type);
    }

    /* Projectile.cs 30532-30538. */
    num = 32;
    owner = proj->owner;
    if (owner < 0 || owner >= TR_TICK_SIM_PLAYER_CAP)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_009 owner=%d Projectile.cs 30533",
                                (int)owner);
    player = &sim->players[owner];
    num2 = sim->world.max_tiles_y * 16;
    num3 = 0;
    if (proj->ai[0] >= 0.0f)
        num3 = (int)(proj->ai[1] / (float)num2);
    flag = (proj->ai[0] == -1.0f || proj->ai[0] == -2.0f);

    /* Projectile.cs 30540-30559. Type 34 frame and penetrate. */
    if (proj->type == 34) {
        if (proj->frame_counter++ >= 4) {
            int32_t frames;
            proj->frame_counter = 0;
            proj->frame += 1;
            frames = 0;
            if (proj->type >= 0 && proj->type < 1022)
                frames = sim->world.proj_frames[proj->type];
            if (proj->frame >= frames)
                proj->frame = 0;
        }
        if (proj->penetrate == 1 && proj->ai[0] >= 0.0f && num3 == 0) {
            proj->ai[1] += (float)num2;
            num3 = 1;
            proj->net_update = 1;
        }
        if (proj->penetrate == 1 && proj->ai[0] == -1.0f) {
            proj->ai[0] = -2.0f;
            proj->net_update = 1;
        }
        if (num3 > 0 || proj->ai[0] == -2.0f)
            proj->local_ai[0] += 1.0f;
    }

    /* Projectile.cs 30562-30594. */
    if (owner == sim->world.my_player) {
        if (proj->ai[0] >= 0.0f) {
            const tr_tick_item_t *held = (player->selected_item >= 0 && player->selected_item < 59)
                ? &player->inventory[player->selected_item] : NULL;

            if (player->channel && held && held->shoot == proj->type) {
                /* Main.MouseWorld, LimitPointToPlayerReachableArea. */
                tr_tick_vec2_t mw = tr_projectile_mouse_world(sim, player);
                tr_tick_vec2_t pc = player_center(player);
                float dx = mw.x - pc.x, dy = mw.y - pc.y, num3l = 1.0f;

                if (fabsf(dx) > 960.0f && num3l > 960.0f / fabsf(dx))
                    num3l = 960.0f / fabsf(dx);
                if (fabsf(dy) > 600.0f && num3l > 600.0f / fabsf(dy))
                    num3l = 600.0f / fabsf(dy);
                mw.x = pc.x + dx * num3l;
                mw.y = pc.y + dy * num3l;
                if (proj->ai[0] != mw.x || proj->ai[1] != mw.y) {
                    proj->net_update = 1;
                    proj->ai[0] = mw.x;
                    proj->ai[1] = mw.y + (float)(num2 * num3);
                }
            } else {
                int32_t num4 = -1;

                proj->net_update = 1;
                proj->ai[0] = -1.0f;
                proj->ai[1] = -1.0f;
                rc = tr_projectile_find_target_los(sim, proj, &num4);
                if (rc != TR_TICK_OK)
                    return rc;
                z.x = 0.0f;
                z.y = 0.0f;
                if (num4 != -1) {
                    proj->ai[1] = (float)num4;
                } else if (vec_len(proj->velocity) < 2.0f) {
                    /* DirectionFrom(player.Center) = Normalize(Center - pc). */
                    tr_tick_vec2_t pc = player_center(player);
                    tr_tick_vec2_t cc = center_of(proj);
                    float dx = cc.x - pc.x, dy = cc.y - pc.y;
                    float inv = 1.0f / vec_len((tr_tick_vec2_t){ dx, dy });

                    proj->velocity.x = dx * inv * (float)num;
                    proj->velocity.y = dy * inv * (float)num;
                } else {
                    proj->velocity = vec_scale(vec_safe_norm(proj->velocity, z), (float)num);
                }
            }
        }
        if (flag && proj->ai[1] == -1.0f) {
            int32_t num5 = -1;

            rc = tr_projectile_find_target_los(sim, proj, &num5);
            if (rc != TR_TICK_OK)
                return rc;
            if (num5 != -1) {
                proj->ai[1] = (float)num5;
                proj->net_update = 1;
            }
        }
    }

    {
        /* Projectile.cs 30596-30651. */
        int has_vec = 0;
        tr_tick_vec2_t vec = { 0.0f, 0.0f };
        float amount = 1.0f;

        if (proj->ai[0] > 0.0f && proj->ai[1] > 0.0f) {
            has_vec = 1;
            vec.x = proj->ai[0];
            vec.y = fmodf(proj->ai[1], (float)num2);
        }
        if (flag && proj->ai[1] >= 0.0f) {
            int32_t num6 = (int32_t)proj->ai[1];

            if (num6 >= 0 && num6 < 200) {
                const tr_tick_npc_t *n = &sim->npcs[num6];

                if (num6 < sim->npc_count && npc_can_be_chased(n)) {
                    tr_tick_vec2_t cc = center_of(proj);
                    float t, num7;

                    has_vec = 1;
                    vec.x = n->position.x + (float)(n->width / 2);
                    vec.y = n->position.y + (float)(n->height / 2);
                    t = vec_len((tr_tick_vec2_t){ cc.x - vec.x, cc.y - vec.y });
                    num7 = get_lerp_value(0.0f, 100.0f, t, 1) * get_lerp_value(600.0f, 400.0f, t, 1);
                    amount = 0.0f + (0.2f - 0.0f) * get_lerp_value(200.0f, 20.0f, 1.0f - num7, 1);
                } else {
                    proj->ai[1] = -1.0f;
                    proj->net_update = 1;
                }
            }
        }
        flag2 = flag ? 1 : 0;
        if (has_vec) {
            tr_tick_vec2_t cc = center_of(proj);
            tr_tick_vec2_t v = { vec.x - cc.x, vec.y - cc.y };

            if (vec_len(v) >= 64.0f) {
                tr_tick_vec2_t v2;
                float num8 = vec_len(v);

                z.x = 0.0f;
                z.y = 0.0f;
                flag2 = 1;
                v2 = vec_safe_norm(v, z);
                if ((float)num < num8)
                    num8 = (float)num;
                v2.x *= num8;
                v2.y *= num8;
                if (vec_len(proj->velocity) < 4.0f) {
                    /* velocity += SafeNormalize(velocity).RotatedBy(pi/4)
                     * .SafeNormalize * 4. */
                    tr_tick_vec2_t sn = vec_safe_norm(proj->velocity, z), r;
                    float c = (float)cos(0.7853981852531433), sd = (float)sin(0.7853981852531433);

                    r.x = 0.0f + (sn.x * c - sn.y * sd);
                    r.y = 0.0f + (sn.x * sd + sn.y * c);
                    r = vec_safe_norm(r, z);
                    proj->velocity.x += r.x * 4.0f;
                    proj->velocity.y += r.y * 4.0f;
                }
                if (isnan(proj->velocity.x) || isnan(proj->velocity.y)) {
                    rc = tr_projectile_kill(sim, proj);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
                /* Vector2.Lerp. */
                proj->velocity.x = proj->velocity.x + (v2.x - proj->velocity.x) * amount;
                proj->velocity.y = proj->velocity.y + (v2.y - proj->velocity.y) * amount;
            } else {
                proj->velocity.x *= 0.3f;
                proj->velocity.y *= 0.3f;
                proj->velocity.x += v.x * 0.3f;
                proj->velocity.y += v.y * 0.3f;
                flag2 = vec_len(proj->velocity) >= 2.0f;
            }
            if (proj->time_left < 60)
                proj->time_left = 60;
        }
    }

    if (flag && proj->ai[1] < 0.0f) {
        z.x = 0.0f;
        z.y = 0.0f;
        unit_y.x = 0.0f;
        unit_y.y = 1.0f;
        if (vec_len(proj->velocity) != (float)num) {
            tr_tick_vec2_t want = vec_scale(vec_safe_norm(proj->velocity, unit_y),
                                            (float)num);
            proj->velocity = move_towards(proj->velocity, want, 4.0f);
        }
        if (proj->time_left > 300)
            proj->time_left = 300;
    }

    z.x = 0.0f;
    z.y = 0.0f;
    if (flag2 && !vec_zero(proj->velocity))
        proj->rotation = angle_towards(proj->rotation,
                                       (float)atan2((double)proj->velocity.y,
                                                    (double)proj->velocity.x),
                                       k_pi / 4.0f);
    else
        proj->rotation = angle_lerp(proj->rotation, 0.0f, 0.2f);

    /* Projectile.cs 30661. */
    z.x = 0.0f;
    z.y = 0.0f;
    {
        tr_tick_vec2_t a = vec_safe_norm(proj->old_velocity, z);
        tr_tick_vec2_t b = vec_safe_norm(proj->velocity, z);
        dot = a.x * b.x + a.y * b.y;
    }
    flag3 = vec_len(proj->velocity) > 0.1f && dot < 0.2f;

    if (proj->type == 16) {
        rc = style9_type16_dust(sim, proj, flag3);
        if (rc != TR_TICK_OK)
            return rc;
    }
    if (proj->type != 34)
        return TR_TICK_OK;
    return style9_type34_dust(sim, proj, flag3);
}

int tr_projectile_ai_style_009_on_tile_collide(tr_tick_sim_t *sim,
                                               tr_tick_projectile_t *proj,
                                               tr_tick_vec2_t last)
{
    int flag13;
    int flag14;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 9 collide has no sim");
    if (proj->type == 491) {
        /* Flying Knife. Projectile.cs 14467-14476 (before the aiStyle 9 arm). */
        if (proj->ai[0] <= 0.0f)
            proj->ai[0] = -10.0f;
        if (proj->velocity.x != last.x && fabsf(last.x) > 0.0f)
            proj->velocity.x = last.x * -1.0f;
        if (proj->velocity.y != last.y && fabsf(last.y) > 0.0f)
            proj->velocity.y = last.y * -1.0f;
        return TR_TICK_OK;
    }
    if (!tr_projectile_style9_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented OnTileCollide aiStyle 9 type=%d Projectile.cs 14922",
                                (int)proj->type);
    }
    /* Projectile.cs 14922-14937. */
    flag13 = (proj->owner == sim->world.my_player);
    if (proj->type == 79) {
        flag14 = (proj->ai[0] >= 0.0f);
        flag13 = flag13 && !flag14;
        if (flag14) {
            if (proj->velocity.x != last.x)
                proj->velocity.x *= 0.1f;
            if (proj->velocity.y != last.y)
                proj->velocity.y *= 0.1f;
        }
    }
    if (flag13)
        return tr_projectile_kill(sim, proj);
    return TR_TICK_OK;
}

static int clone_half(tr_tick_sim_t *sim, int32_t src, float fade_mul);

int tr_projectile_rainbow_rod_hit(tr_tick_sim_t *sim, float px, float py, float mx, float my)
{
    /* Dedicated server skips SpawnParticlesDirect (ParticleOrchestrator.cs 59). */
    if (tr_tick_particle_server(sim))
        return TR_TICK_OK;
    /* ParticleOrchestrator.Spawn_RainbowRodHit (ParticleOrchestrator.cs
     * 1214-1258) at netMode 0. The PrettySparkle particles are presentation,
     * their Main.rand draws are not (2, then 7 per spoke); the 12 dust 267
     * and their clones are real. */
    float num2 = 6.0f, num3, num4;
    int32_t q;

    (void)tr_rng_next_double(&sim->main_rand, 1216u);
    num3 = rng_next_float(sim, 1218u);
    for (num4 = 0.0f; num4 < 1.0f; num4 += 1.0f / num2) {
        for (q = 0; q < 7; q++)
            (void)tr_rng_next_double(&sim->main_rand, 1220u);
    }
    for (q = 0; q < 12; q++) {
        float hue = fmodf(num3 + rng_next_float(sim, 1246u) * 0.12f, 1.0f);
        float lum = 0.4f + rng_next_float(sim, 1246u) * 0.25f;
        uint8_t r, g, b;
        int32_t ds = 6000;
        tr_tick_vec2_t c;
        float nfd;
        int rc;

        tr_projectile_hsl_to_rgb(hue, 1.0f, lum, &r, &g, &b);
        rc = tr_npc_dust_new(sim, px, py, 0, 0, 267, 0.0f, 0.0f, 0, r, g, b, 255, 1.0f, &ds);
        if (rc != TR_TICK_OK)
            return rc;
        c = next_vector2_circular(sim, 1.0f, 1.0f, 1248u);
        rc = tr_npc_dust_set_vec2(sim, ds, "velocity", c.x, c.y);
        nfd = rng_next_float(sim, 1249u) * 2.0f - 1.0f;
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_add_velocity(sim, ds, mx * nfd * 0.5f, my * nfd * 0.5f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "scale", 0.6f + rng_next_float(sim, 1251u) * 0.9f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 0.7f + rng_next_float(sim, 1252u) * 0.8f);
        if (rc == TR_TICK_OK)
            rc = clone_half(sim, ds, 0.75f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

int tr_projectile_stardust_punch(tr_tick_sim_t *sim, float px, float py, float mx, float my)
{
    /* Dedicated server skips SpawnParticlesDirect (ParticleOrchestrator.cs 59). */
    if (tr_tick_particle_server(sim))
        return TR_TICK_OK;
    /* ParticleOrchestrator.Spawn_StardustPunch at netMode 0. The two
     * PrettySparkle particles are presentation; their Main.rand draws are
     * not (1, then 7 for the single spoke); the 2 dust 267 and their clones
     * are real. */
    int32_t q;

    (void)rng_next_float(sim, 1263u);
    for (q = 0; q < 7; q++)
        (void)tr_rng_next_double(&sim->main_rand, 1266u);
    for (q = 0; q < 2; q++) {
        float hue = fmodf(0.59f + rng_next_float(sim, 1292u) * 0.05f, 1.0f);
        float lum = 0.4f + rng_next_float(sim, 1292u) * 0.25f;
        uint8_t r, g, b;
        int32_t ds = 6000;
        tr_tick_vec2_t c;
        float k;
        int rc;

        tr_projectile_hsl_to_rgb(hue, 1.0f, lum, &r, &g, &b);
        rc = tr_npc_dust_new(sim, px, py, 0, 0, 267, 0.0f, 0.0f, 0, r, g, b, 255, 1.0f, &ds);
        if (rc != TR_TICK_OK)
            return rc;
        c = next_vector2_circular(sim, 2.0f, 2.0f, 1294u);
        rc = tr_npc_dust_set_vec2(sim, ds, "velocity", c.x, c.y);
        k = 0.5f + 0.5f * rng_next_float(sim, 1295u);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_add_velocity(sim, ds, mx * k * 1.4f, my * k * 1.4f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "scale", 0.6f + rng_next_float(sim, 1297u) * 2.0f);
        if (rc != TR_TICK_OK)
            return rc;
        c = next_vector2_circular(sim, 16.0f, 16.0f, 1298u);
        rc = tr_npc_dust_add_position(sim, ds, c.x, c.y);
        if (rc == TR_TICK_OK)
            rc = clone_half(sim, ds, 0.75f);
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

static tr_tick_vec2_t dir_to_safe(tr_tick_vec2_t from, tr_tick_vec2_t to)
{
    /* from.DirectionTo(to).SafeNormalize(Vector2.Zero): Normalize multiplies
     * by 1 / Length (NaN at zero), SafeNormalize turns NaN to zero. */
    tr_tick_vec2_t d = { to.x - from.x, to.y - from.y }, u, z = { 0.0f, 0.0f };
    float inv = 1.0f / vec_len(d);

    u.x = d.x * inv;
    u.y = d.y * inv;
    return vec_safe_norm(u, z);
}

static int clone_half(tr_tick_sim_t *sim, int32_t src, float fade_mul)
{
    /* Dust.CloneDust(src); scale /= 2; fadeIn *= fade_mul; color = white. */
    int32_t c = 6000;
    int rc;

    if (src == 6000)
        return TR_TICK_OK;
    rc = tr_npc_dust_clone(sim, src, &c);
    if (rc != TR_TICK_OK || c == 6000)
        return rc;
    rc = tr_npc_dust_scale_mul(sim, c, 1.0f / 2.0f);
    if (rc == TR_TICK_OK) {
        tr_ck_value_t *o = tr_npc_dust_obj(sim, c);
        tr_ck_value_t *f = o ? tr_ck_obj_field_fast(o, "fadeIn") : NULL;

        if (f && f->kind == TR_CK_KIND_F32) {
            f->u.f32 *= fade_mul;
            /* The tree pool is still the live copy; mirror the slot into
             * sim->dust[] for the typed readers landing later. */
            rc = tr_world_dust_typed_sync_slot(sim, c);
        }
    }
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_set_color(sim, c, "color", 255, 255, 255, 255);
    return rc;
}

static int kill_trail(tr_tick_sim_t *sim, tr_tick_projectile_t *proj, int32_t trail_len)
{
    /* Projectile.cs 50975-51015 (79), 51044-51096 (16), 51129-51183 (34). */
    tr_tick_vec2_t target = center_of(proj);
    int32_t t = proj->type, k;
    float num31 = 0.0f;
    int rc;

    if (t == 79)
        num31 = rng_next_float(sim, 50976u);
    for (k = 0; k < trail_len; k++) {
        tr_tick_vec2_t v;
        int32_t cnt;
        float lerpv, scl, num;
        uint8_t cr, cg, cb;

        if (tr_projectile_old_pos_at(sim, proj, k, &v) != 0)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE, "aiStyle 9 Kill oldPos[%d]",
                                    (int)k);
        if (vec_zero(v))
            break;
        lerpv = get_lerp_value((float)trail_len, 0.0f, (float)k, 1);
        scl = 0.3f + (1.0f - 0.3f) * lerpv;
        if (t == 79) {
            tr_projectile_hsl_to_rgb(fmodf(num31 + lerpv, 1.0f), 1.0f, 0.65f, &cr, &cg, &cb);
            cnt = tr_rng_next_range(&sim->main_rand, 1, 4, 50983u);
            if ((float)k >= (float)trail_len * 0.3f)
                cnt--;
            if ((float)k >= (float)trail_len * 0.65f)
                cnt -= 2;
            if ((float)k >= (float)trail_len * 0.85f)
                cnt -= 3;
        } else if (t == 16) {
            tr_projectile_hsl_to_rgb(4.0f / 9.0f + rng_next_float(sim, 51050u) * (2.0f / 9.0f),
                                     1.0f, 0.65f, &cr, &cg, &cb);
            cnt = tr_rng_next_range(&sim->main_rand, 1, 4, 51051u);
            if ((float)k >= (float)trail_len * 0.3f)
                cnt--;
            if ((float)k >= (float)trail_len * 0.75f)
                cnt -= 2;
        } else {
            tr_projectile_hsl_to_rgb(rng_next_float(sim, 51135u) * (1.0f / 9.0f), 1.0f, 0.5f,
                                     &cr, &cg, &cb);
            cnt = tr_rng_next_range(&sim->main_rand, 1, 5, 51136u);
            if ((float)k >= (float)trail_len * 0.3f)
                cnt--;
            if ((float)k >= (float)trail_len * 0.75f)
                cnt -= 2;
        }
        {
            tr_tick_vec2_t dir = dir_to_safe(v, target);

            target = v;
            for (num = 0.0f; num < (float)cnt; num += 1.0f) {
                int32_t ds = 6000;
                int sparkle = t == 79 || tr_rng_next_max(&sim->main_rand, 3, 51062u) == 0;

                if (sparkle) {
                    float m;

                    rc = tr_npc_dust_new(sim, v.x, v.y, proj->width, proj->height, 267, 0.0f,
                                         0.0f, 0, cr, cg, cb, 255, 1.0f, &ds);
                    if (rc != TR_TICK_OK)
                        return rc;
                    m = rng_next_float(sim, 51065u) * 0.8f;
                    rc = tr_npc_dust_scale_velocity(sim, ds, m, m);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                    if (rc == TR_TICK_OK) {
                        float sc = t == 79 ? 0.9f + rng_next_float(sim, 51003u) * 1.2f
                                 : t == 16 ? rng_next_float(sim, 51067u) * 0.8f
                                           : rng_next_float(sim, 51152u) * 1.0f;

                        rc = tr_npc_dust_set_f32(sim, ds, "scale", sc);
                    }
                    if (rc == TR_TICK_OK) {
                        float fi = t == 34 ? rng_next_float(sim, 51153u) * 2.0f
                                           : rng_next_float(sim, 51068u) * 1.2f * scl;

                        rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", fi);
                    }
                    if (rc == TR_TICK_OK) {
                        float sp = t == 34 ? 8.0f : 6.0f;

                        rc = tr_npc_dust_add_velocity(sim, ds, dir.x * sp, dir.y * sp);
                    }
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_scale_mul(sim, ds, scl);
                    if (rc == TR_TICK_OK && t == 79) {
                        /* position = Lerp(oldPos + Size / 2, position, lerp). */
                        float px = 0.0f, py = 0.0f;
                        float bx = v.x + (float)proj->width * 0.5f, by = v.y + (float)proj->height * 0.5f;

                        rc = tr_npc_dust_get_vec2(sim, ds, "position", &px, &py);
                        if (rc == TR_TICK_OK)
                            rc = tr_npc_dust_set_vec2(sim, ds, "position",
                                                      bx + (px - bx) * lerpv,
                                                      by + (py - by) * lerpv);
                    }
                    if (rc == TR_TICK_OK)
                        rc = clone_half(sim, ds, t == 79 ? 0.85f : 0.5f);
                    if (rc != TR_TICK_OK)
                        return rc;
                } else {
                    rc = d_direct(sim, v.x, v.y, proj->width, proj->height, t == 16 ? 15 : 6,
                                  (0.0f - proj->velocity.x) * 0.2f,
                                  (0.0f - proj->velocity.y) * 0.2f, 100, 0, 0, 0, 0, 1.0f, &ds);
                    if (rc != TR_TICK_OK)
                        return rc;
                    if (t == 16) {
                        (void)tr_rng_next_max(&sim->main_rand, 2, 51084u);
                        rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                    } else if (tr_rng_next_max(&sim->main_rand, 2, 51170u) == 0) {
                        rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
                        if (rc == TR_TICK_OK)
                            rc = tr_npc_dust_scale_mul(sim, ds, 2.5f);
                    }
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_scale_velocity(sim, ds, 2.0f, 2.0f);
                    if (rc == TR_TICK_OK) {
                        float sp = t == 16 ? 9.0f : 6.0f;

                        rc = tr_npc_dust_add_velocity(sim, ds, dir.x * sp, dir.y * sp);
                    }
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_scale_mul(sim, ds, scl);
                    if (rc == TR_TICK_OK && t == 16)
                        rc = tr_npc_dust_set_f32(sim, ds, "fadeIn",
                                                 (0.6f + rng_next_float(sim, 51092u) * 0.4f) * scl);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_dust_set_bool(sim, ds, "noLightEmittence", 1);
                    if (rc != TR_TICK_OK)
                        return rc;
                }
            }
        }
    }
    return TR_TICK_OK;
}

static int kill_burst(tr_tick_sim_t *sim, tr_tick_projectile_t *proj)
{
    int32_t k, ds;
    int rc;

    if (proj->type == 79) {
        /* Projectile.cs 51017-51033: two clientOnly RainbowRodHit spawns,
         * then 14 dust 66 with hslToRgb(NextFloat). */
        float num37;
        uint8_t r, g, b;

        for (num37 = 0.0f; num37 < 0.5f; num37 += 0.25f) {
            /* Vector2.UnitX.RotatedBy(num37 * 2pi) * 16f (Utils.cs 966-974). */
            double rad = (double)(num37 * ((float)3.14159265358979323846 * 2.0f));
            float cs = (float)cos(rad), sn = (float)sin(rad);
            float mx = (0.0f + (1.0f * cs - 0.0f * sn)) * 16.0f;
            float my = (0.0f + (1.0f * sn + 0.0f * cs)) * 16.0f;
            tr_tick_vec2_t cen = center_of(proj);

            rc = tr_projectile_rainbow_rod_hit(sim, cen.x, cen.y, mx, my);
            if (rc != TR_TICK_OK)
                return rc;
        }
        for (k = 0; k < 14; k++) {
            tr_projectile_hsl_to_rgb(rng_next_float(sim, 51029u), 1.0f, 0.5f, &r, &g, &b);
            ds = 6000;
            rc = tr_npc_dust_new(sim, proj->position.x, proj->position.y, proj->width,
                                 proj->height, 66, 0.0f, 0.0f, 100, r, g, b, 255, 1.7f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 3.0f, 3.0f);
            if (rc != TR_TICK_OK)
                return rc;
        }
        return TR_TICK_OK;
    }
    for (k = 0; k < 20; k++) {
        tr_tick_vec2_t circ;
        float vx = 0.0f, vy = 0.0f;
        int is16 = proj->type == 16;
        float sx = is16 ? 0.0f : (0.0f - proj->velocity.x) * 0.2f;
        float sy = is16 ? 0.0f : (0.0f - proj->velocity.y) * 0.2f;
        float add = is16 ? 0.01f : 0.1f;

        rc = d_direct(sim, proj->position.x, proj->position.y, proj->width, proj->height,
                      is16 ? 15 : 6, sx, sy, is16 ? 0 : 100, 0, 0, 0, 0, 1.0f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
        if (rc != TR_TICK_OK)
            return rc;
        circ = next_vector2_circular(sim, 1.0f, 1.0f, 51101u);
        rc = tr_npc_dust_set_vec2(sim, ds, "velocity", circ.x * (is16 ? 1.5f : 6.0f),
                                  circ.y * (is16 ? 1.5f : 6.0f));
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_f32(sim, ds, "scale",
                                     is16 ? 1.2f + rng_next_float(sim, 51102u) * 0.5f : 1.6f);
        if (rc == TR_TICK_OK && !is16)
            rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", 1.3f + rng_next_float(sim, 51192u) * 1.0f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noLightEmittence", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_add_velocity(sim, ds, proj->velocity.x * add, proj->velocity.y * add);
        if (rc == TR_TICK_OK && is16) {
            int32_t n;

            rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
            n = tr_rng_next_range(&sim->main_rand, 1, 16, 51107u);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_add_position(sim, ds, vx * (float)n, vy * (float)n);
        }
        if (rc != TR_TICK_OK)
            return rc;
        rc = d_direct(sim, proj->position.x, proj->position.y, proj->width, proj->height,
                      is16 ? 15 : 6, sx, sy, 100, 0, 0, 0, 0, 1.0f, &ds);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_scale_velocity(sim, ds, is16 ? 1.2f : 2.0f, is16 ? 1.2f : 2.0f);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noLight", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_set_bool(sim, ds, "noLightEmittence", 1);
        if (rc == TR_TICK_OK)
            rc = tr_npc_dust_add_velocity(sim, ds, proj->velocity.x * add, proj->velocity.y * add);
        if (rc == TR_TICK_OK && is16) {
            int32_t n;

            rc = tr_npc_dust_scale_mul(sim, ds, 0.8f + rng_next_float(sim, 51115u) * 0.2f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
            n = tr_rng_next_range(&sim->main_rand, 1, 16, 51117u);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_add_position(sim, ds, vx * (float)n, vy * (float)n);
        }
        if (rc != TR_TICK_OK)
            return rc;
    }
    return TR_TICK_OK;
}

int tr_projectile_ai_style_009_kill_visuals(tr_tick_sim_t *sim,
                                            tr_tick_projectile_t *proj)
{
    int32_t trail_len;
    int rc;

    if (!sim || !proj)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "aiStyle 9 Kill has no sim");
    if (!tr_projectile_style9_supported_type(proj->type)) {
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented Kill aiStyle 9 type=%d Projectile.cs 50966",
                                (int)proj->type);
    }
    trail_len = tr_proj_sets_trail_cache_length(proj->type);
    if (trail_len <= 0)
        trail_len = 10;
    /* SoundEngine.PlaySound skipped under Main.dedServ. */
    rc = kill_trail(sim, proj, trail_len);
    if (rc != TR_TICK_OK)
        return rc;
    return kill_burst(sim, proj);
}
