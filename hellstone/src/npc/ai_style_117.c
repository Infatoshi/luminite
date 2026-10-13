/* Exact port of NPC.AI_117_BloodNautilus.
 * Oracle: NPC.cs 32018-32021 / 35087-35400. Census type 618 Dreadnautilus.
 * Fixtures cover spawn-in (ai[0]==-1) and the first approach / attack-enter
 * ticks (ai[0]==0). Charge, blood-shot, and call-for-help stay fail-closed. */

#include "terraria/light.h"
#include "terraria/npc/npc_ai.h"
#include "terraria/npc/combat.h"
#include "terraria/world/dust_update.h"

#include "terraria/npc/npc.h"
#include "terraria/world.h"
#include "terraria/tile_query.h"
#include "terraria/projectile/projectile.h"
#include "terraria/collision_query.h"
#include "terraria/collision_tile.h"
#include "terraria/numeric.h"
#include "terraria/rng_stream.h"
#include "terraria/tables/npc_sets.h"
#include "terraria/tick_checkpoint.h"

#include <math.h>
#include <string.h>

static const int32_t k_style117_types[] = {
    618
};

static const float k_pi = (float)3.14159265358979323846;
static const float k_mouth_bias = 0.47123894f;
static const float k_move_speed = 0.15f;
static const float k_fly_speed = 7.5f;
static const float k_approach_time = 60.0f;

int tr_npc_style117_supported_type(int32_t type)
{
    size_t i;
    for (i = 0; i < sizeof(k_style117_types) / sizeof(k_style117_types[0]); i++) {
        if (k_style117_types[i] == type)
            return 1;
    }
    return 0;
}

static float rng_next_float(tr_tick_sim_t *sim, uint32_t site)
{
    /* Utils.NextFloat: (float)NextDouble. Utils.cs 754. */
    return (float)tr_rng_next_double(&sim->main_rand, site);
}

static float npc_center_x(const tr_tick_npc_t *npc)
{
    /* Entity.Center.X. Entity.cs 77. */
    return npc->position.x + (float)(npc->width / 2);
}

static float npc_center_y(const tr_tick_npc_t *npc)
{
    return npc->position.y + (float)(npc->height / 2);
}

static float player_center_x(const tr_tick_player_t *pl)
{
    return pl->position.x + (float)(pl->width / 2);
}

static float player_center_y(const tr_tick_player_t *pl)
{
    return pl->position.y + (float)(pl->height / 2);
}

static float aimed_center_x(const tr_tick_player_t *pl)
{
    /* NPCAimedTarget.Center = Position + Size / 2f. NPCAimedTarget.cs 17. */
    return pl->position.x + (float)pl->width * 0.5f;
}

static float aimed_center_y(const tr_tick_player_t *pl)
{
    return pl->position.y + (float)pl->height * 0.5f;
}

static float vec2_dist(float ax, float ay, float bx, float by)
{
    /* FNA Vector2.Distance. */
    float v1 = ax - bx;
    float v2 = ay - by;
    return (float)sqrt((double)((v1 * v1) + (v2 * v2)));
}

static void vec2_normalize(float x, float y, float *out_x, float *out_y)
{
    /* FNA Vector2.Normalize. */
    float val = 1.0f / (float)sqrt((double)((x * x) + (y * y)));
    *out_x = x * val;
    *out_y = y * val;
}

static float vec2_to_rotation(float x, float y)
{
    /* Utils.ToRotation. Utils.cs 963. */
    return (float)atan2((double)y, (double)x);
}

static int32_t math_sign_f32(float x)
{
    /* System.Math.Sign(float). */
    if (x < 0.0f)
        return -1;
    if (x > 0.0f)
        return 1;
    return 0;
}

static float wrap_angle(float angle)
{
    /* MathHelper.WrapAngle. FNA MathHelper.cs 314-329. */
    if (angle > -k_pi && angle <= k_pi)
        return angle;
    angle = fmodf(angle, k_pi * 2.0f);
    if (angle <= -k_pi)
        return angle + k_pi * 2.0f;
    if (angle > k_pi)
        return angle - k_pi * 2.0f;
    return angle;
}

static float angle_towards(float cur, float target, float max_change)
{
    /* Utils.AngleTowards. Utils.cs 1162-1175. */
    float d;
    float lo;

    cur = wrap_angle(cur);
    target = wrap_angle(target);
    if (cur < target) {
        if (target - cur > k_pi)
            cur += k_pi * 2.0f;
    } else if (cur - target > k_pi) {
        cur -= k_pi * 2.0f;
    }
    d = target - cur;
    lo = 0.0f - max_change;
    if (d > max_change)
        d = max_change;
    if (d < lo)
        d = lo;
    cur += d;
    return wrap_angle(cur);
}

static void simple_fly_movement(tr_tick_npc_t *npc, float dx, float dy,
                                float move_speed)
{
    /* NPC.SimpleFlyMovement. NPC.cs 58701-58724. */
    if (npc->velocity.x < dx) {
        npc->velocity.x += move_speed;
        if (npc->velocity.x < 0.0f && dx > 0.0f)
            npc->velocity.x += move_speed;
    } else if (npc->velocity.x > dx) {
        npc->velocity.x -= move_speed;
        if (npc->velocity.x > 0.0f && dx < 0.0f)
            npc->velocity.x -= move_speed;
    }
    if (npc->velocity.y < dy) {
        npc->velocity.y += move_speed;
        if (npc->velocity.y < 0.0f && dy > 0.0f)
            npc->velocity.y += move_speed;
    } else if (npc->velocity.y > dy) {
        npc->velocity.y -= move_speed;
        if (npc->velocity.y > 0.0f && dy < 0.0f)
            npc->velocity.y -= move_speed;
    }
}

static tr_tick_player_t *player_at(tr_tick_sim_t *sim, int32_t i)
{
    if (!sim || i < 0 || i >= TR_TICK_SIM_PLAYER_CAP)
        return NULL;
    return &sim->players[i];
}

static int has_valid_player_target(const tr_tick_sim_t *sim, const tr_tick_npc_t *npc)
{
    /* NPC.HasValidTarget player branch. NPC.cs 795-804. */
    int32_t t = npc->target;
    const tr_tick_player_t *pl;

    if (t < 0 || t >= 255)
        return 0;
    if (t >= TR_TICK_SIM_PLAYER_CAP)
        return 0;
    pl = &sim->players[t];
    if (!pl->active || pl->dead || pl->ghost)
        return 0;
    return 1;
}

static tr_ck_value_t *ck_obj_field(tr_ck_value_t *obj, const char *name)
{
    return tr_ck_obj_field_fast(obj, name);
}


static int dust_blood_write(tr_tick_sim_t *sim, tr_tick_npc_t *npc, int32_t idx)
{
    tr_ck_value_t *slot;
    tr_ck_value_t *f;
    float vx;
    float vy;
    float scale;

    /* NPC.cs 35111-35117 on the returned dust (6000 when culled). */
    slot = tr_npc_dust_obj(sim, idx);
    if (!slot)
        return TR_TICK_OK;
    f = ck_obj_field(slot, "velocity");
    if (!f || f->kind != TR_CK_KIND_VEC2)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                "Main.dust[6000].velocity NPC.cs 35111");
    vx = f->u.vec2.x * 0.5f;
    vy = f->u.vec2.y * 0.5f;
    if (vy < 0.0f)
        vy *= -1.0f;
    scale = 1.0f + rng_next_float(sim, 35116u) * 0.4f;
    vx += npc->velocity.x * 0.3f;
    vy += npc->velocity.y * 0.3f;
    f->u.vec2.x = vx;
    f->u.vec2.y = vy;
    f = ck_obj_field(slot, "alpha");
    if (f && f->kind == TR_CK_KIND_I32)
        f->u.i32 = 120;
    f = ck_obj_field(slot, "scale");
    if (f && f->kind == TR_CK_KIND_F32)
        f->u.f32 = scale;
    /* The tree pool is still the live copy; mirror the slot into
     * sim->dust[] for the typed readers landing later. */
    return tr_world_dust_typed_sync_slot(sim, idx);
}

static int ambient_blood_dust(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int rc;

    /* NPC.cs 35108-35119. Next(4) always runs when ai[0] != -1. Dust.NewDust
     * is culled off-screen; NextFloat still runs on the dummy slot. */
    if (tr_rng_next_max(&sim->main_rand, 4, 35108u) != 0)
        return TR_TICK_OK;
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    /* new Vector2(5f) is (5, 5). FNA Vector2(float). */
    {
        int32_t idx = 6000;

        rc = tr_npc_dust_new(sim, npc->position.x + 5.0f, npc->position.y + 5.0f,
                             npc->width - 10, npc->height - 10, 5, 0.0f, 0.0f, 0,
                             0, 0, 0, 0, 1.0f, &idx);
        if (rc == TR_TICK_OK)
            rc = dust_blood_write(sim, npc, idx);
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return rc;
}

static int get_aimed_center(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                            float *out_x, float *out_y)
{
    /* GetTargetData then day/blood-moon override. NPC.cs 35129-35131. */
    tr_tick_player_t *pl;
    int32_t t = npc->target;

    *out_x = 0.0f;
    *out_y = 0.0f;
    if (t >= 300 && t < 500)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_117 NPC target GetTargetData NPC.cs 988");
    if (npc->type >= 0 && npc->type < 688
        && tr_npc_sets_uses_new_targetting(npc->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_117 UsesNewTargetting NPC.cs 829");
    if (!has_valid_player_target(sim, npc))
        return TR_TICK_OK;
    if (sim->world.day_time || !sim->world.blood_moon)
        return TR_TICK_OK;
    pl = player_at(sim, npc->target);
    if (!pl)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_117 target slot NPC.cs 991");
    *out_x = aimed_center_x(pl);
    *out_y = aimed_center_y(pl);
    return TR_TICK_OK;
}

static int maybe_retarget_far(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    tr_tick_player_t *pl;
    int32_t t = npc->target;
    float dist;

    /* NPC.cs 35126-35127. */
    if (t < 0 || t >= 255)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_117 player[target] NPC.cs 35126");
    pl = player_at(sim, t);
    if (!pl)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_117 player slot NPC.cs 35126");
    dist = vec2_dist(player_center_x(pl), player_center_y(pl),
                     npc_center_x(npc), npc_center_y(npc));
    if (pl->dead || dist > 2000.0f)
        return tr_npc_target_closest(sim, npc, 1);
    return TR_TICK_OK;
}

static int case_spawn_in(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                         float aimed_x, float aimed_y)
{
    int32_t num17;

    /* NPC.cs 35135-35179. */
    npc->velocity.x *= 0.98f;
    npc->velocity.y *= 0.98f;
    num17 = math_sign_f32(aimed_x - npc_center_x(npc));
    if (num17 != 0) {
        npc->direction = num17;
        npc->sprite_direction = -npc->direction;
    }
    if (npc->local_ai[1] == 0.0f && npc->alpha < 100) {
        /* Spawn burst. NPC.cs 35143-35155. */
        const int32_t num18 = 36;
        int32_t l;

        npc->local_ai[1] = 1.0f;
        for (l = 0; l < num18; l++) {
            float nx, ny, bx, by, rx, ry, c, sn, v4x, v4y, cx, cy, n4x, n4y;
            double r;
            int32_t ds = 6000;
            int rcb;

            npc->position.x += npc->net_offset.x;
            npc->position.y += npc->net_offset.y;
            vec2_normalize(npc->velocity.x, npc->velocity.y, &nx, &ny);
            bx = nx * ((float)npc->width / 2.0f) * 0.75f * 0.5f;
            by = ny * (float)npc->height * 0.75f * 0.5f;
            r = (double)((float)(l - (num18 / 2 - 1)) * (k_pi * 2.0f) / (float)num18);
            c = (float)cos(r);
            sn = (float)sin(r);
            rx = 0.0f + (bx * c - by * sn);
            ry = 0.0f + (bx * sn + by * c);
            cx = npc_center_x(npc);
            cy = npc_center_y(npc);
            v4x = rx + cx - cx;
            v4y = ry + cy - cy;
            rcb = tr_npc_dust_new(sim, rx + cx + v4x, ry + cy + v4y, 0, 0, 5, v4x * 2.0f,
                                  v4y * 2.0f, 100, 0, 0, 0, 0, 1.4f, &ds);
            if (rcb == TR_TICK_OK)
                rcb = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
            vec2_normalize(v4x, v4y, &n4x, &n4y);
            if (rcb == TR_TICK_OK)
                rcb = tr_npc_dust_set_vec2(sim, ds, "velocity", n4x * 3.0f, n4y * 3.0f);
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            if (rcb != TR_TICK_OK)
                return rcb;
        }
    }
    if (npc->ai[2] > 5.0f) {
        /* NPC.cs 35157-35168. */
        tr_collision_ctx_t ctx;
        tr_vec2_t pos;

        npc->velocity.y = -2.5f;
        npc->alpha -= 10;
        memset(&ctx, 0, sizeof(ctx));
        ctx.world = &sim->ck->world;
        ctx.max_tiles_x = sim->world.max_tiles_x;
        ctx.max_tiles_y = sim->world.max_tiles_y;
        pos.x = npc->position.x;
        pos.y = npc->position.y;
        if (tr_collision_solid_collision(&ctx, pos, npc->width, npc->height)) {
            npc->alpha += 15;
            if (npc->alpha > 150)
                npc->alpha = 150;
        }
        if (npc->alpha < 0)
            npc->alpha = 0;
    }
    npc->ai[2] += 1.0f;
    if (npc->ai[2] >= 50.0f) {
        npc->ai[0] = 0.0f;
        npc->ai[1] = 0.0f;
        npc->ai[2] = 0.0f;
        npc->ai[3] = 0.0f;
        npc->net_update = 1;
    }
    return TR_TICK_OK;
}

static int case_approach(tr_tick_sim_t *sim, tr_tick_npc_t *npc,
                         float aimed_x, float aimed_y, int32_t *num9)
{
    float dest_x;
    float dest_y;
    float dx;
    float dy;
    float num15;
    int32_t num16;

    /* NPC.cs 35181-35217. */
    dest_x = aimed_x + (0.0f - npc->ai[2]) * 300.0f;
    dest_y = aimed_y + -200.0f;
    if (vec2_dist(npc_center_x(npc), npc_center_y(npc), dest_x, dest_y) > 50.0f) {
        /* Entity.DirectionTo. Entity.cs 181. */
        vec2_normalize(dest_x - npc_center_x(npc), dest_y - npc_center_y(npc),
                       &dx, &dy);
        simple_fly_movement(npc, dx * k_fly_speed, dy * k_fly_speed, k_move_speed);
    }
    npc->direction = (npc_center_x(npc) < aimed_x) ? 1 : -1;
    vec2_normalize(aimed_x - npc_center_x(npc), aimed_y - npc_center_y(npc),
                   &dx, &dy);
    num15 = vec2_to_rotation(dx, dy) - k_mouth_bias * (float)npc->sprite_direction;
    if (npc->sprite_direction == -1)
        num15 += k_pi;
    if (npc->sprite_direction != npc->direction) {
        npc->sprite_direction = npc->direction;
        npc->rotation = 0.0f - npc->rotation;
        num15 = 0.0f - num15;
    }
    npc->rotation = angle_towards(npc->rotation, num15, 0.02f);
    npc->ai[1] += 1.0f;
    if (npc->ai[1] > k_approach_time) {
        *num9 = 1;
        num16 = tr_f32_to_i32(npc->ai[3]);
        if (num16 % 7 == 3)
            *num9 = 3;
        else if (num16 % 2 == 0)
            *num9 = 2;
        else
            *num9 = 1;
        /* SoundEngine.PlaySound is presentation. NPC.cs 35208 / 35212. */
    }
    return TR_TICK_OK;
}

static float angle_lerp(float cur, float target, float amount)
{
    /* Utils.AngleLerp. Utils.cs 1144-1160. */
    float angle, num;

    if (target < cur) {
        num = target + k_pi * 2.0f;
        angle = (num - cur > cur - target) ? cur + (target - cur) * amount
                                            : cur + (num - cur) * amount;
    } else {
        if (!(target > cur))
            return cur;
        num = target - k_pi * 2.0f;
        angle = (target - cur > cur - num) ? cur + (num - cur) * amount
                                            : cur + (target - cur) * amount;
    }
    return wrap_angle(angle);
}

static void mouth(const tr_tick_npc_t *npc, float *px, float *py, float *dx, float *dy)
{
    /* NPC.BloodNautilus_GetMouthPositionAndRotation. NPC.cs 50317-50325. */
    float num = npc->rotation + k_mouth_bias * (float)npc->sprite_direction;

    if (npc->sprite_direction == -1)
        num += k_pi;
    *dx = (float)cos((double)num);
    *dy = (float)sin((double)num);
    *px = npc_center_x(npc) + *dx * 50.0f;
    *py = npc_center_y(npc) + *dy * 50.0f;
}

static void circ(tr_tick_sim_t *sim, float hw, float hh, uint32_t site, float *x, float *y)
{
    /* Utils.NextVector2Circular: NextVector2Unit() * (hw, hh) * NextFloat(). */
    float a = 6.28318548f * rng_next_float(sim, site);
    float m = rng_next_float(sim, site);

    *x = (float)cos((double)a) * hw * m;
    *y = (float)sin((double)a) * hh * m;
}

static int mouth_dust(tr_tick_sim_t *sim, float bx, float by, float half, int32_t type,
                      int32_t alpha, float scale, float fade, float cx, float cy, float r,
                      float add, int toward, int ng, float back_x, float back_y,
                      uint32_t site)
{
    /* Dust.NewDustDirect(base - half, 2 half, 2 half, type, 0, 0, alpha,
     * Transparent, scale); velocity = position.DirectionTo/From(c +
     * NextVector2Circular(r, r)) * (|velocity| + add); then fadeIn,
     * noGravity and position -= back. NPC.cs 35237-35309. */
    int32_t ds = 6000;
    float px = 0.0f, py = 0.0f, vx = 0.0f, vy = 0.0f, ox, oy, nx, ny, len;
    int rc = tr_npc_dust_new(sim, bx - half, by - half, (int32_t)(half * 2.0f),
                             (int32_t)(half * 2.0f), type, 0.0f, 0.0f, alpha, 0, 0, 0, 0, scale,
                             &ds);

    if (rc == TR_TICK_OK && fade != 0.0f)
        rc = tr_npc_dust_set_f32(sim, ds, "fadeIn", fade);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_get_vec2(sim, ds, "position", &px, &py);
    if (rc == TR_TICK_OK)
        rc = tr_npc_dust_get_vec2(sim, ds, "velocity", &vx, &vy);
    if (rc != TR_TICK_OK)
        return rc;
    circ(sim, r, r, site, &ox, &oy);
    if (toward)
        vec2_normalize(cx + ox - px, cy + oy - py, &nx, &ny);
    else
        vec2_normalize(px - (cx + ox), py - (cy + oy), &nx, &ny);
    len = (float)sqrt((double)(vx * vx + vy * vy)) + add;
    rc = tr_npc_dust_set_vec2(sim, ds, "velocity", nx * len, ny * len);
    if (rc == TR_TICK_OK && ng)
        rc = tr_npc_dust_set_bool(sim, ds, "noGravity", 1);
    if (rc == TR_TICK_OK && (back_x != 0.0f || back_y != 0.0f))
        rc = tr_npc_dust_set_vec2(sim, ds, "position", px - back_x, py - back_y);
    return rc;
}

static int blood_spray(tr_tick_sim_t *sim, float mx, float my, float dx, float dy, float near,
                       float far)
{
    /* The dust-5 pair of cases 1 and 2. NPC.cs 35258-35263, 35286-35291. */
    int rc = mouth_dust(sim, mx + dx * near, my + dy * near, 15.0f, 5, 0, 1.5f, 0.0f, mx, my,
                        5.0f, 0.0f, 0, 0, dx * 60.0f, dy * 60.0f, 35259u);

    if (rc == TR_TICK_OK)
        rc = mouth_dust(sim, mx + dx * far, my + dy * far, 20.0f, 5, 100, 1.5f, 0.0f, mx, my,
                        10.0f, 5.0f, 0, 0, dx * 100.0f, dy * 100.0f, 35262u);
    return rc;
}

static int case_charge(tr_tick_sim_t *sim, tr_tick_npc_t *npc, float aimed_x, float aimed_y,
                       int32_t *num9, int *flag)
{
    /* NPC.cs 35218-35274. num3 = 90, num4 = 180. Sound is presentation. */
    const float num3 = 90.0f, num4 = 180.0f;
    float cx = npc_center_x(npc), cy = npc_center_y(npc), fx, fy, num20, mx, my, mdx, mdy;
    int32_t m;
    int rc;

    npc->direction = !(cx < aimed_x) ? 1 : -1;
    vec2_normalize(cx - aimed_x, cy - aimed_y, &fx, &fy); /* DirectionFrom */
    num20 = vec2_to_rotation(fx, fy) - k_mouth_bias * (float)npc->sprite_direction;
    if (npc->sprite_direction == -1)
        num20 += k_pi;
    if (npc->sprite_direction != npc->direction && npc->ai[1] < num3) {
        npc->sprite_direction = npc->direction;
        npc->rotation = 0.0f - npc->rotation;
        num20 = 0.0f - num20;
    }
    if (npc->ai[1] < num3) {
        *flag = 1;
        npc->velocity.x *= 0.95f;
        npc->velocity.y *= 0.95f;
        npc->rotation = angle_lerp(npc->rotation, num20, 0.02f);
        npc->position.x += npc->net_offset.x;
        npc->position.y += npc->net_offset.y;
        mouth(npc, &mx, &my, &mdx, &mdy);
        rc = mouth_dust(sim, mx + mdx * 60.0f, my + mdy * 60.0f, 40.0f, 16, 150, 0.6f, 1.0f, mx,
                        my, 15.0f, 0.0f, 1, 1, 0.0f, 0.0f, 35228u);
        if (rc == TR_TICK_OK)
            rc = mouth_dust(sim, mx + mdx * 100.0f, my + mdy * 100.0f, 30.0f, 16, 100, 0.9f,
                            1.5f, mx, my, 15.0f, 5.0f, 1, 1, 0.0f, 0.0f, 35232u);
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        if (rc != TR_TICK_OK)
            return rc;
    } else if (npc->ai[1] < num3 + num4) {
        npc->position.x += npc->net_offset.x;
        npc->position.y += npc->net_offset.y;
        npc->rotation = angle_lerp(npc->rotation, num20, 0.05f);
        mouth(npc, &mx, &my, &mdx, &mdy);
        cx = npc_center_x(npc);
        cy = npc_center_y(npc);
        if (vec2_dist(cx, cy, aimed_x, aimed_y) > 150.0f) {
            float tx, ty;

            vec2_normalize(aimed_x - cx, aimed_y - cy, &tx, &ty);
            npc->velocity.x = mdx * -16.0f + tx * 1.5f;
            npc->velocity.y = mdy * -16.0f + ty * 1.5f;
        }
        for (m = 0; m < 4; m++) {
            rc = blood_spray(sim, mx, my, mdx, mdy, 60.0f, 100.0f);
            if (rc != TR_TICK_OK) {
                npc->position.x -= npc->net_offset.x;
                npc->position.y -= npc->net_offset.y;
                return rc;
            }
        }
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
    }
    npc->ai[1] += 1.0f;
    if (npc->ai[1] >= num3 + num4)
        *num9 = 0;
    return TR_TICK_OK;
}

static int case_blood_shots(tr_tick_sim_t *sim, tr_tick_npc_t *npc, float aimed_x,
                            float aimed_y, int32_t *num9)
{
    /* NPC.cs 35276-35352. num5 = 90, num6 = 90, num7 = 3. */
    const float num5 = 90.0f, num6 = 90.0f;
    const int32_t num7 = 3;
    float cx = npc_center_x(npc), cy = npc_center_y(npc), tx, ty, num12, mx, my, mdx, mdy;
    int32_t i;
    int rc;

    npc->direction = (cx < aimed_x) ? 1 : -1;
    vec2_normalize(aimed_x - cx, aimed_y - cy, &tx, &ty);
    num12 = vec2_to_rotation(tx, ty) - k_mouth_bias * (float)npc->sprite_direction;
    if (npc->sprite_direction == -1)
        num12 += k_pi;
    if (npc->sprite_direction != npc->direction) {
        npc->sprite_direction = npc->direction;
        npc->rotation = 0.0f - npc->rotation;
        num12 = 0.0f - num12;
    }
    npc->rotation = angle_lerp(npc->rotation, num12, 0.2f);
    if (npc->ai[1] < num5) {
        npc->position.x += npc->net_offset.x;
        npc->position.y += npc->net_offset.y;
        npc->velocity.x *= 0.95f;
        npc->velocity.y *= 0.95f;
        mouth(npc, &mx, &my, &mdx, &mdy);
        rc = TR_TICK_OK;
        if (tr_rng_next_max(&sim->main_rand, 4, 35291u) != 0) {
            rc = mouth_dust(sim, mx + mdx * 60.0f, my + mdy * 60.0f, 60.0f, 16, 150, 0.6f, 1.0f,
                            mx, my, 15.0f, 3.0f, 1, 1, 0.0f, 0.0f, 35293u);
            if (rc == TR_TICK_OK)
                rc = mouth_dust(sim, mx + mdx * 100.0f, my + mdy * 100.0f, 80.0f, 16, 100, 0.9f,
                                1.5f, mx, my, 15.0f, 5.0f, 1, 1, 0.0f, 0.0f, 35297u);
        }
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        if (rc != TR_TICK_OK)
            return rc;
    } else if (npc->ai[1] < num5 + num6) {
        float num13;

        npc->position.x += npc->net_offset.x;
        npc->position.y += npc->net_offset.y;
        npc->velocity.x *= 0.9f;
        npc->velocity.y *= 0.9f;
        num13 = fmodf(npc->ai[1] - num5, num6 / (float)num7);
        mouth(npc, &mx, &my, &mdx, &mdy);
        rc = TR_TICK_OK;
        if (num13 < num6 / (float)num7 * 0.8f) {
            for (i = 0; i < 5 && rc == TR_TICK_OK; i++)
                rc = blood_spray(sim, mx, my, mdx, mdy, 50.0f, 90.0f);
        }
        if (rc == TR_TICK_OK && (int32_t)num13 == 0) {
            npc->velocity.x += mdx * -8.0f;
            npc->velocity.y += mdy * -8.0f;
            for (i = 0; i < 20 && rc == TR_TICK_OK; i++)
                rc = blood_spray(sim, mx, my, mdx, mdy, 60.0f, 100.0f);
            if (rc == TR_TICK_OK && sim->world.net_mode != 1) {
                int32_t num14 = tr_rng_next_range(&sim->main_rand, 5, 11, 35327u);
                float vx0 = mdx * 10.0f, vy0 = mdy * 10.0f;
                /* GetAttackDamage_ForProjectiles(30, 25). NPC.cs 1188-1195. */
                float amount = tr_npc_expert_mode(sim)
                    ? 1.0f : 0.0f;
                int32_t dmg = tr_f32_to_i32(30.0f + (25.0f - 30.0f) * amount);
                int32_t k;

                for (k = 0; k < num14 && rc == TR_TICK_OK; k++) {
                    /* NextVector2Square(-6, 6). Utils.cs 760. */
                    float sx = 12.0f * (float)tr_rng_next_double(&sim->main_rand, 35331u) + -6.0f;
                    float sy = 12.0f * (float)tr_rng_next_double(&sim->main_rand, 35331u) + -6.0f;
                    int32_t ps = 1000;

                    rc = tr_projectile_new(sim, mx - mdx * 5.0f, my - mdy * 5.0f, vx0 + sx,
                                           vy0 + sy, 814, dmg, 0.0f, sim->world.my_player, 0.0f,
                                           0.0f, 0.0f, &ps);
                    if (rc == TR_TICK_OK)
                        rc = tr_npc_projectile_from_npc(sim, npc, ps);
                }
            }
        }
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        if (rc != TR_TICK_OK)
            return rc;
    }
    npc->ai[1] += 1.0f;
    if (npc->ai[1] >= num5 + num6)
        *num9 = 0;
    return TR_TICK_OK;
}

static int call_for_help(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    /* NPC.BloodNautilus_CallForHelp. NPC.cs 35403-35437. */
    const tr_world_t *w = &sim->ck->world;
    tr_tick_player_t *pl = player_at(sim, npc->target);
    float cx = npc_center_x(npc), cy = npc_center_y(npc);
    int32_t px, py, num = 20, num2 = 3, num3 = 8, num4 = 2, num5 = 0, count = 0, k;
    tr_collision_query_t cq;

    if (sim->world.net_mode == 1 || !pl || !pl->active || pl->dead
        || vec2_dist(cx, cy, player_center_x(pl), player_center_y(pl)) > 2000.0f)
        return TR_TICK_OK;
    for (k = 0; k < 200 && k < sim->npc_count; k++)
        if (sim->npcs[k].active && sim->npcs[k].type == 619)
            count++;
    if (count >= 3)
        return TR_TICK_OK;
    px = (int32_t)cx >> 4;
    py = (int32_t)cy >> 4;
    tr_collision_query_init(&cq, &sim->ck->world);
    cq.max_tiles_x = sim->world.max_tiles_x;
    cq.max_tiles_y = sim->world.max_tiles_y;
    cq.tile_solid = sim->world.tile_solid;
    cq.tile_solid_len = 699;
    cq.tile_solid_top = sim->world.tile_solid_top;
    cq.tile_solid_top_len = 699;
    while (num5 < 100) {
        int32_t num6, num7;
        size_t id;

        num5++;
        num6 = tr_rng_next_range(&sim->main_rand, px - num, px + num + 1, 35418u);
        num7 = tr_rng_next_range(&sim->main_rand, py - num, py + num + 1, 35419u);
        if (num6 < 0 || num7 < 0 || num6 >= w->width || num7 >= w->height)
            return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                    "unimplemented CallForHelp off-world tile NPC.cs 35420");
        id = tr_tile_id(w, num6, num7);
        if ((num7 < py - num3 || num7 > py + num3 || num6 < px - num3 || num6 > px + num3)
            && (num7 < py - num2 || num7 > py + num2 || num6 < px - num2 || num6 > px + num2)
            && !((w->state[id].bits & TR_STATE_ACTIVE)
                 && !(w->state[id].bits & TR_STATE_ACTUATED))) {
            int flag2 = 1, solid = 0;

            if ((w->liquid[id].flags & TR_LIQUID_TYPE_MASK) == TR_LIQUID_LAVA)
                flag2 = 0; /* Tile.lava(): liquid type only. */
            if (flag2) {
                if (tr_collision_solid_tiles(&cq, num6 - num4, num6 + num4, num7 - num4,
                                             num7 + num4, &solid) != 0)
                    return tr_tick_sim_fail(sim, TR_TICK_ERR_STATE,
                                            "CallForHelp SolidTiles NPC.cs 35424");
                if (solid)
                    flag2 = 0;
            }
            if (flag2 && !tr_collision_can_hit_line(&cq, cx, cy, 0, 0, player_center_x(pl),
                                                    player_center_y(pl), 0, 0))
                flag2 = 0;
            if (flag2) {
                int32_t ps = 1000;
                int rc = tr_projectile_new(sim, (float)(num6 * 16 + 8), (float)(num7 * 16 + 8),
                                           0.0f, 0.0f, 813, 0, 0.0f, sim->world.my_player, 0.0f,
                                           0.0f, 0.0f, &ps);

                if (rc == TR_TICK_OK)
                    rc = tr_npc_projectile_from_npc(sim, npc, ps);
                return rc;
            }
        }
    }
    return TR_TICK_OK;
}

static int case_call_for_help(tr_tick_sim_t *sim, tr_tick_npc_t *npc, float aimed_x,
                              int32_t *num9)
{
    /* NPC.cs 35353-35386. num8 = 180. */
    const float num8 = 180.0f;
    float target_angle = 0.0f;
    int rc;

    npc->direction = (npc_center_x(npc) < aimed_x) ? 1 : -1;
    npc->sprite_direction = npc->direction;
    if (npc->ai[1] < num8) {
        float num10;

        npc->position.x += npc->net_offset.x;
        npc->position.y += npc->net_offset.y;
        num10 = 1.0f - npc->ai[1] / num8 * 1.5f;
        if (num10 < 0.0f)
            num10 = 0.0f;
        if (num10 > 1.0f)
            num10 = 1.0f;
        /* velocity = Lerp(velocity, (0, -1.5 num10), 0.03) is overwritten. */
        npc->velocity.x = 0.0f;
        npc->velocity.y = 0.0f;
        npc->rotation = angle_lerp(npc->rotation, target_angle, 0.02f);
        {
            /* t = ai[1] / num8; num11 = GetLerpValue(0, 0.5, t) *
             * GetLerpValue(1, 0.5, t) (unclamped); Lighting.AddLight(Center,
             * (1, 0.5, 0.5) * num11). NPC.cs 35364-35366. */
            float t = npc->ai[1] / num8;
            float num11 = ((t - 0.0f) / (0.5f - 0.0f)) * ((t - 1.0f) / (0.5f - 1.0f));
            rc = tr_light_add_center(sim, npc->position.x, npc->position.y, npc->width, npc->height, 1.0f * num11, 0.5f * num11, 0.5f * num11);
            if (rc != TR_TICK_OK)
                return rc;
        }
        if (tr_rng_next_max(&sim->main_rand, 3, 35369u) != 0) {
            int32_t ds = 6000;
            float dpx = 0.0f, dpy = 0.0f;

            rc = tr_npc_dust_new(sim, npc_center_x(npc) - 6.0f, npc_center_y(npc) - 6.0f, 12, 12,
                                 5, 0.0f, 0.0f, 60, 0, 0, 0, 0, 1.4f, &ds);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_get_vec2(sim, ds, "position", &dpx, &dpy);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_set_vec2(sim, ds, "position",
                                          dpx + (float)(npc->sprite_direction * 12), dpy + 12.0f);
            if (rc == TR_TICK_OK)
                rc = tr_npc_dust_scale_velocity(sim, ds, 0.1f, 0.1f);
            if (rc != TR_TICK_OK) {
                npc->position.x -= npc->net_offset.x;
                npc->position.y -= npc->net_offset.y;
                return rc;
            }
        }
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
    }
    if (npc->ai[1] == 10.0f || npc->ai[1] == 20.0f || npc->ai[1] == 30.0f) {
        rc = call_for_help(sim, npc);
        if (rc != TR_TICK_OK)
            return rc;
    }
    npc->ai[1] += 1.0f;
    if (npc->ai[1] >= num8)
        *num9 = 0;
    return TR_TICK_OK;
}

int tr_npc_ai_style_117(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int rc;
    int32_t num9;
    float aimed_x;
    float aimed_y;
    int32_t ai0;
    int flag = 0;

    if (!sim || !npc)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_117 has no sim");
    if (!sim->ck)
        return tr_tick_sim_fail(sim, TR_TICK_ERR_ARG, "AI_117 has no checkpoint");
    if (!tr_npc_style117_supported_type(npc->type))
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "UNIMPLEMENTED npc type=%d aiStyle=117 NPC.cs 35087",
                                (int)npc->type);

    /* NPC.cs 35089-35106. */
    if (npc->local_ai[0] == 0.0f) {
        npc->local_ai[0] = 1.0f;
        npc->alpha = 255;
        if (sim->world.net_mode != 1) {
            npc->ai[0] = -1.0f;
            npc->net_update = 1;
        }
    }

    if (npc->ai[0] != -1.0f) {
        rc = ambient_blood_dust(sim, npc);
        if (rc != TR_TICK_OK)
            return rc;
    }

    if (npc->target == 255) {
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK)
            return rc;
        npc->ai[2] = (float)npc->direction;
    }

    rc = maybe_retarget_far(sim, npc);
    if (rc != TR_TICK_OK)
        return rc;

    rc = get_aimed_center(sim, npc, &aimed_x, &aimed_y);
    if (rc != TR_TICK_OK)
        return rc;

    num9 = -1;
    ai0 = tr_f32_to_i32(npc->ai[0]);
    switch (ai0) {
    case -1:
        rc = case_spawn_in(sim, npc, aimed_x, aimed_y);
        if (rc != TR_TICK_OK)
            return rc;
        break;
    case 0:
        rc = case_approach(sim, npc, aimed_x, aimed_y, &num9);
        if (rc != TR_TICK_OK)
            return rc;
        break;
    case 1:
        rc = case_charge(sim, npc, aimed_x, aimed_y, &num9, &flag);
        if (rc != TR_TICK_OK)
            return rc;
        break;
    case 2:
        rc = case_blood_shots(sim, npc, aimed_x, aimed_y, &num9);
        if (rc != TR_TICK_OK)
            return rc;
        break;
    case 3:
        rc = case_call_for_help(sim, npc, aimed_x, &num9);
        if (rc != TR_TICK_OK)
            return rc;
        break;
    default:
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented AI_117 ai[0]=%d NPC.cs 35134",
                                (int)ai0);
    }

    if (num9 != -1) {
        npc->ai[0] = (float)num9;
        npc->ai[1] = 0.0f;
        npc->ai[2] = 0.0f;
        npc->net_update = 1;
        rc = tr_npc_target_closest(sim, npc, 1);
        if (rc != TR_TICK_OK)
            return rc;
        if (num9 == 0)
            npc->ai[2] = (float)npc->direction;
        else
            npc->ai[3] += 1.0f;
    }

    /* reflectsProjectiles = flag; flag is only set in case 1. NPC.cs 35399. */
    npc->reflects_projectiles = flag ? 1u : 0u;
    return TR_TICK_OK;
}

int tr_npc_find_frame_style117(tr_tick_sim_t *sim, tr_tick_npc_t *npc)
{
    int32_t num = 1;
    int32_t count;

    /* FindFrame. NPC.cs 50535-50547. dedServ keeps frame height 1.
     * VanillaFindFrame type 618. NPC.cs 50779-50786. */
    npc->position.x += npc->net_offset.x;
    npc->position.y += npc->net_offset.y;
    if (!sim->world.ded_serv) {
        int frc = tr_npc_frame_height(sim, npc->type, &num);
        if (frc != TR_TICK_OK) {
            npc->position.x -= npc->net_offset.x;
            npc->position.y -= npc->net_offset.y;
            return frc;
        }
    }
    if (!tr_npc_style117_supported_type(npc->type) || npc->type < 0 || npc->type >= 688) {
        npc->position.x -= npc->net_offset.x;
        npc->position.y -= npc->net_offset.y;
        return tr_tick_sim_fail(sim, TR_TICK_ERR_UNIMPLEMENTED,
                                "unimplemented FindFrame style-117 type NPC.cs 50779");
    }
    npc->frame_counter += 1.0;
    if (npc->frame_counter >= 5.0) {
        npc->frame_counter = 0.0;
        npc->frame.y += num;
        count = sim->world.npc_frame_count[npc->type];
        if (npc->frame.y / num >= count)
            npc->frame.y = 0;
    }
    npc->position.x -= npc->net_offset.x;
    npc->position.y -= npc->net_offset.y;
    return TR_TICK_OK;
}
